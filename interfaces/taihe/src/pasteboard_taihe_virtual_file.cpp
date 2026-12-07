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
#include "ohos.pasteboard.pasteboard.proj.hpp"
#include "pasteboard_client.h"
#include "pasteboard_error.h"
#include "pasteboard_hilog.h"
#include "pasteboard_js_err.h"
#include "pasteboard_virtual_entry.h"
#include "paste_data.h"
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
    static OHOS::sptr<PasteboardFuseGetterTaihe> Create(ani_env *env, ani_object onStat, ani_object onRead,
        ani_object onCancel, const FuseNode &rootEntry)
    {
        if (env == nullptr || onRead == nullptr) {
            return nullptr;
        }
        ani_vm *vm = nullptr;
        if (env->GetVM(&vm) != ANI_OK || vm == nullptr) {
            return nullptr;
        }
        ani_ref onStatRef = nullptr;
        ani_ref onReadRef = nullptr;
        ani_ref onCancelRef = nullptr;
        if ((onStat != nullptr && env->GlobalReference_Create(onStat, &onStatRef) != ANI_OK) ||
            env->GlobalReference_Create(onRead, &onReadRef) != ANI_OK ||
            (onCancel != nullptr && env->GlobalReference_Create(onCancel, &onCancelRef) != ANI_OK)) {
            ReleaseGlobalRefs(env, onStatRef, onReadRef, onCancelRef);
            return nullptr;
        }
        auto workerId = arkts::concurrency_helpers::GetWorkerId(env);
        if (workerId < 0) {
            ReleaseGlobalRefs(env, onStatRef, onReadRef, onCancelRef);
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Get virtual file provider worker id failed");
            return nullptr;
        }
        auto *stub = new (std::nothrow) PasteboardFuseGetterTaihe(vm, onStatRef, onReadRef, onCancelRef, workerId);
        if (stub == nullptr) {
            ReleaseGlobalRefs(env, onStatRef, onReadRef, onCancelRef);
            return nullptr;
        }
        stub->rootEntry_ = rootEntry;
        return stub;
    }

    ~PasteboardFuseGetterTaihe() override
    {
        ScopedAniEnv scopedEnv(vm_);
        ani_env *env = scopedEnv.Get();
        if (env != nullptr) {
            ReleaseGlobalRefs(env, onStatRef_, onReadRef_, onCancelRef_);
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
        if (onStatRef_ == nullptr) {
            return FUSE_STAT_NO_CALLBACK;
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
        ani_ref onStatRef{ nullptr };
        ani_ref onReadRef{ nullptr };
        ani_ref onCancelRef{ nullptr };
        std::mutex mutex;
        std::condition_variable condition;
        bool done{ false };
        int32_t status{ OHOS::ERR_INVALID_VALUE };
    };

    struct RequestContext {
        std::shared_ptr<Request> request;
    };

    PasteboardFuseGetterTaihe(ani_vm *vm, ani_ref onStatRef, ani_ref onReadRef, ani_ref onCancelRef,
        arkts::concurrency_helpers::AniWorkerId workerId)
        : PasteboardFuseGetterClient({}), vm_(vm), onStatRef_(onStatRef), onReadRef_(onReadRef),
          onCancelRef_(onCancelRef), workerId_(workerId) {}

    static void ReleaseGlobalRefs(ani_env *env, ani_ref &onStatRef, ani_ref &onReadRef, ani_ref &onCancelRef)
    {
        if (onStatRef != nullptr) {
            env->GlobalReference_Delete(onStatRef);
            onStatRef = nullptr;
        }
        if (onReadRef != nullptr) {
            env->GlobalReference_Delete(onReadRef);
            onReadRef = nullptr;
        }
        if (onCancelRef != nullptr) {
            env->GlobalReference_Delete(onCancelRef);
            onCancelRef = nullptr;
        }
    }

    static bool FindBridgeFunction(ani_env *env, const char *functionName, ani_function &function)
    {
        ani_namespace nameSpace = nullptr;
        return env->FindNamespace(PASTEBOARD_TAIHE_NAMESPACE, &nameSpace) == ANI_OK &&
               env->Namespace_FindFunction(nameSpace, functionName, nullptr, &function) == ANI_OK;
    }

    int32_t Invoke(const std::shared_ptr<Request> &request)
    {
        ScopedAniEnv scopedEnv(vm_);
        ani_env *env = scopedEnv.Get();
        if (env == nullptr) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Get ANI environment for virtual file callback failed");
            return OHOS::ERR_INVALID_VALUE;
        }
        request->vm = vm_;
        request->onStatRef = onStatRef_;
        request->onReadRef = onReadRef_;
        request->onCancelRef = onCancelRef_;
        auto *holder = new (std::nothrow) RequestContext{ request };
        if (holder == nullptr) {
            return OHOS::ERR_INVALID_VALUE;
        }

        auto currentWorkerId = arkts::concurrency_helpers::GetWorkerId(env);
        if (currentWorkerId == workerId_) {
            ExecuteCallback(holder);
        } else if (arkts::concurrency_helpers::SendEvent(env, workerId_, ExecuteCallback, holder) !=
                   arkts::concurrency_helpers::WorkStatus::OK) {
            delete holder;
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
            return;
        }
        ScopedAniEnv scopedEnv(request->vm);
        ani_env *env = scopedEnv.Get();
        int32_t status = env == nullptr ? OHOS::ERR_INVALID_VALUE : ExecuteRequest(env, request);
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

    static bool CreateAniId(ani_env *env, const std::shared_ptr<Request> &request, ani_string &aniId)
    {
        return env->String_NewUTF8(request->id.data(), request->id.size(), &aniId) == ANI_OK;
    }

    static int32_t ExecuteStat(ani_env *env, const std::shared_ptr<Request> &request)
    {
        ani_function bridgeFunction = nullptr;
        ani_string aniId = nullptr;
        ani_ref result = nullptr;
        if (request->onStatRef == nullptr ||
            !FindBridgeFunction(env, "virtualFileOnStatFunc", bridgeFunction) ||
            !CreateAniId(env, request, aniId)) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Find virtual file stat callback failed");
            return OHOS::ERR_INVALID_VALUE;
        }
        ani_status status = env->Function_Call_Ref(bridgeFunction, &result, request->onStatRef, aniId);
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
        ani_function bridgeFunction = nullptr;
        ani_string aniId = nullptr;
        ani_ref result = nullptr;
        if (request->onReadRef == nullptr ||
            !FindBridgeFunction(env, "virtualFileOnReadFunc", bridgeFunction) ||
            !CreateAniId(env, request, aniId)) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Find virtual file read callback failed");
            return OHOS::ERR_INVALID_VALUE;
        }
        ani_status status = env->Function_Call_Ref(
            bridgeFunction, &result, request->onReadRef, aniId, request->offset, request->length);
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
        if (request->onCancelRef == nullptr) {
            return OHOS::ERR_OK;
        }
        ani_function bridgeFunction = nullptr;
        ani_array aniIds = nullptr;
        if (!FindBridgeFunction(env, "virtualFileOnCancelFunc", bridgeFunction) ||
            !CreateStringArray(env, request->ids, aniIds)) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Find virtual file cancel callback failed");
            return OHOS::ERR_INVALID_VALUE;
        }
        ani_status status = env->Function_Call_Void(bridgeFunction, request->onCancelRef, aniIds);
        if (status != ANI_OK) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Invoke virtual file cancel callback failed, status=%{public}d",
                static_cast<int>(status));
            env->ResetError();
            return OHOS::ERR_INVALID_VALUE;
        }
        return OHOS::ERR_OK;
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
    ani_ref onStatRef_ = nullptr;
    ani_ref onReadRef_ = nullptr;
    ani_ref onCancelRef_ = nullptr;
    arkts::concurrency_helpers::AniWorkerId workerId_{ -1 };
    FuseNode rootEntry_;
};

