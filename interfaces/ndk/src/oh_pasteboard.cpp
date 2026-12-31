/*
 * Copyright (c) 2024-2026 Huawei Device Co., Ltd.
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

#define LOG_TAG "Pasteboard_Capi"

#include <thread>
#include <unordered_set>
#include <vector>

#include "oh_pasteboard_observer_impl.h"
#include "pasteboard_client.h"
#include "common/pasteboard_common_utils.h"
#include "pasteboard_hilog.h"
#include "udmf_capi_common.h"
#include "common/histogram_wrapper.h"

using namespace OHOS::MiscServices;

#define MAX_PATH_LEN 1024
#define MAX_DESTURI_LEN 250

static bool IsPasteboardValid(OH_Pasteboard *pasteboard)
{
    return pasteboard != nullptr && pasteboard->cid == PASTEBOARD_STRUCT_ID
        && !pasteboard->destroyed.load(std::memory_order_acquire);
}

static bool IsSubscriberValid(const OH_PasteboardObserver *observer)
{
    return observer != nullptr && observer->cid == SUBSCRIBER_STRUCT_ID
        && !observer->destroyed.load(std::memory_order_acquire);
}

static bool IsGetDataParamsValid(Pasteboard_GetDataParams *params)
{
    return params != nullptr && params->cid == PARAMS_STRUCT_ID
        && !params->destroyed.load(std::memory_order_acquire);
}

static bool IsMimeType(const char* type)
{
    static const char* mimeTypes[] = {
        MIMETYPE_PIXELMAP,
        MIMETYPE_TEXT_HTML,
        MIMETYPE_TEXT_PLAIN,
        MIMETYPE_TEXT_URI,
        MIMETYPE_TEXT_WANT,
        MIMETYPE_AUTOFILL_SECURE
    };
    for (const char* mimeType : mimeTypes) {
        if (strcmp(type, mimeType) == 0) {
            return true;
        }
    }
    return false;
}

static PASTEBOARD_ErrCode GetMappedCode(int32_t code)
{
    auto iter = errCodeMap.find(static_cast<PasteboardError>(code));
    if (iter != errCodeMap.end()) {
        return iter->second;
    }
    return ERR_INNER_ERROR;
}

// Global registry of live OH_Pasteboard handles. Used with refCount to prevent
// use-after-free when one thread calls OH_Pasteboard_Destroy while another is
// still using the handle.
static std::mutex g_pasteboardRegistryMutex;
static std::unordered_set<OH_Pasteboard *> g_pasteboardRegistry;

static bool AcquirePasteboard(OH_Pasteboard *pasteboard)
{
    if (pasteboard == nullptr) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_CAPI, "invalid parameter error.");
        return false;
    }
    std::lock_guard<std::mutex> lock(g_pasteboardRegistryMutex);
    if (g_pasteboardRegistry.find(pasteboard) == g_pasteboardRegistry.end()) {
        return false;
    }
    pasteboard->refCount.fetch_add(1, std::memory_order_acq_rel);
    return true;
}

static void ReleasePasteboard(OH_Pasteboard *pasteboard)
{
    if (pasteboard == nullptr) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_CAPI, "invalid parameter error.");
        return;
    }
    if (pasteboard->refCount.fetch_sub(1, std::memory_order_acq_rel) == 1) {
        delete pasteboard;
    }
}

class PasteboardRefGuard {
public:
    explicit PasteboardRefGuard(OH_Pasteboard *pasteboard)
        : pasteboard_(pasteboard), held_(AcquirePasteboard(pasteboard)) {}
    ~PasteboardRefGuard()
    {
        if (held_) {
            ReleasePasteboard(pasteboard_);
        }
    }
    PasteboardRefGuard(const PasteboardRefGuard &) = delete;
    PasteboardRefGuard &operator=(const PasteboardRefGuard &) = delete;
    PasteboardRefGuard(PasteboardRefGuard &&) = delete;
    PasteboardRefGuard &operator=(PasteboardRefGuard &&) = delete;

    explicit operator bool() const { return held_; }
    OH_Pasteboard *get() const { return pasteboard_; }

private:
    OH_Pasteboard *pasteboard_;
    bool held_;
};

OH_PasteboardObserver *OH_PasteboardObserver_Create()
{
    OH_PasteboardObserver *observer = new (std::nothrow) OH_PasteboardObserver();
    if (observer == nullptr) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_CAPI, "allocate memory fail.");
        return nullptr;
    }
    return observer;
}

int OH_PasteboardObserver_Destroy(OH_PasteboardObserver *observer)
{
    if (observer == nullptr || observer->cid != SUBSCRIBER_STRUCT_ID) {
        return ERR_INVALID_PARAMETER;
    }
    bool expected = false;
    if (!observer->destroyed.compare_exchange_strong(expected, true,
        std::memory_order_acq_rel, std::memory_order_acquire)) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_CAPI, "observer already destroyed");
        return ERR_INVALID_PARAMETER;
    }
    if (observer->impl != nullptr) {
        observer->impl->SetInnerObserver(nullptr);
        PasteboardClient::GetInstance()->Unsubscribe(
            static_cast<PasteboardObserverType>(observer->impl->GetType()), observer->impl);
        PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CAPI, "unsubscribe observer in destroy");
        observer->impl = nullptr;
    }
    observer->ReleaseRef();
    return ERR_OK;
}

int OH_PasteboardObserver_SetData(OH_PasteboardObserver *observer, void *context, const Pasteboard_Notify callback,
    const Pasteboard_Finalize finalize)
{
    if (!IsSubscriberValid(observer) || callback == nullptr) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_CAPI, "invalid observer or callback");
        return ERR_INVALID_PARAMETER;
    }
    if (context != nullptr && finalize == nullptr) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_CAPI, "finalize is null");
        return ERR_INVALID_PARAMETER;
    }
    // Fields callback/context/finalize are protected by observer->mutex;
    // OnPasteboardChanged reads them under the same lock and increments refCount
    // before invoking the callback, so concurrent SetData is safe.
    std::lock_guard<std::mutex> lock(observer->mutex);
    if (observer->destroyed.load(std::memory_order_acquire)) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_CAPI, "observer is destroyed");
        return ERR_INVALID_PARAMETER;
    }
    observer->callback = callback;
    observer->context = context;
    observer->finalize = finalize;
    return ERR_OK;
}

OH_Pasteboard *OH_Pasteboard_Create()
{
    OH_Pasteboard *pasteboard = new (std::nothrow) OH_Pasteboard();
    if (pasteboard == nullptr) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_CAPI, "allocate memory fail.");
        return nullptr;
    }
    std::lock_guard<std::mutex> lock(g_pasteboardRegistryMutex);
    g_pasteboardRegistry.insert(pasteboard);
    return pasteboard;
}

void OH_Pasteboard_Destroy(OH_Pasteboard *pasteboard)
{
    if (pasteboard == nullptr) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_CAPI, "invalid parameter error.");
        return;
    }
    {
        std::lock_guard<std::mutex> lock(g_pasteboardRegistryMutex);
        if (g_pasteboardRegistry.erase(pasteboard) == 0) {
            return;
        }
    }
    std::vector<OHOS::sptr<OHOS::MiscServices::PasteboardObserverCapiImpl>> observers;
    {
        std::lock_guard<std::mutex> lock(pasteboard->mutex);
        if (pasteboard->destroyed.load(std::memory_order_acquire)) {
            ReleasePasteboard(pasteboard);
            return;
        }
        pasteboard->destroyed.store(true, std::memory_order_release);
        for (auto &iter : pasteboard->observers_) {
            if (iter.second != nullptr) {
                observers.push_back(iter.second);
            }
            if (IsSubscriberValid(iter.first)) {
                iter.first->impl = nullptr;
            }
        }
        pasteboard->observers_.clear();
        pasteboard->mimeTypes_.clear();
        delete[] pasteboard->mimeTypesPtr;
        pasteboard->mimeTypesPtr = nullptr;
    }
    for (auto &observer : observers) {
        if (observer != nullptr) {
            PasteboardClient::GetInstance()->Unsubscribe(
                static_cast<PasteboardObserverType>(observer->GetType()), observer);
        }
    }
    ReleasePasteboard(pasteboard);
}

int OH_Pasteboard_Subscribe(OH_Pasteboard *pasteboard, int type, const OH_PasteboardObserver *observer)
{
    HISTOGRAM_BOOLEAN_SAMPLED("Pasteboard.APICall.OH_Pasteboard_Subscribe", true);
    PasteboardRefGuard ref(pasteboard);
    if (!ref || observer == nullptr || type < NOTIFY_LOCAL_DATA_CHANGE ||
        type > NOTIFY_REMOTE_DATA_CHANGE) {
        return ERR_INVALID_PARAMETER;
    }
    pasteboard = ref.get();
    HISTOGRAM_ENUMERATION_SAMPLED(
        "Pasteboard.NotifyType.OH_Pasteboard_Subscribe", type, HISTOGRAM_NOTIFYTYPE_BOUNDARY);
    std::lock_guard<std::mutex> lock(pasteboard->mutex);
    if (pasteboard->destroyed.load(std::memory_order_acquire)) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_CAPI, "pasteboard is destroyed");
        return ERR_INVALID_PARAMETER;
    }
    auto iter = pasteboard->observers_.find(observer);
    if (iter != pasteboard->observers_.end()) {
        PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CAPI, "observer exist.");
        return ERR_OK;
    }
    OHOS::sptr<PasteboardObserverCapiImpl> observerBox = OHOS::sptr<PasteboardObserverCapiImpl>::MakeSptr();
    if (observerBox == nullptr) {
        return ERR_INNER_ERROR;
    }
    observerBox->SetInnerObserver(observer);
    observerBox->SetType(static_cast<Pasteboard_NotifyType>(type));
    bool ret = PasteboardClient::GetInstance()->Subscribe(static_cast<PasteboardObserverType>(type), observerBox);
    if (!ret) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_CAPI, "subscribe observer failed");
    }
    observer->impl = observerBox;
    pasteboard->observers_[observer] = observerBox;
    return ERR_OK;
}

int OH_Pasteboard_Unsubscribe(OH_Pasteboard *pasteboard, int type, const OH_PasteboardObserver *observer)
{
    HISTOGRAM_BOOLEAN_SAMPLED("Pasteboard.APICall.OH_Pasteboard_Unsubscribe", true);
    PasteboardRefGuard ref(pasteboard);
    if (!ref || observer == nullptr || type < NOTIFY_LOCAL_DATA_CHANGE ||
        type > NOTIFY_REMOTE_DATA_CHANGE) {
        return ERR_INVALID_PARAMETER;
    }
    pasteboard = ref.get();
    std::lock_guard<std::mutex> lock(pasteboard->mutex);
    if (pasteboard->destroyed.load(std::memory_order_acquire)) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_CAPI, "pasteboard is destroyed");
        return ERR_INVALID_PARAMETER;
    }
    auto iter = pasteboard->observers_.find(observer);
    if (iter == pasteboard->observers_.end()) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_CAPI, "couldn't find this observer");
        return ERR_OK;
    }
    PasteboardClient::GetInstance()->Unsubscribe(static_cast<PasteboardObserverType>(type), iter->second);
    if (IsSubscriberValid(observer)) {
        observer->impl = nullptr;
    }
    pasteboard->observers_.erase(iter);
    return ERR_OK;
}

uint32_t OH_Pasteboard_GetChangeCount(OH_Pasteboard *pasteboard)
{
    HISTOGRAM_BOOLEAN_SAMPLED("Pasteboard.APICall.OH_Pasteboard_GetChangeCount", true);
    PasteboardRefGuard ref(pasteboard);
    if (!ref) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_CAPI, "invalid pasteboard");
        return 0;
    }
    pasteboard = ref.get();
    uint32_t changeCount = 0;
    PasteboardClient::GetInstance()->GetChangeCount(changeCount);
    return changeCount;
}

bool OH_Pasteboard_IsRemoteData(OH_Pasteboard *pasteboard)
{
    HISTOGRAM_BOOLEAN_SAMPLED("Pasteboard.APICall.OH_Pasteboard_IsRemoteData", true);
    PasteboardRefGuard ref(pasteboard);
    if (!ref) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_CAPI, "invalid pasteboard");
        return false;
    }
    pasteboard = ref.get();
    return PasteboardClient::GetInstance()->IsRemoteData();
}

int OH_Pasteboard_GetDataSource(OH_Pasteboard *pasteboard, char *source, unsigned int len)
{
    HISTOGRAM_BOOLEAN_SAMPLED("Pasteboard.APICall.OH_Pasteboard_GetDataSource", true);
    PasteboardRefGuard ref(pasteboard);
    if (!ref || source == nullptr || len == 0) {
        return ERR_INVALID_PARAMETER;
    }
    pasteboard = ref.get();
    std::string bundleName;
    auto ret = PasteboardClient::GetInstance()->GetDataSource(bundleName);
    if (ret != static_cast<int32_t>(PasteboardError::E_OK)) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_CAPI, "client getDataSource return invalid, result is %{public}d", ret);
        return GetMappedCode(ret);
    }
    if (strcpy_s(source, len, bundleName.c_str()) != EOK) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_CAPI, "copy string fail");
        return ERR_INNER_ERROR;
    }
    return ERR_OK;
}

char **OH_Pasteboard_GetMimeTypes(OH_Pasteboard *pasteboard, unsigned int *count)
{
    HISTOGRAM_BOOLEAN_SAMPLED("Pasteboard.APICall.OH_Pasteboard_GetMimeTypes", true);
    PasteboardRefGuard ref(pasteboard);
    if (!ref || count == nullptr) {
        return nullptr;
    }
    pasteboard = ref.get();
    std::lock_guard<std::mutex> lock(pasteboard->mutex);
    if (pasteboard->destroyed.load(std::memory_order_acquire)) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_CAPI, "pasteboard is destroyed");
        return nullptr;
    }
    pasteboard->mimeTypes_ = PasteboardClient::GetInstance()->GetMimeTypes();
    unsigned int typeNum = pasteboard->mimeTypes_.size();
    if (typeNum == 0 || typeNum > MAX_MIMETYPES_NUM) {
        *count = 0;
        return nullptr;
    }
    *count = typeNum;
    delete[] pasteboard->mimeTypesPtr;
    pasteboard->mimeTypesPtr = new char *[typeNum];
    for (unsigned int i = 0; i < typeNum; ++i) {
        pasteboard->mimeTypesPtr[i] = const_cast<char*>(pasteboard->mimeTypes_[i].c_str());
    }
    return pasteboard->mimeTypesPtr;
}

bool OH_Pasteboard_HasType(OH_Pasteboard *pasteboard, const char *type)
{
    HISTOGRAM_BOOLEAN_SAMPLED("Pasteboard.APICall.OH_Pasteboard_HasType", true);
    PasteboardRefGuard ref(pasteboard);
    if (!ref) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_CAPI, "invalid pasteboard");
        return false;
    }
    pasteboard = ref.get();
    if (type == nullptr) {
        return false;
    }
    std::string typeStr(type);
    int32_t mimeTypeEnum = GetHistogramMimeTypeEnum(typeStr);
    HISTOGRAM_ENUMERATION_SAMPLED(
        "Pasteboard.MimeType.OH_Pasteboard_HasType", mimeTypeEnum, HISTOGRAM_MIMETYPE_BOUNDARY);
    if (IsMimeType(type)) {
        return PasteboardClient::GetInstance()->HasDataType(std::string(type));
    }
    return PasteboardClient::GetInstance()->HasUtdType(std::string(type));
}

bool OH_Pasteboard_HasData(OH_Pasteboard *pasteboard)
{
    HISTOGRAM_BOOLEAN_SAMPLED("Pasteboard.APICall.OH_Pasteboard_HasData", true);
    PasteboardRefGuard ref(pasteboard);
    if (!ref) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_CAPI, "invalid pasteboard");
        return false;
    }
    pasteboard = ref.get();
    return PasteboardClient::GetInstance()->HasPasteData();
}

bool OH_Pasteboard_HasRemoteData(OH_Pasteboard *pasteboard)
{
    HISTOGRAM_BOOLEAN_SAMPLED("Pasteboard.APICall.OH_Pasteboard_HasRemoteData", true);
    PasteboardRefGuard ref(pasteboard);
    if (!ref) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_CAPI, "invalid pasteboard");
        return false;
    }
    pasteboard = ref.get();
    return PasteboardClient::GetInstance()->HasRemoteData();
}

OH_UdmfData *OH_Pasteboard_GetData(OH_Pasteboard *pasteboard, int *status)
{
    HISTOGRAM_BOOLEAN_SAMPLED("Pasteboard.APICall.OH_Pasteboard_GetData", true);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CAPI, "enter");
    PasteboardRefGuard ref(pasteboard);
    if (!ref || status == nullptr) {
        if (status != nullptr) {
            *status = ERR_INVALID_PARAMETER;
        }
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_CAPI, "invalid pasteboard or status");
        return nullptr;
    }
    pasteboard = ref.get();
    auto unifiedData = std::make_shared<OHOS::UDMF::UnifiedData>();
    int32_t ret = PasteboardClient::GetInstance()->GetUdsdData(*unifiedData);
    if (ret != static_cast<int32_t>(PasteboardError::E_OK)) {
        PASTEBOARD_HILOGE(
            PASTEBOARD_MODULE_CAPI, "client OH_Pasteboard_GetData return invalid, result is %{public}d", ret);
        *status = GetMappedCode(ret);
        return nullptr;
    }
    OH_UdmfData *data = OH_UdmfData_Create();
    if (data == nullptr) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_CAPI, "Failed to create OH_UdmfData");
        *status = ERR_PASTEBOARD_GET_DATA_FAILED;
        return nullptr;
    }
    data->unifiedData_ = std::move(unifiedData);
    *status = ERR_OK;
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CAPI, "leave");
    return data;
}

Pasteboard_GetDataParams *OH_Pasteboard_GetDataParams_Create(void)
{
    Pasteboard_GetDataParams *params =  new (std::nothrow) Pasteboard_GetDataParams();
    if (params == nullptr) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_CAPI, "new Pasteboard_GetDataParams failed!");
        return nullptr;
    }

    params->destUri = new (std::nothrow) char[MAX_PATH_LEN] {0};
    if (params->destUri == nullptr) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_CAPI, "malloc failed!");
        delete params;
        params = nullptr;
        return nullptr;
    }
    return params;
}

void OH_Pasteboard_GetDataParams_Destroy(Pasteboard_GetDataParams* params)
{
    if (params == nullptr || params->cid != PARAMS_STRUCT_ID) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_CAPI, "invalid params!");
        return;
    }
    bool expected = false;
    if (!params->destroyed.compare_exchange_strong(expected, true,
        std::memory_order_acq_rel, std::memory_order_acquire)) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_CAPI, "params already destroyed");
        return;
    }
    if (params->destUri != nullptr) {
        delete[] params->destUri;
        params->destUri = nullptr;
    }
    delete params;
    params = nullptr;
}

void OH_Pasteboard_GetDataParams_SetProgressIndicator(Pasteboard_GetDataParams* params,
    Pasteboard_ProgressIndicator progressIndicator)
{
    if (!IsGetDataParamsValid(params)) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_CAPI, "invalid params!");
        return;
    }
    params->progressIndicator = progressIndicator;
}

void OH_Pasteboard_GetDataParams_SetDestUri(Pasteboard_GetDataParams* params, const char* destUri, uint32_t destUriLen)
{
    if (!IsGetDataParamsValid(params) || params->destUri == nullptr || destUri == nullptr || destUriLen == 0 ||
        destUriLen >= MAX_PATH_LEN) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_CAPI, "invalid params!");
        return;
    }

    params->destUriLen = destUriLen;
    if (strcpy_s(params->destUri, MAX_PATH_LEN, destUri) != EOK) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_CAPI, "copy destUri failed!");
        return;
    }
}

void OH_Pasteboard_GetDataParams_SetFileConflictOptions(Pasteboard_GetDataParams* params,
    Pasteboard_FileConflictOptions option)
{
    if (!IsGetDataParamsValid(params)) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_CAPI, "invalid params!");
        return;
    }
    params->fileConflictOptions = option;
}

void OH_Pasteboard_GetDataParams_SetProgressListener(Pasteboard_GetDataParams* params,
    const OH_Pasteboard_ProgressListener listener)
{
    if (!IsGetDataParamsValid(params)) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_CAPI, "invalid params!");
        return;
    }
    params->progressListener = listener;
}

int OH_Pasteboard_ProgressInfo_GetProgress(Pasteboard_ProgressInfo* progressInfo)
{
    if (progressInfo == nullptr) {
        return ERR_INVALID_PARAMETER;
    }
    return progressInfo->progress;
}

void ProgressNotify(std::shared_ptr<GetDataParams> params)
{
    if (params == nullptr || params->info == nullptr) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_CAPI, "Error: params or params->info is nullptr in ProgressNotify.");
        return;
    }
    auto callback = reinterpret_cast<OH_Pasteboard_ProgressListener>(params->callbackData);
    if (callback != nullptr) {
        callback(reinterpret_cast<Pasteboard_ProgressInfo *>(params->info));
    }
}

void OH_Pasteboard_ProgressCancel(Pasteboard_GetDataParams* params)
{
    HISTOGRAM_BOOLEAN_SAMPLED("Pasteboard.APICall.OH_Pasteboard_ProgressCancel", true);
    if (!IsGetDataParamsValid(params)) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_CAPI, "invalid params!");
        return;
    }
    ProgressSignalClient::GetInstance().Cancel();
}

static bool BuildGetDataParams(Pasteboard_GetDataParams *params,
    std::shared_ptr<OHOS::MiscServices::GetDataParams> &getDataParams)
{
    size_t destLen = (params->destUri == nullptr) ? 0 : strlen(params->destUri);
    if (destLen != 0) {
        if (destLen > MAX_DESTURI_LEN || params->destUriLen == 0 || params->destUriLen > MAX_DESTURI_LEN ||
            destLen != static_cast<size_t>(params->destUriLen)) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_CAPI, "destUri is invalid, destUriLen=%{public}zu", destLen);
            return false;
        }
        getDataParams->destUri = params->destUri;
    }
    getDataParams->fileConflictOption = (FileConflictOption)params->fileConflictOptions;
    getDataParams->progressIndicator = (ProgressIndicator)params->progressIndicator;
    getDataParams->info = reinterpret_cast<ProgressInfo *>(&params->info);
    getDataParams->callbackData = reinterpret_cast<void *>(params->progressListener);
    struct ProgressListener listener = {
        .ProgressNotify = ProgressNotify,
    };
    getDataParams->listener = listener;
    return true;
}

OH_UdmfData* OH_Pasteboard_GetDataWithProgress(OH_Pasteboard* pasteboard, Pasteboard_GetDataParams* params, int* status)
{
    HISTOGRAM_BOOLEAN_SAMPLED("Pasteboard.APICall.OH_Pasteboard_GetDataWithProgress", true);
    PasteboardRefGuard ref(pasteboard);
    if (!ref || !IsGetDataParamsValid(params) || status == nullptr) {
        if (status != nullptr) {
            *status = ERR_INVALID_PARAMETER;
        }
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_CAPI, "invalid pasteboard or params or status");
        return nullptr;
    }
    pasteboard = ref.get();
    auto unifiedData = std::make_shared<OHOS::UDMF::UnifiedData>();
    auto getDataParams = std::make_shared<OHOS::MiscServices::GetDataParams>();
    if (!BuildGetDataParams(params, getDataParams)) {
        *status = ERR_INVALID_PARAMETER;
        return nullptr;
    }
    int32_t ret = PasteboardClient::GetInstance()->GetUnifiedDataWithProgress(*unifiedData, getDataParams);
    if (ret != static_cast<int32_t>(PasteboardError::E_OK)) {
        PASTEBOARD_HILOGE(
            PASTEBOARD_MODULE_CAPI, "client OH_Pasteboard_GetDataWithProgress return invalid, result is %{public}d",
            ret);
        auto iter = errCodeMap.find(static_cast<PasteboardError>(ret));
        if (iter != errCodeMap.end()) {
            *status = iter->second;
        } else {
            *status = ERR_PASTEBOARD_GET_DATA_FAILED;
        }
        return nullptr;
    }
    OH_UdmfData *data = OH_UdmfData_Create();
    if (data == nullptr) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_CAPI, "Failed to create OH_UdmfData");
        *status = ERR_PASTEBOARD_GET_DATA_FAILED;
        return nullptr;
    }
    data->unifiedData_ = std::move(unifiedData);
    *status = ERR_OK;
    return data;
}

int OH_Pasteboard_SetData(OH_Pasteboard *pasteboard, OH_UdmfData *data)
{
    HISTOGRAM_BOOLEAN_SAMPLED("Pasteboard.APICall.OH_Pasteboard_SetData", true);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CAPI, "enter");
    PasteboardRefGuard ref(pasteboard);
    if (!ref || data == nullptr) {
        return ERR_INVALID_PARAMETER;
    }
    pasteboard = ref.get();
    int32_t ret = PasteboardClient::GetInstance()->SetUdsdData(*(data->unifiedData_));
    if (ret != static_cast<int32_t>(PasteboardError::E_OK)) {
        PASTEBOARD_HILOGE(
            PASTEBOARD_MODULE_CAPI, "client OH_Pasteboard_SetData return invalid, result is %{public}d", ret);
        return GetMappedCode(ret);
    }
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CAPI, "leave");
    return ERR_OK;
}

int OH_Pasteboard_ClearData(OH_Pasteboard *pasteboard)
{
    HISTOGRAM_BOOLEAN_SAMPLED("Pasteboard.APICall.OH_Pasteboard_ClearData", true);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CAPI, "enter");
    PasteboardRefGuard ref(pasteboard);
    if (!ref) {
        return ERR_INVALID_PARAMETER;
    }
    pasteboard = ref.get();
    PasteboardClient::GetInstance()->Clear();
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CAPI, "leave");
    return ERR_OK;
}

void OH_Pasteboard_SyncDelayedDataAsync(OH_Pasteboard* pasteboard, void (*callback)(int errorCode))
{
    HISTOGRAM_BOOLEAN_SAMPLED("Pasteboard.APICall.OH_Pasteboard_SyncDelayedDataAsync", true);
    PasteboardRefGuard ref(pasteboard);
    if (!ref) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_CAPI, "invalid pasteboard");
        return;
    }
    pasteboard = ref.get();

    if (callback == nullptr) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_CAPI, "callback is null");
        return;
    }

    std::thread thread([callback] {
        int32_t ret = PasteboardClient::GetInstance()->SyncDelayedData();
        int errCode = ERR_OK;
        if (ret != ERR_OK) {
            PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CAPI, "sync failed, ret=%{public}d", ret);
            errCode = GetMappedCode(ret);
        }
        PASTEBOARD_CHECK_AND_RETURN_LOGE(callback != nullptr, PASTEBOARD_MODULE_CAPI, "callback is null");
        PASTEBOARD_HILOGD(PASTEBOARD_MODULE_CAPI, "invoke sync callback, errCode=%{public}d", errCode);
        callback(errCode);
    });
    PasteBoardCommonUtils::SetThreadTaskName(thread, "SyncDelayedData");
    thread.detach();
}
