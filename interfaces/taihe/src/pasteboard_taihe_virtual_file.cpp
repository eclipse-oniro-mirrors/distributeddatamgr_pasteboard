/*
 * Copyright (c) 2026 Huawei Device Co., Ltd.
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include "pasteboard_taihe_virtual_file.h"

#include <chrono>
#include <condition_variable>
#include <cstring>
#include <memory>
#include <mutex>
#include <thread>

#include "concurrency_helpers.h"
#include "pasteboard_client.h"
#include "pasteboard_error.h"
#include "pasteboard_hilog.h"
#include "pasteboard_js_err.h"
#include "pasteboard_virtual_entry.h"
#include "taihe/runtime.hpp"

namespace OHOS {
namespace MiscServices {
namespace {
constexpr int TAIHE_CALLBACK_TIMEOUT_S = 5;
constexpr char PASTEBOARD_TAIHE_NAMESPACE[] = "@ohos.pasteboard.pasteboard";
constexpr ani_size MAX_TYPE_NAME_LENGTH = 8;

class ScopedAniEnv final {
public:
    explicit ScopedAniEnv(ani_vm *vm) : vm_(vm)
    {
        if (vm_ == nullptr) {
            return;
        }
        if (vm_->GetEnv(ANI_VERSION_1, &env_) == ANI_OK) {
            return;
        }
        ani_options options{ 0, nullptr };
        attached_ = vm_->AttachCurrentThread(&options, ANI_VERSION_1, &env_) == ANI_OK;
        if (!attached_) {
            env_ = nullptr;
        }
    }

    ~ScopedAniEnv()
    {
        if (attached_ && vm_ != nullptr) {
            vm_->DetachCurrentThread();
        }
    }

    ani_env *Get() const
    {
        return env_;
    }

private:
    ani_vm *vm_ = nullptr;
    ani_env *env_ = nullptr;
    bool attached_ = false;
};

static bool GetAniProperty(ani_env *env, ani_object object, const char *name, ani_ref &value)
{
    return env->Object_GetPropertyByName_Ref(object, name, &value) == ANI_OK;
}

static bool IsAniNullOrUndefined(ani_env *env, ani_object object)
{
    ani_boolean isNullOrUndefined = ANI_FALSE;
    ani_status status = env->Reference_IsUndefined(object, &isNullOrUndefined);
    if (status != ANI_OK || isNullOrUndefined) {
        return true;
    }
    status = env->Reference_IsNull(object, &isNullOrUndefined);
    if (status != ANI_OK || isNullOrUndefined) {
        return true;
    }
    return false;
}

static bool GetAniStringProperty(ani_env *env, ani_object object, const char *name, std::string &value)
{
    ani_ref property = nullptr;
    if (!GetAniProperty(env, object, name, property)) {
        return false;
    }
    ani_string aniStr = static_cast<ani_string>(property);
    ani_size sz = 0;
    ani_status status = env->String_GetUTF8Size(aniStr, &sz);
    if (status != ANI_OK) {
        return false;
    }
    value.resize(sz + 1, 0);
    status = env->String_GetUTF8(aniStr, value.data(), value.size(), &sz);
    if (status != ANI_OK) {
        return false;
    }
    value.resize(sz);
    return true;
}

static bool GetAniLongProperty(ani_env *env, ani_object object, const char *name, int64_t &value)
{
    return env->Object_GetPropertyByName_Long(object, name, &value) == ANI_OK;
}

// Converts a boxed std.core.Long (the ANI projection of the taihe `long` type) to int64_t.
static bool AniRefToLong(ani_env *env, ani_ref value, int64_t &out)
{
    if (IsAniNullOrUndefined(env, static_cast<ani_object>(value))) {
        return false;
    }
    ani_class longClass = nullptr;
    if (env->FindClass("std.core.Long", &longClass) != ANI_OK) {
        env->ResetError();
        return false;
    }
    ani_method toLongMethod = nullptr;
    if (env->Class_FindMethod(longClass, "toLong", ":l", &toLongMethod) != ANI_OK) {
        env->ResetError();
        return false;
    }
    ani_long longValue = 0;
    if (env->Object_CallMethod_Long(static_cast<ani_object>(value), toLongMethod, &longValue) != ANI_OK) {
        env->ResetError();
        return false;
    }
    out = static_cast<int64_t>(longValue);
    return true;
}

// Reads an i64 property accepting both the boxed Long projection and a plain number slot.
static bool GetAniInt64Property(ani_env *env, ani_object object, const char *name, int64_t &value)
{
    ani_ref property = nullptr;
    if (GetAniProperty(env, object, name, property)) {
        int64_t boxed = 0;
        if (AniRefToLong(env, property, boxed)) {
            value = boxed;
            return true;
        }
    }
    env->ResetError();
    return GetAniLongProperty(env, object, name, value);
}

// Reads the VirtualItemType property accepting the enum item projection, the "file"/"dir"
// string form and the numeric form (aligned with the NAPI layer semantics).
static bool GetAniItemTypeProperty(ani_env *env, ani_object object, int32_t &value)
{
    ani_ref property = nullptr;
    if (!GetAniProperty(env, object, "type", property) ||
        IsAniNullOrUndefined(env, static_cast<ani_object>(property))) {
        return false;
    }
    ani_size enumIndex = 0;
    if (env->EnumItem_GetIndex(static_cast<ani_enum_item>(property), &enumIndex) == ANI_OK) {
        value = static_cast<int32_t>(enumIndex);
        return true;
    }
    env->ResetError();
    ani_size strLen = 0;
    if (env->String_GetUTF8Size(static_cast<ani_string>(property), &strLen) == ANI_OK &&
        strLen <= MAX_TYPE_NAME_LENGTH) {
        char typeStr[MAX_TYPE_NAME_LENGTH + 1] = { 0 };
        if (env->String_GetUTF8(static_cast<ani_string>(property), typeStr, sizeof(typeStr), &strLen) == ANI_OK) {
            if (strcmp(typeStr, "file") == 0) {
                value = 0;
                return true;
            }
            if (strcmp(typeStr, "dir") == 0) {
                value = 1;
                return true;
            }
            return false;
        }
    }
    env->ResetError();
    int64_t numberValue = 0;
    if (GetAniLongProperty(env, object, "type", numberValue) && (numberValue == 0 || numberValue == 1)) {
        value = static_cast<int32_t>(numberValue);
        return true;
    }
    return false;
}

// Reads a Date property as epoch milliseconds, falling back to a plain number slot.
static bool GetAniDateMsProperty(ani_env *env, ani_object object, const char *name, int64_t &value)
{
    ani_ref property = nullptr;
    if (!GetAniProperty(env, object, name, property) ||
        IsAniNullOrUndefined(env, static_cast<ani_object>(property))) {
        return false;
    }
    ani_class dateClass = nullptr;
    if (env->FindClass("std.core.Date", &dateClass) != ANI_OK) {
        env->ResetError();
        return false;
    }
    ani_method getTimeMethod = nullptr;
    if (env->Class_FindMethod(dateClass, "getTime", ":d", &getTimeMethod) != ANI_OK) {
        env->ResetError();
        return false;
    }
    ani_double milliseconds = 0;
    if (env->Object_CallMethod_Double(static_cast<ani_object>(property), getTimeMethod, &milliseconds) != ANI_OK) {
        env->ResetError();
        return GetAniLongProperty(env, object, name, value);
    }
    value = static_cast<int64_t>(milliseconds);
    return true;
}

static bool GetAniUint8Array(ani_env *env, ani_object object, std::vector<uint8_t> &out)
{
    ani_int len = 0;
    ani_int byteOffset = 0;
    ani_arraybuffer buffer = nullptr;
    auto status = env->Object_GetPropertyByName_Int(object, "byteLength", &len);
    if (status != ANI_OK) {
        return false;
    }
    status = env->Object_GetPropertyByName_Int(object, "byteOffset", &byteOffset);
    if (status != ANI_OK) {
        return false;
    }
    status = env->Object_GetPropertyByName_Ref(object, "buffer", reinterpret_cast<ani_ref *>(&buffer));
    if (status != ANI_OK) {
        return false;
    }
    void *data = nullptr;
    ani_size dataLen = 0;
    status = env->ArrayBuffer_GetInfo(buffer, &data, &dataLen);
    if (status != ANI_OK) {
        return false;
    }
    if (len < 0 || byteOffset < 0 || static_cast<ani_size>(byteOffset) > dataLen ||
        static_cast<ani_size>(len) > dataLen - static_cast<ani_size>(byteOffset)) {
        return false;
    }
    if (len > 0) {
        auto *begin = reinterpret_cast<uint8_t *>(data) + byteOffset;
        out = std::vector<uint8_t>(begin, begin + len);
    } else {
        out.clear();
    }
    return true;
}

static bool ParseVirtualFile(ani_env *env, ani_object object, FuseNode &entry)
{
    entry.type = 0;
    if (!GetAniStringProperty(env, object, "id", entry.id) || !IsValidFileId(entry.id)) {
        return false;
    }
    ani_ref sizeRef = nullptr;
    if (GetAniProperty(env, object, "size", sizeRef) &&
        !IsAniNullOrUndefined(env, static_cast<ani_object>(sizeRef))) {
        int64_t sizeValue = 0;
        if (!GetAniInt64Property(env, object, "size", sizeValue)) {
            return false;
        }
        if (sizeValue < 0) {
            return false;
        }
        entry.size = sizeValue;
    }
    return true;
}

static bool ParseVirtualDirectory(ani_env *env, ani_object object, FuseNode &entry,
    uint32_t depth, uint32_t &itemCount);

static bool ParseVirtualItem(ani_env *env, ani_object object, FuseNode &entry,
    uint32_t depth, uint32_t &itemCount)
{
    if (env == nullptr || object == nullptr || depth > MAX_VIRTUAL_FILE_DEPTH ||
        itemCount >= MAX_VIRTUAL_FILE_COUNT) {
        return false;
    }
    ++itemCount;
    if (!GetAniStringProperty(env, object, "name", entry.name) || !IsValidFileName(entry.name)) {
        return false;
    }
    int64_t modifyTime = 0;
    if (GetAniDateMsProperty(env, object, "modifyTime", modifyTime)) {
        entry.modifyTime = modifyTime;
    }
    int32_t typeValue = 0;
    if (GetAniItemTypeProperty(env, object, typeValue)) {
        entry.type = typeValue;
    }
    if (entry.type == 0) {
        return ParseVirtualFile(env, object, entry);
    }
    return entry.type == 1 && ParseVirtualDirectory(env, object, entry, depth, itemCount);
}

static bool ParseVirtualDirectory(ani_env *env, ani_object object, FuseNode &entry,
    uint32_t depth, uint32_t &itemCount)
{
    entry.type = 1;
    ani_ref subItemsRef = nullptr;
    if (!GetAniProperty(env, object, "subItems", subItemsRef) ||
        IsAniNullOrUndefined(env, static_cast<ani_object>(subItemsRef))) {
        return true;
    }
    auto array = static_cast<ani_array>(subItemsRef);
    ani_size length = 0;
    if (env->Array_GetLength(array, &length) != ANI_OK ||
        length > MAX_VIRTUAL_FILE_COUNT - itemCount) {
        return false;
    }
    entry.children.reserve(length);
    for (ani_size index = 0; index < length; ++index) {
        ani_ref item = nullptr;
        FuseNode child;
        if (env->Array_Get(array, index, &item) != ANI_OK ||
            !ParseVirtualItem(env, static_cast<ani_object>(item), child, depth + 1, itemCount)) {
            return false;
        }
        entry.children.emplace_back(std::move(child));
    }
    return true;
}

class PasteboardFuseGetterTaihe final : public PasteboardFuseGetterClient {
public:
    static OHOS::sptr<PasteboardFuseGetterTaihe> Create(ani_env *env, ani_object provider,
        const FuseNode &rootEntry)
    {
        if (env == nullptr || provider == nullptr) {
            return nullptr;
        }
        ani_vm *vm = nullptr;
        ani_ref providerRef = nullptr;
        if (env->GetVM(&vm) != ANI_OK || vm == nullptr ||
            env->GlobalReference_Create(provider, &providerRef) != ANI_OK) {
            return nullptr;
        }
        auto workerId = arkts::concurrency_helpers::GetWorkerId(env);
        if (workerId < 0) {
            env->GlobalReference_Delete(providerRef);
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Get virtual file provider worker id failed");
            return nullptr;
        }
        auto *stub = new (std::nothrow) PasteboardFuseGetterTaihe(vm, providerRef, workerId);
        if (stub == nullptr) {
            env->GlobalReference_Delete(providerRef);
            return nullptr;
        }
        stub->rootEntry_ = rootEntry;
        return stub;
    }

    ~PasteboardFuseGetterTaihe() override
    {
        ScopedAniEnv scopedEnv(vm_);
        ani_env *env = scopedEnv.Get();
        if (env != nullptr && providerRef_ != nullptr) {
            env->GlobalReference_Delete(providerRef_);
        }
    }

    int32_t OnRead(uint32_t recordId, const std::string &id, int64_t offset, int32_t length,
        std::vector<uint8_t> &data) override
    {
        (void)recordId;
        if (!IsValidFileId(id) || offset < 0 || length < 0 || length > MAX_READ_SIZE) {
            return OHOS::ERR_INVALID_VALUE;
        }
        auto request = std::make_shared<Request>();
        request->operation = Operation::READ;
        request->id = id;
        request->offset = offset;
        request->length = length;
        int32_t ret = Invoke(request);
        if (ret == OHOS::ERR_OK) {
            data = std::move(request->bytes);
        }
        return ret;
    }

    static void FillStatFromNode(const FuseNode &node, FuseFileStat &stat)
    {
        stat.id = node.id;
        stat.name = node.name;
        stat.size = node.size;
        stat.modifyTime = node.modifyTime;
        stat.type = node.type;
    }

    int32_t OnStat(uint32_t recordId, const std::string &id, FuseFileStat &stat) override
    {
        (void)recordId;
        const auto *entry = rootEntry_.FindById(id);
        // Use the local tree only when the size is already known; otherwise fall
        // through to the onStat callback so it can return the size at runtime.
        if (entry != nullptr && (entry->IsDir() || entry->size >= 0)) {
            FillStatFromNode(*entry, stat);
            return OHOS::ERR_OK;
        }
        if (!IsValidFileId(id)) {
            return OHOS::ERR_INVALID_VALUE;
        }
        auto request = std::make_shared<Request>();
        request->operation = Operation::STAT;
        request->id = id;
        int32_t ret = Invoke(request);
        if (ret == OHOS::ERR_OK) {
            FillStatFromNode(request->entry, stat);
        }
        return ret;
    }

    int32_t OnCancel(uint32_t recordId, const std::vector<std::string> &idList) override
    {
        (void)recordId;
        if (idList.empty()) {
            return OHOS::ERR_OK;
        }
        if (idList.size() > MAX_VIRTUAL_FILE_COUNT) {
            return OHOS::ERR_INVALID_VALUE;
        }
        for (const auto &id : idList) {
            if (!IsValidFileId(id)) {
                return OHOS::ERR_INVALID_VALUE;
            }
        }
        auto request = std::make_shared<Request>();
        request->operation = Operation::CANCEL;
        request->ids = idList;
        return Invoke(request);
    }

private:
    enum class Operation : uint8_t { STAT, READ, CANCEL };

    struct Request {
        Operation operation{ Operation::READ };
        std::string id;
        int64_t offset{ 0 };
        int32_t length{ 0 };
        std::vector<std::string> ids;
        FuseNode entry;
        std::vector<uint8_t> bytes;
        ani_vm *vm{ nullptr };
        ani_ref providerRef{ nullptr };
        std::mutex mutex;
        std::condition_variable condition;
        bool done{ false };
        int32_t status{ OHOS::ERR_INVALID_VALUE };
    };

    struct RequestContext {
        std::shared_ptr<Request> request;
    };

    PasteboardFuseGetterTaihe(ani_vm *vm, ani_ref providerRef,
        arkts::concurrency_helpers::AniWorkerId workerId)
        : PasteboardFuseGetterClient({}), vm_(vm), providerRef_(providerRef), workerId_(workerId) {}

    struct CallbackFunction {
        ani_ref callback = nullptr;
        ani_function function = nullptr;
    };

    static bool FindCallbackFunction(ani_env *env, ani_ref providerRef, const char *callbackName,
        const char *functionName, CallbackFunction &result)
    {
        ani_namespace nameSpace = nullptr;
        return GetAniProperty(env, static_cast<ani_object>(providerRef), callbackName, result.callback) &&
               !IsAniNullOrUndefined(env, static_cast<ani_object>(result.callback)) &&
               env->FindNamespace(PASTEBOARD_TAIHE_NAMESPACE, &nameSpace) == ANI_OK &&
               env->Namespace_FindFunction(nameSpace, functionName, nullptr, &result.function) == ANI_OK;
    }

    int32_t Invoke(const std::shared_ptr<Request> &request)
    {
        ScopedAniEnv scopedEnv(vm_);
        ani_env *env = scopedEnv.Get();
        if (env == nullptr) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Get ANI environment for virtual file callback failed");
            return OHOS::ERR_INVALID_VALUE;
        }
        ani_ref requestProviderRef = nullptr;
        if (env->GlobalReference_Create(static_cast<ani_object>(providerRef_), &requestProviderRef) != ANI_OK) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Create virtual file provider request reference failed");
            return OHOS::ERR_INVALID_VALUE;
        }
        request->vm = vm_;
        request->providerRef = requestProviderRef;
        auto *holder = new (std::nothrow) RequestContext{ request };
        if (holder == nullptr) {
            env->GlobalReference_Delete(requestProviderRef);
            request->providerRef = nullptr;
            return OHOS::ERR_INVALID_VALUE;
        }

        auto currentWorkerId = arkts::concurrency_helpers::GetWorkerId(env);
        if (currentWorkerId == workerId_) {
            ExecuteCallback(holder);
        } else if (arkts::concurrency_helpers::SendEvent(env, workerId_, ExecuteCallback, holder) !=
                   arkts::concurrency_helpers::WorkStatus::OK) {
            delete holder;
            env->GlobalReference_Delete(requestProviderRef);
            request->providerRef = nullptr;
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Dispatch virtual file callback to ArkTS worker failed");
            return OHOS::ERR_INVALID_VALUE;
        }

        std::unique_lock<std::mutex> lock(request->mutex);
        if (!request->condition.wait_for(lock, std::chrono::seconds(TAIHE_CALLBACK_TIMEOUT_S),
            [&request] { return request->done; })) {
            request->done = true;
            request->status = OHOS::ERR_INVALID_VALUE;
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Virtual file callback timed out, operation=%{public}s",
                GetOperationName(request->operation));
            return OHOS::ERR_INVALID_VALUE;
        }
        return request->status;
    }

    static void ExecuteCallback(void *data)
    {
        std::unique_ptr<RequestContext> holder(static_cast<RequestContext *>(data));
        auto request = holder->request;
        bool expired = false;
        {
            std::lock_guard<std::mutex> lock(request->mutex);
            expired = request->done;
        }
        if (expired) {
            DeleteRequestReference(request);
            return;
        }
        ScopedAniEnv scopedEnv(request->vm);
        ani_env *env = scopedEnv.Get();
        int32_t status = env == nullptr ? OHOS::ERR_INVALID_VALUE : ExecuteRequest(env, request);
        DeleteRequestReference(request);
        Complete(request, status);
    }

    static int32_t ExecuteRequest(ani_env *env, const std::shared_ptr<Request> &request)
    {
        switch (request->operation) {
            case Operation::STAT:
                return ExecuteStat(env, request);
            case Operation::READ:
                return ExecuteRead(env, request);
            case Operation::CANCEL:
                return ExecuteCancel(env, request);
            default:
                return OHOS::ERR_INVALID_VALUE;
        }
    }

    static bool PrepareCallbackWithId(ani_env *env, const std::shared_ptr<Request> &request, const char *propName,
        const char *helperName, const char *opName, CallbackFunction &callbackFunction, ani_string &aniId)
    {
        if (!FindCallbackFunction(env, request->providerRef, propName, helperName, callbackFunction)) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Find virtual file %{public}s callback failed", opName);
            return false;
        }
        ani_status status = env->String_NewUTF8(request->id.data(), request->id.size(), &aniId);
        if (status != ANI_OK) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Create virtual file %{public}s id failed, status=%{public}d",
                opName, static_cast<int>(status));
            return false;
        }
        return true;
    }

    static int32_t ExecuteStat(ani_env *env, const std::shared_ptr<Request> &request)
    {
        CallbackFunction callbackFunction;
        ani_string aniId = nullptr;
        ani_ref result = nullptr;
        if (!PrepareCallbackWithId(env, request, "onStat", "virtualFileOnStatFunc", "stat", callbackFunction, aniId)) {
            return OHOS::ERR_INVALID_VALUE;
        }
        ani_status status = env->Function_Call_Ref(
            callbackFunction.function, &result, callbackFunction.callback, aniId);
        if (status != ANI_OK) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Invoke virtual file stat callback failed, status=%{public}d",
                static_cast<int>(status));
            env->ResetError();
            return OHOS::ERR_INVALID_VALUE;
        }
        uint32_t itemCount = 0;
        if (!ParseVirtualItem(env, static_cast<ani_object>(result), request->entry, 0, itemCount) ||
            !request->entry.IsFile()) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Parse virtual file stat result failed");
            return OHOS::ERR_INVALID_VALUE;
        }
        return OHOS::ERR_OK;
    }

    static int32_t ExecuteRead(ani_env *env, const std::shared_ptr<Request> &request)
    {
        CallbackFunction callbackFunction;
        ani_string aniId = nullptr;
        ani_ref result = nullptr;
        if (!PrepareCallbackWithId(env, request, "onRead", "virtualFileOnReadFunc", "read", callbackFunction, aniId)) {
            return OHOS::ERR_INVALID_VALUE;
        }
        ani_status status = env->Function_Call_Ref(
            callbackFunction.function, &result, callbackFunction.callback, aniId, request->offset, request->length);
        if (status != ANI_OK) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Invoke virtual file read callback failed, status=%{public}d",
                static_cast<int>(status));
            env->ResetError();
            return OHOS::ERR_INVALID_VALUE;
        }
        if (!GetAniUint8Array(env, static_cast<ani_object>(result), request->bytes)) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Parse virtual file read result failed");
            return OHOS::ERR_INVALID_VALUE;
        }
        if (request->bytes.size() > static_cast<size_t>(request->length)) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Virtual file read result exceeds requested length");
            return OHOS::ERR_INVALID_VALUE;
        }
        return OHOS::ERR_OK;
    }

    static int32_t ExecuteCancel(ani_env *env, const std::shared_ptr<Request> &request)
    {
        ani_ref cancelCallback = nullptr;
        if (!GetAniProperty(env, static_cast<ani_object>(request->providerRef), "onCancel", cancelCallback)) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Get virtual file cancel callback failed");
            return OHOS::ERR_INVALID_VALUE;
        }
        if (IsAniNullOrUndefined(env, static_cast<ani_object>(cancelCallback))) {
            return OHOS::ERR_OK;
        }
        CallbackFunction callbackFunction;
        ani_array aniIds = nullptr;
        if (!FindCallbackFunction(env, request->providerRef, "onCancel", "virtualFileOnCancelFunc",
            callbackFunction)) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Find virtual file cancel callback failed");
            return OHOS::ERR_INVALID_VALUE;
        }
        if (!CreateStringArray(env, request->ids, aniIds)) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Create virtual file cancel id array failed");
            return OHOS::ERR_INVALID_VALUE;
        }
        ani_status status = env->Function_Call_Void(callbackFunction.function, callbackFunction.callback, aniIds);
        if (status != ANI_OK) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Invoke virtual file cancel callback failed, status=%{public}d",
                static_cast<int>(status));
            env->ResetError();
            return OHOS::ERR_INVALID_VALUE;
        }
        return OHOS::ERR_OK;
    }

    static void DeleteRequestReference(const std::shared_ptr<Request> &request)
    {
        if (request->providerRef == nullptr) {
            return;
        }
        ScopedAniEnv scopedEnv(request->vm);
        ani_env *env = scopedEnv.Get();
        if (env != nullptr) {
            env->GlobalReference_Delete(request->providerRef);
        }
        request->providerRef = nullptr;
    }

    static void Complete(const std::shared_ptr<Request> &request, int32_t status)
    {
        std::lock_guard<std::mutex> lock(request->mutex);
        if (request->done) {
            return;
        }
        request->status = status;
        request->done = true;
        request->condition.notify_all();
    }

    static const char *GetOperationName(Operation operation)
    {
        switch (operation) {
            case Operation::STAT:
                return "stat";
            case Operation::READ:
                return "read";
            case Operation::CANCEL:
                return "cancel";
            default:
                return "unknown";
        }
    }

    static bool CreateStringArray(ani_env *env, const std::vector<std::string> &ids, ani_array &result)
    {
        ani_ref initialValue = nullptr;
        if (env->GetUndefined(&initialValue) != ANI_OK ||
            env->Array_New(ids.size(), initialValue, &result) != ANI_OK) {
            return false;
        }
        for (ani_size index = 0; index < ids.size(); ++index) {
            ani_string id = nullptr;
            if (env->String_NewUTF8(ids[index].data(), ids[index].size(), &id) != ANI_OK ||
                env->Array_Set(result, index, id) != ANI_OK) {
                return false;
            }
        }
        return true;
    }

    ani_vm *vm_ = nullptr;
    ani_ref providerRef_ = nullptr;
    arkts::concurrency_helpers::AniWorkerId workerId_{ -1 };
    FuseNode rootEntry_;
};

static bool GetProviderProperties(ani_env *env, ani_object provider, ani_ref &itemInfoRef)
{
    if (!GetAniProperty(env, provider, "itemInfo", itemInfoRef) ||
        IsAniNullOrUndefined(env, static_cast<ani_object>(itemInfoRef))) {
        taihe::set_business_error(static_cast<int>(JSErrorCode::INVALID_PARAMETERS),
            "Parameter error: itemInfo is required");
        return false;
    }
    ani_ref onReadRef = nullptr;
    if (!GetAniProperty(env, provider, "onRead", onReadRef) ||
        IsAniNullOrUndefined(env, static_cast<ani_object>(onReadRef))) {
        taihe::set_business_error(static_cast<int>(JSErrorCode::INVALID_PARAMETERS),
            "Parameter error: onRead is required");
        return false;
    }
    return true;
}

} // namespace
bool BuildVirtualFileEntry(const std::string &mimeType, uintptr_t vfiHandle,
    std::shared_ptr<PasteDataEntry> &entry, OHOS::sptr<IPasteboardFuseGetter> &fuseGetter)
{
    ani_env *env = taihe::get_env();
    auto provider = reinterpret_cast<ani_object>(vfiHandle);
    ani_ref itemInfoRef = nullptr;
    if (!GetProviderProperties(env, provider, itemInfoRef)) {
        return false;
    }
    FuseNode rootEntry;
    uint32_t itemCount = 0;
    if (!ParseVirtualItem(env, static_cast<ani_object>(itemInfoRef), rootEntry, 0, itemCount)) {
        taihe::set_business_error(static_cast<int>(JSErrorCode::INVALID_PARAMETERS),
            "Parameter error: itemInfo is invalid");
        return false;
    }
    // size is optional when onStat is provided (returned at runtime through the callback).
    ani_ref onStatRef = nullptr;
    bool hasOnStat = GetAniProperty(env, provider, "onStat", onStatRef) &&
        !IsAniNullOrUndefined(env, static_cast<ani_object>(onStatRef));
    if (!hasOnStat && !rootEntry.HasValidFileSizes()) {
        taihe::set_business_error(static_cast<int>(JSErrorCode::INVALID_PARAMETERS),
            "Parameter error: fileSize is invalid");
        return false;
    }
    auto fuseGetterPtr = PasteboardFuseGetterTaihe::Create(env, provider, rootEntry);
    if (fuseGetterPtr == nullptr) {
        taihe::set_business_error(static_cast<int>(JSErrorCode::INVALID_PARAMETERS),
            "Parameter error: failed to create fuse getter");
        return false;
    }
    auto obj = std::make_shared<OHOS::UDMF::Object>();
    obj->value_["id"] = rootEntry.id;
    obj->value_["name"] = rootEntry.name;
    obj->value_["size"] = rootEntry.size;
    obj->value_["modifyTime"] = rootEntry.modifyTime;
    obj->value_["type"] = rootEntry.type;
    obj->value_["treeBlob"] = SerializeTree(rootEntry);
    auto newEntry = std::make_shared<PasteDataEntry>();
    newEntry->SetUtdId(VIRTUAL_FILE_UTD);
    newEntry->SetMimeType(mimeType);
    newEntry->SetValue(obj);
    entry = newEntry;
    fuseGetter = fuseGetterPtr;
    return true;
}

} // namespace MiscServices
} // namespace OHOS