static void MakeVirtualFileEntry(const std::string &mimeType, const FuseNode &rootEntry,
    std::shared_ptr<PasteDataEntry> &entry)
{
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
}

// Conversion-time failures that the tree walk cannot express: FILE_SIZE needs
// the struct's Optional has_value() state (an absent size and an explicit -1
// both look like -1 in a FuseNode), so it is reported here.
enum class VirtualItemError : int32_t {
    NONE = 0,
    ITEM,      // the VirtualItem union holds neither file nor dir
    FILE_SIZE, // an explicitly provided file size is negative
};

static bool ConvertVirtualItem(const ::ohos::pasteboard::pasteboard::VirtualItem &item, FuseNode &node,
    VirtualItemError &err);
static bool ConvertDirChildren(const ::ohos::pasteboard::pasteboard::VirtualDirItem &dir, FuseNode &node,
    VirtualItemError &err);
static bool ConvertFileNode(const ::ohos::pasteboard::pasteboard::VirtualFileItem &file, FuseNode &node,
    VirtualItemError &err)
{
    node.id = file.id;
    node.name = file.base.name;
    node.type = static_cast<int32_t>(file.base.type.get_key());
    if (file.size.has_value() && file.size.value() < 0) {
        err = VirtualItemError::FILE_SIZE;
        return false;
    }
    node.size = file.size.value_or(-1);
    node.modifyTime = static_cast<int64_t>(file.base.modifyTime);
    return true;
}

static bool ConvertVirtualItem(const ::ohos::pasteboard::pasteboard::VirtualItem &item, FuseNode &node,
    VirtualItemError &err)
{
    if (item.holds_file()) {
        return ConvertFileNode(item.get_file_ref(), node, err);
    }
    if (item.holds_dir()) {
        return ConvertDirChildren(item.get_dir_ref(), node, err);
    }
    err = VirtualItemError::ITEM;
    return false;
}

static bool ConvertDirChildren(const ::ohos::pasteboard::pasteboard::VirtualDirItem &dir, FuseNode &node,
    VirtualItemError &err)
{
    node.name = dir.base.name;
    node.type = 1;
    node.size = -1;
    node.modifyTime = static_cast<int64_t>(dir.base.modifyTime);
    if (!dir.subItems.has_value()) {
        return true;
    }
    for (const auto &child : dir.subItems.value()) {
        FuseNode childNode;
        if (!ConvertVirtualItem(child, childNode, err)) {
            return false;
        }
        node.children.emplace_back(std::move(childNode));
    }
    return true;
}

static void ReportVirtualTreeError(VirtualTreeError error)
{
    switch (error) {
        case VirtualTreeError::FILE_NAME:
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "fileName is invalid");
            taihe::set_business_error(static_cast<int>(JSErrorCode::INVALID_PARAMETERS),
                "Parameter error: fileName is invalid");
            return;
        case VirtualTreeError::FILE_ID:
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "fileId is invalid");
            taihe::set_business_error(static_cast<int>(JSErrorCode::INVALID_PARAMETERS),
                "Parameter error: fileId is invalid");
            return;
        case VirtualTreeError::DEPTH:
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "virtual file tree depth exceeds limit");
            taihe::set_business_error(static_cast<int>(JSErrorCode::INVALID_PARAMETERS),
                "Parameter error: virtual file tree depth exceeds limit");
            return;
        case VirtualTreeError::COUNT:
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "virtual file count exceeds limit");
            taihe::set_business_error(static_cast<int>(JSErrorCode::INVALID_PARAMETERS),
                "Parameter error: virtual file count exceeds limit");
            return;
        case VirtualTreeError::FILE_NAME_DUP:
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "fileName is duplicated");
            taihe::set_business_error(static_cast<int>(JSErrorCode::INVALID_PARAMETERS),
                "Parameter error: fileName is duplicated");
            return;
        case VirtualTreeError::FILE_ID_DUP:
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "fileId is duplicated");
            taihe::set_business_error(static_cast<int>(JSErrorCode::INVALID_PARAMETERS),
                "Parameter error: fileId is duplicated");
            return;
        default:
            return;
    }
}
} // namespace
bool BuildVirtualFileEntry(const std::string &mimeType,
    const ::ohos::pasteboard::pasteboard::VirtualFileInfo &vfi,
    std::shared_ptr<PasteDataEntry> &entry, OHOS::sptr<IPasteboardFuseGetter> &fuseGetter)
{
    ani_env *env = taihe::get_env();
    auto onRead = reinterpret_cast<ani_object>(vfi.onRead);
    auto onCancel = reinterpret_cast<ani_object>(vfi.onCancel);
    auto onStat = vfi.onStat.has_value() ? reinterpret_cast<ani_object>(vfi.onStat.value()) : nullptr;
    if (onRead == nullptr) {
        taihe::set_business_error(static_cast<int>(JSErrorCode::INVALID_PARAMETERS),
            "Parameter error: onRead is required");
        return false;
    }
    if (onCancel == nullptr) {
        taihe::set_business_error(static_cast<int>(JSErrorCode::INVALID_PARAMETERS),
            "Parameter error: onCancel is required");
        return false;
    }
    FuseNode rootEntry;
    VirtualItemError itemError = VirtualItemError::NONE;
    if (!ConvertVirtualItem(vfi.itemInfo, rootEntry, itemError)) {
        if (itemError == VirtualItemError::FILE_SIZE) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "fileSize is invalid");
            taihe::set_business_error(static_cast<int>(JSErrorCode::INVALID_PARAMETERS),
                "Parameter error: fileSize is invalid");
            return false;
        }
        taihe::set_business_error(static_cast<int>(JSErrorCode::INVALID_PARAMETERS),
            "Parameter error: itemInfo is invalid");
        return false;
    }
    auto treeError = ValidateVirtualFileTree(rootEntry);
    if (treeError != VirtualTreeError::NONE) {
        ReportVirtualTreeError(treeError);
        return false;
    }
    // size is optional when onStat is provided (returned at runtime through the callback).
    if (onStat == nullptr && !rootEntry.HasValidFileSizes()) {
        taihe::set_business_error(static_cast<int>(JSErrorCode::INVALID_PARAMETERS),
            "Parameter error: fileSize is invalid");
        return false;
    }
    auto fuseGetterPtr = PasteboardFuseGetterTaihe::Create(env, onStat, onRead, onCancel, rootEntry);
    if (fuseGetterPtr == nullptr) {
        taihe::set_business_error(static_cast<int>(JSErrorCode::INVALID_PARAMETERS),
            "Parameter error: failed to create fuse getter");
        return false;
    }
    MakeVirtualFileEntry(mimeType, rootEntry, entry);
    fuseGetter = fuseGetterPtr;
    return true;
}

std::map<uint32_t, OHOS::sptr<IPasteboardFuseGetter>> CollectFuseGetters(const PasteData &pasteData)
{
    std::map<uint32_t, OHOS::sptr<IPasteboardFuseGetter>> fuseGetters;
    for (auto record : pasteData.AllRecords()) {
        if (record != nullptr && record->GetFuseGetter() != nullptr) {
            fuseGetters.emplace(record->GetRecordId(), record->GetFuseGetter());
        }
    }
    return fuseGetters;
}

} // namespace MiscServices
} // namespace OHOS
