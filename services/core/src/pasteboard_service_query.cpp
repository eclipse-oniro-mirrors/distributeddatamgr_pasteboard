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
#include "pasteboard_service.h"

#include <dlfcn.h>
#include <sys/mman.h>

#include "ashmem.h"
#include "accesstoken_kit.h"
#include "account_manager.h"
#include "calculate_time_consuming.h"
#include "common_event_manager.h"
#include "device/dev_profile.h"
#include "distributed_file_daemon_manager.h"
#ifdef WITH_DLP
#include "dlp_permission_kit.h"
#include "dlp_permission.h"
#endif // WITH_DLP
#include "eventcenter/pasteboard_event.h"
#include "fd_san.h"
#include "hiview_adapter.h"
#include "input_method_controller.h"
#include "ipasteboard_changed_observer.h"
#include "ipc_skeleton.h"
#include "iservice_registry.h"
#include "mem_mgr_client.h"
#include "message_parcel_warp.h"
#include "os_account_manager.h"
#include "parameters.h"
#include "pasteboard_ability_manager.h"
#include "pasteboard_common.h"
#include "common/pasteboard_common_utils.h"
#include "pasteboard_delay_manager.h"
#include "pasteboard_dialog.h"
#include "pasteboard_disposable_manager.h"
#include "pasteboard_error.h"
#include "pasteboard_hilog.h"
#include "paste_data_info.h"
#include "pasteboard_event_dfx.h"
#include "pasteboard_event_ue.h"
#include "pasteboard_img_extractor.h"
#include "pasteboard_pattern.h"
#include "pasteboard_time.h"
#include "pasteboard_trace.h"
#include "pasteboard_web_controller.h"
#include "permission/permission_utils.h"
#include "remote_file_share.h"
#include "res_sched_client.h"
#include "reporter.h"
#include "distributed_module_config.h"
#include "file_mount_manager.h"
#include "pasteboard_fuse_manager.h"
#ifdef PB_SCREENLOCK_MGR_ENABLE
#include "screenlock_manager.h"
#endif // PB_SCREENLOCK_MGR_ENABLE
#include "tokenid_kit.h"
#include "uri_permission_manager_client.h"
#ifdef SCENE_BOARD_ENABLE
#include "window_manager_lite.h"
#else
#include "window_manager.h"
#endif // SCENE_BOARD_ENABLE
#ifdef PB_COCKPIT_PLATFORM_ENABLE
#include "pasteboard_subprofile_subscriber.h"
#include "os_account_subprofile_client.h"
#endif // PB_COCKPIT_PLATFORM_ENABLE

namespace OHOS {
namespace MiscServices {
using namespace Rosen;
using namespace std::chrono;
using namespace Storage::DistributedFile;
using namespace RadarReporter;
using namespace UeReporter;
namespace {
constexpr int32_t COMMON_USERID = 0;
constexpr const char *PASTEBOARD_SERVICE_SA_NAME = "pasteboard_service";
constexpr const char *PASTEBOARD_SERVICE_NAME = "PasteboardService";
constexpr const char *SECURE_PASTE_PERMISSION = "ohos.permission.SECURE_PASTE";
constexpr const char *READ_PASTEBOARD_PERMISSION = "ohos.permission.READ_PASTEBOARD";
constexpr const char *GET_DATA_APP = "GET_DATA_APP";
constexpr const char *COVER_DELAY_DATA = "COVER_DELAY_DATA";
constexpr const char *UE_PASTE = "DISTRIBUTED_PASTEBOARD_PASTE";
constexpr int64_t MIN_ASHMEM_DATA_SIZE = 32 * 1024;
constexpr int32_t E_OK_OPERATION = 0;
constexpr uid_t ANCO_SERVICE_BROKER_UID = 5557;
constexpr const char *FUSE_URI_SCHEME = "file";
constexpr const char *FUSE_URI_PATH = "/data/service/el2/clipboard_fuse/files";
} // namespace
using namespace Security::AccessToken;
using namespace OHOS::AppFileService::ModuleRemoteFileShare;

int32_t PasteboardService::ShowProgress(const std::string &progressKey, const sptr<IRemoteObject> &observer)
{
    if (!HasPasteData()) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "not pastedata, no need to show progress.");
        return static_cast<int32_t>(PasteboardError::NO_DATA_ERROR);
    }
    auto tokenId = IPCSkeleton::GetCallingTokenID();
    if (!IsFocusedApp(tokenId)) {
        PASTEBOARD_HILOGD(PASTEBOARD_MODULE_SERVICE, "not focused app, no need to show progress.");
        return static_cast<int32_t>(PasteboardError::INVALID_DATA_ERROR);
    }
    PasteboardDialog::ProgressMessageInfo message;
    std::string deviceName = "";
    bool isRemote = false;
    auto result = (GetRemoteDeviceName(deviceName, isRemote) == ERR_OK);
    if (result && isRemote) {
        message.promptText = "PromptText_PasteBoard_Remote";
        message.remoteDeviceName = deviceName;
    } else {
        message.promptText = "PromptText_PasteBoard_Local";
        message.remoteDeviceName = "";
    }
    message.isRemote = isRemote;
    message.progressKey = progressKey;

    FocusedAppInfo appInfo = GetFocusedAppInfo();
    message.left = appInfo.left;
    message.top = appInfo.top;
    message.width = static_cast<int32_t>(appInfo.width);
    message.height = static_cast<int32_t>(appInfo.height);
    message.callerToken = appInfo.abilityToken;
    message.clientCallback = observer;
    PasteboardDialog::ShowProgress(message);
    return ERR_OK;
}

int32_t PasteboardService::ShowToast(const std::string &appName, int32_t userId, int32_t displayId)
{
    auto callingUid = IPCSkeleton::GetCallingUid();
    if (callingUid != ANCO_SERVICE_BROKER_UID) {
        PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE,
            "not anco, skip ShowToast, callingUid=%{public}d", callingUid);
        return static_cast<int32_t>(PasteboardError::E_OK);
    }
    if (!switch_.GetAccessToastSwitch(userId)) {
        PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "access toast switch off, skip");
        return static_cast<int32_t>(PasteboardError::E_OK);
    }
    PasteboardDialog::ToastMessageInfo message;
    message.appName = appName;
    message.displayId = displayId;
    std::thread thread([message]() {
        PasteboardDialog::ShowToast(message);
    });
    thread.detach();
    return static_cast<int32_t>(PasteboardError::E_OK);
}

bool PasteboardService::WriteRawData(const void *data, int64_t size, int &serFd)
{
    MessageParcelWarp messageData;
    PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(data != nullptr, false, PASTEBOARD_MODULE_SERVICE, "data is null");
    PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(0 < size && size <= messageData.GetRawDataSize(), false,
        PASTEBOARD_MODULE_SERVICE, "size invalid, size:%{public}" PRId64, size);

    int fd = AshmemCreate("WriteRawData Ashmem", size);
    PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(fd >= 0, false, PASTEBOARD_MODULE_SERVICE, "ashmem create failed");
    fdsan_exchange_owner_tag(fd, 0, PASTEBOARD_FD_TAG);

    int32_t result = AshmemSetProt(fd, PROT_READ | PROT_WRITE);
    if (result < 0) {
        fdsan_close_with_tag(fd, PASTEBOARD_FD_TAG);
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "ashmem set prot failed");
        return false;
    }
    void *ptr = ::mmap(nullptr, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (ptr == MAP_FAILED) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "mmap failed, fd:%{public}d", fd);
        fdsan_close_with_tag(fd, PASTEBOARD_FD_TAG);
        return false;
    }
    if (!messageData.MemcpyData(ptr, static_cast<size_t>(size), data, size)) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "memcpy_s failed, fd:%{public}d", fd);
        ::munmap(ptr, size);
        fdsan_close_with_tag(fd, PASTEBOARD_FD_TAG);
        return false;
    }
    ::munmap(ptr, size);
    serFd = fd;
    PASTEBOARD_HILOGD(PASTEBOARD_MODULE_SERVICE, "Write data end. fd:%{public}d size:%{public}" PRId64, serFd, size);
    return true;
}

CommonInfo PasteboardService::GetCommonState(int64_t dataSize)
{
    CommonInfo commonInfo;
    commonInfo.currentAccountId = GetAppInfo(IPCSkeleton::GetCallingTokenID()).userId;
    commonInfo.deviceType = DMAdapter::GetInstance().GetLocalDeviceType();
    commonInfo.dataSize = dataSize;
    return commonInfo;
}

void PasteboardService::SetRadarEvent(const AppInfo &appInfo, PasteData &data, bool isPeerOnline,
    RadarReportInfo &radarReportInfo, const std::string &peerNetId)
{
#ifdef PB_DEVICE_MANAGER_ENABLE
    DmDeviceInfo remoteDevice;
    auto ret = DMAdapter::GetInstance().GetRemoteDeviceInfo(peerNetId, remoteDevice);
    if (ret == static_cast<int32_t>(PasteboardError::E_OK)) {
        DeviceManager::GetInstance().GetNetworkTypeByNetworkId(PASTEBOARD_SERVICE_SA_NAME, peerNetId,
            radarReportInfo.pasteInfo.networkType);
    }
#endif
    std::string peerUdid = DMAdapter::GetInstance().GetUdidByNetworkId(peerNetId);
    radarReportInfo.stageRes = DFX_SUCCESS;
    radarReportInfo.bundleName = appInfo.bundleName;
    radarReportInfo.description = data.GetReportDescription();
    radarReportInfo.pasteInfo.onlineDevNum = DMAdapter::GetInstance().GetDeviceNum();
    radarReportInfo.pasteInfo.peerNetId = PasteboardDfxUntil::GetAnonymousID(peerNetId);
    radarReportInfo.pasteInfo.peerUdid = PasteboardDfxUntil::GetAnonymousID(peerUdid);
    radarReportInfo.pasteInfo.peerBundleName = data.GetOriginAuthority().first;
    radarReportInfo.pasteInfo.isPeerOnline = isPeerOnline;
}

void PasteboardService::SetUeEvent(const AppInfo &appInfo, PasteData &data, bool isPeerOnline,
    UeReportInfo &ueReportInfo, const std::string &peerNetId)
{
#ifdef PB_DEVICE_MANAGER_ENABLE
    DmDeviceInfo remoteDevice;
    auto ret = DMAdapter::GetInstance().GetRemoteDeviceInfo(peerNetId, remoteDevice);
    if (ret == static_cast<int32_t>(PasteboardError::E_OK)) {
        DeviceManager::GetInstance().GetNetworkTypeByNetworkId(PASTEBOARD_SERVICE_SA_NAME, peerNetId,
            ueReportInfo.pasteInfo.networkType);
    }
#endif
    ueReportInfo.bundleName = appInfo.bundleName;
    ueReportInfo.dataType = data.GenerateDataType();
    ueReportInfo.pasteInfo.peerBundleName = data.GetOriginAuthority().first;
    ueReportInfo.pasteInfo.isDistributed = data.IsRemote();
    ueReportInfo.pasteInfo.isPeerOnline = isPeerOnline;
    ueReportInfo.pasteInfo.onlineDevNum = DMAdapter::GetInstance().GetDeviceNum();
    ueReportInfo.description = data.GetReportDescription();
    ueReportInfo.timestamp = data.GetProperty().timestamp;
}

int32_t PasteboardService::GetPasteData(int32_t userId, int &fd, int64_t &size, std::vector<uint8_t> &rawData,
    uint32_t pasteSeqId, int32_t &syncTime, int32_t &realErrCode)
{
    fd = -1;
    std::string pasteId = PasteData::CreatePasteId("GetPasteData", pasteSeqId, IPCSkeleton::GetCallingPid());
    UeReportInfo ueReportInfo;
    AppInfo appInfo;
    if (IsValidUserId(userId)) {
        PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(GetAndCheckByUserAppInfo(appInfo, userId) == ERR_OK,
            static_cast<int32_t>(PasteboardError::INVALID_USERID_ERROR), PASTEBOARD_MODULE_SERVICE,
            "check failed, userId=%{public}d", userId);
    } else {
        appInfo = GetAppInfo(IPCSkeleton::GetCallingTokenID());
        if (appInfo.userId == ERROR_USERID) {
            return static_cast<int32_t>(PasteboardError::INVALID_USERID_ERROR);
        }
    }
    int32_t ret = GetPasteDataInner(appInfo, fd, size, rawData, pasteId, syncTime, ueReportInfo);
    if (fd == -1) {
        fd = AshmemCreate("GetPasteData Ashmem", 1);
        PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(fd >= 0, static_cast<int32_t>(PasteboardError::SERIALIZATION_ERROR),
            PASTEBOARD_MODULE_SERVICE, "ashmem create failed");
        fdsan_exchange_owner_tag(fd, 0, PASTEBOARD_FD_TAG);
    }
    ueReportInfo.ret = (ret == static_cast<int32_t>(PasteboardError::E_OK) ? E_OK_OPERATION : ret);
    ueReportInfo.commonInfo = GetCommonState(size);
    UE_REPORT(UE_PASTE, ueReportInfo,
        "IS_DISTRIBUTED_PASTEBOARD", ueReportInfo.pasteInfo.isDistributed,
        "RECORD_NUM", ueReportInfo.description.recordNum,
        "DATA_SIZE", ueReportInfo.commonInfo.dataSize,
        "CURRENT_ACCOUNT_ID", ueReportInfo.commonInfo.currentAccountId,
        "PEER_BUNDLE_NAME", ueReportInfo.pasteInfo.peerBundleName,
        "IS_PEER_ONLINE", ueReportInfo.pasteInfo.isPeerOnline,
        "ONLINE_DEV_NUM", ueReportInfo.pasteInfo.onlineDevNum,
        "NETWORK_TYPE", ueReportInfo.pasteInfo.networkType,
        "ENTRY_NUM", ueReportInfo.description.entryNum,
        "MIMETYPES", ueReportInfo.description.mimeTypes,
        "DATA_TIMESTAMP", ueReportInfo.timestamp);
    realErrCode = ret;
    return 0;
}

int32_t PasteboardService::GetPasteDataInner(const AppInfo &appInfo, int &fd, int64_t &size,
    std::vector<uint8_t> &rawData, const std::string &pasteId, int32_t &syncTime, UeReportInfo &ueReportInfo)
{
    PasteboardTrace tracer("PasteboardService GetPasteData");
    PasteData data{};
    data.SetPasteId(pasteId);
    auto callPid = IPCSkeleton::GetCallingPid();
    bool developerMode = OHOS::system::GetBoolParameter("const.security.developermode.state", false);
    bool isTestServerSetPasteData = developerMode && setPasteDataUId_.load() == TEST_SERVER_UID;
    if (!VerifyPermission(appInfo.tokenId) && !isTestServerSetPasteData) {
        RADAR_REPORT(DFX_GET_PASTEBOARD, DFX_CHECK_GET_AUTHORITY, DFX_SUCCESS, GET_DATA_APP, appInfo.bundleName,
            RadarReporter::CONCURRENT_ID, data.GetPasteId());
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "check permission failed, callingPid is %{public}d", callPid);
        HiViewAdapter::ReportUseBehaviour(data, HiViewAdapter::PASTE_STATE,
            static_cast<int32_t>(PasteboardError::PERMISSION_VERIFICATION_ERROR));
        return static_cast<int32_t>(PasteboardError::PERMISSION_VERIFICATION_ERROR);
    }
    bool isPeerOnline = false;
    std::string peerNetId = "";
    std::string peerUdid = "";
    RadarReportInfo radarReportInfo;
    radarReportInfo.pasteInfo.pasteId = data.GetPasteId();
    auto ret = GetData(appInfo, data, syncTime, isPeerOnline, peerNetId, peerUdid);
    data.SetBundleInfo(appInfo.bundleName, appInfo.appIndex);
    SetUeEvent(appInfo, data, isPeerOnline, ueReportInfo, peerNetId);
    SetRadarEvent(appInfo, data, isPeerOnline, radarReportInfo, peerNetId);
    if (ret != static_cast<int32_t>(PasteboardError::E_OK)) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE,
            "data is invalid, ret is %{public}d, callPid is %{public}d, tokenId is %{public}d",
            ret, callPid, appInfo.tokenId);
        HiViewAdapter::ReportUseBehaviour(data, HiViewAdapter::PASTE_STATE, ret);
        radarReportInfo.commonInfo = GetCommonState(-1);
        PASTE_RADAR_REPORT(DFX_GET_PASTEBOARD, DFX_GET_DATA_INFO, radarReportInfo);
        return ret;
    }
    if (IsBlockedBySecurityGuard(data, appInfo.tokenId)) {
        return static_cast<int32_t>(PasteboardError::PERMISSION_VERIFICATION_ERROR);
    }

    HandleDelayDataAndFuse(appInfo, data);

    ret = DealData(fd, size, rawData, data);
    radarReportInfo.commonInfo = GetCommonState(size);
    PASTE_RADAR_REPORT(DFX_GET_PASTEBOARD, DFX_GET_DATA_INFO, radarReportInfo);
    ShowHintToast(appInfo, data);
    return ret;
}

void PasteboardService::HandleDelayDataAndFuse(const AppInfo &appInfo, const PasteData &data)
{
    delayDataId_ = data.GetDataId();
    delayTokenId_ = appInfo.tokenId;
    if (HasVirtualFileData()) {
        int32_t fuseRet = fuse_->OnGetData(appInfo.userId);
        if (fuseRet != 0) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "OnGetData failed, ret:%{public}d, userId:%{public}d",
                fuseRet, appInfo.userId);
        }
    }
}

int32_t PasteboardService::DealData(int &fd, int64_t &size, std::vector<uint8_t> &rawData, PasteData &data)
{
    std::vector<uint8_t> pasteDataTlv(0);
    {
        std::shared_lock<std::shared_mutex> read(pasteDataMutex_);
        if (!data.Encode(pasteDataTlv)) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "Failed to encode pastedata in TLV");
            HiViewAdapter::ReportUseBehaviour(data, HiViewAdapter::PASTE_STATE, ERR_INVALID_VALUE);
            return static_cast<int32_t>(PasteboardError::SERIALIZATION_ERROR);
        }
    }
    int64_t tlvSize = static_cast<int64_t>(pasteDataTlv.size());
    int serviceFd = -1;
    if (tlvSize > MIN_ASHMEM_DATA_SIZE) {
        bool res = WriteRawData(pasteDataTlv.data(), tlvSize, serviceFd);
        if (!res) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "Failed to WriteRawData:%{public}" PRId64, tlvSize);
            return static_cast<int32_t>(PasteboardError::SERIALIZATION_ERROR);
        }
        pasteDataTlv.clear();
    } else {
        serviceFd = AshmemCreate("DealData Ashmem", 1);
        PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(serviceFd >= 0,
            static_cast<int32_t>(PasteboardError::SERIALIZATION_ERROR),
            PASTEBOARD_MODULE_SERVICE, "create fd failed");
        fdsan_exchange_owner_tag(serviceFd, 0, PASTEBOARD_FD_TAG);
    }
    size = tlvSize;
    fd = serviceFd;
    rawData = std::move(pasteDataTlv);
    HiViewAdapter::ReportUseBehaviour(data, HiViewAdapter::PASTE_STATE, ERR_OK);
    PASTEBOARD_HILOGD(PASTEBOARD_MODULE_SERVICE, "DealData fd:%{public}d, size:%{public}" PRId64, fd, size);
    return ERR_OK;
}

void PasteboardService::AddPermissionRecord(uint32_t tokenId, bool isReadGrant, bool isSecureGrant)
{
    if (AccessTokenKit::GetTokenTypeFlag(tokenId) != TOKEN_HAP) {
        return;
    }
    bool isGrant = isReadGrant || isSecureGrant;
    if (!isGrant) {
        return;
    }
    auto permUsedType = static_cast<PermissionUsedType>(AccessTokenKit::GetPermissionUsedType(
        tokenId, isSecureGrant ? SECURE_PASTE_PERMISSION : READ_PASTEBOARD_PERMISSION));
    AddPermParamInfo info;
    info.tokenId = tokenId;
    info.permissionName = READ_PASTEBOARD_PERMISSION;
    info.successCount = 1;
    info.failCount = 0;
    info.type = permUsedType;
    int32_t result = PrivacyKit::AddPermissionUsedRecord(info);
    if (result != RET_SUCCESS) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "add record failed, result is %{public}d", result);
    }
    return;
}

int32_t PasteboardService::GetData(const AppInfo &appInfo, PasteData &data, int32_t &syncTime,
    bool &isPeerOnline, std::string &peerNetId, std::string &peerUdid)
{
    CalculateTimeConsuming::SetBeginTime();
    int32_t userId = appInfo.userId;
    int32_t result = static_cast<int32_t>(PasteboardError::E_OK);
    std::string pasteId = data.GetPasteId();
    std::shared_ptr<BlockObject<int32_t>> pasteBlock = nullptr;
    auto [distRet, distEvt] = GetValidDistributeEvent(userId);
    if (distRet == static_cast<int32_t>(PasteboardError::GET_SAME_REMOTE_DATA)) {
        auto isPasting = taskMgr_.IsRemoteDataPasting(distEvt);
        if (isPasting) {
            PASTEBOARD_HILOGW(PASTEBOARD_MODULE_SERVICE, "wait remote data, seqId=%{public}u", distEvt.seqId);
            taskMgr_.WaitRemoteData(distEvt);
        }
    }
    if (distRet != static_cast<int32_t>(PasteboardError::E_OK) ||
        GetScreenStatus(userId) != ScreenEvent::ScreenUnlocked) {
        auto currentEvent = GetCurrentEvent();
        pasteBlock = EstablishP2PLinkTask(pasteId, currentEvent);
        result = GetLocalData(appInfo, data);
        if (distRet == static_cast<int32_t>(PasteboardError::GET_SAME_REMOTE_DATA)) {
            peerNetId = currentEvent.deviceId;
            peerUdid = DMAdapter::GetInstance().GetUdidByNetworkId(peerNetId);
        }
    } else {
        pasteBlock = EstablishP2PLinkTask(pasteId, distEvt);
        result = GetRemoteData(userId, distEvt, data, syncTime);
        if (result == static_cast<int32_t>(PasteboardError::REMOTE_DATA_SIZE_EXCEEDED)) {
            HandleGetDataError(result, pasteBlock, distEvt.deviceId, pasteId);
            result = GetLocalData(appInfo, data);
        } else {
            peerNetId = distEvt.deviceId;
            peerUdid = DMAdapter::GetInstance().GetUdidByNetworkId(peerNetId);
        }
    }
    HandleNotificationsAndStatusChecks(appInfo, data, peerNetId, isPeerOnline);
    PublishServiceState(data, syncTime, peerNetId, pasteBlock);

    if (result != static_cast<int32_t>(PasteboardError::E_OK)) {
        HandleGetDataError(result, pasteBlock, distEvt.deviceId, pasteId);
        return result;
    }
    return CheckAndGrantRemoteUri(data, appInfo, pasteId, pasteBlock);
}

void PasteboardService::HandleNotificationsAndStatusChecks(const AppInfo &appInfo,
    const PasteData &data, const std::string &peerNetId, bool &isPeerOnline)
{
    uint32_t observerMapSize = 0;
    {
        std::lock_guard<std::mutex> lock(observerMutex_);
        observerMapSize = observerEventMap_.size();
    }
    if (observerMapSize != 0) {
        std::string targetBundleName = GetAppBundleName(appInfo);
        NotifyObservers(targetBundleName, appInfo.userId, PasteboardEventStatus::PASTEBOARD_READ);
    }
    if (!peerNetId.empty()) {
        isPeerOnline = DMAdapter::GetInstance().IsDeviceOnline(peerNetId);
    }
}

void PasteboardService::PublishServiceState(const PasteData &data, int32_t syncTime,
    const std::string &peerNetId, std::shared_ptr<BlockObject<int32_t>> pasteBlock)
{
    auto plugin = GetClipPlugin();
    bool isNeedPublishState = data.IsRemote() && syncTime != 0 && pasteBlock == nullptr && plugin != nullptr;
    if (isNeedPublishState) {
        auto status = plugin->PublishServiceState(peerNetId, ClipPlugin::ServiceStatus::IDLE);
        if (status != RESULT_OK) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "Publish state idle error, status:%{public}d", status);
        }
    }
}

void PasteboardService::HandleGetDataError(int32_t result, std::shared_ptr<BlockObject<int32_t>> pasteBlock,
    const std::string &deviceId, const std::string &pasteId)
{
    PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "get local or remote data err:%{public}d", result);
    if (pasteBlock) {
        PasteComplete(deviceId, pasteId);
    }
}

PasteboardService::RemoteDataTaskManager::DataTask PasteboardService::RemoteDataTaskManager::GetRemoteDataTask(
    const Event &event)
{
    auto key = event.deviceId + std::to_string(event.seqId);
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = dataTasks_.find(key);
    if (it == dataTasks_.end()) {
        it = dataTasks_.emplace(key, std::make_shared<TaskContext>()).first;
    }

    if (it == dataTasks_.end()) {
        return std::make_pair(nullptr, false);
    }

    return std::make_pair(it->second, it->second->pasting_.exchange(true));
}

void PasteboardService::RemoteDataTaskManager::Notify(const Event &event, std::shared_ptr<PasteDateTime> data)
{
    auto key = event.deviceId + std::to_string(event.seqId);
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = dataTasks_.find(key);
    if (it == dataTasks_.end()) {
        return;
    }
    auto &task = it->second;
    task->data_ = data;
    task->getDataBlocks_.ForEach([](const auto &key, auto value) -> bool {
        value->SetValue(true);
        return false;
    });
}

std::shared_ptr<PasteDateTime> PasteboardService::RemoteDataTaskManager::WaitRemoteData(const Event &event)
{
    std::shared_ptr<PasteboardService::RemoteDataTaskManager::TaskContext> task;
    {
        auto key = event.deviceId + std::to_string(event.seqId);
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = dataTasks_.find(key);
        if (it == dataTasks_.end()) {
            return nullptr;
        }

        task = it->second;
    }

    auto key = ++mapKey_;
    auto block = std::make_shared<BlockObject<bool>>(GET_REMOTE_DATA_WAIT_TIME);
    task->getDataBlocks_.InsertOrAssign(key, block);
    block->GetValue();

    task->getDataBlocks_.Erase(key);
    return task->data_;
}

void PasteboardService::RemoteDataTaskManager::ClearRemoteDataTask(const Event &event)
{
    auto key = event.deviceId + std::to_string(event.seqId);
    std::lock_guard<std::mutex> lock(mutex_);
    dataTasks_.erase(key);
}

bool PasteboardService::IsBasicType(const std::string &mimeType)
{
    if (mimeType == MIMETYPE_TEXT_HTML || mimeType == MIMETYPE_TEXT_PLAIN || mimeType == MIMETYPE_TEXT_URI ||
        mimeType == MIMETYPE_PIXELMAP || mimeType == MIMETYPE_AUTOFILL_SECURE) {
        return true;
    }
    return false;
}

int32_t PasteboardService::GetMimeTypes(std::vector<std::string> &funcResult)
{
    auto userId = GetAppInfo(IPCSkeleton::GetCallingTokenID()).userId;
    if (GetScreenStatus(userId) == ScreenEvent::ScreenUnlocked) {
        auto [distRet, distEvt] = GetValidDistributeEvent(userId);
        if (distRet == static_cast<int32_t>(PasteboardError::E_OK)) {
            if (distEvt.version != ClipPlugin::InfoType::DEFAULT) {
                return GetRemoteMimeTypes(funcResult, distEvt);
            }
            PasteData data;
            int32_t syncTime = 0;
            int32_t ret = GetRemoteData(userId, distEvt, data, syncTime);
            PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(ret == static_cast<int32_t>(PasteboardError::E_OK),
                static_cast<int32_t>(PasteboardError::GET_REMOTE_DATA_ERROR),
                PASTEBOARD_MODULE_SERVICE, "get remote data failed, ret=%{public}d", ret);
        }
    }
    funcResult = GetLocalMimeTypes();
    return ERR_OK;
}

int32_t PasteboardService::GetPasteDataInfo(PasteDataInfo &pasteDataInfo)
{
    auto userId = GetAppInfo(IPCSkeleton::GetCallingTokenID()).userId;
    PASTEBOARD_HILOGD(PASTEBOARD_MODULE_SERVICE, "GetDataInfo userId: %{public}d, clips_ find: %{public}d",
        userId, clips_.Find(userId).first);
    auto it = clips_.Find(userId);
    PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(it.first, static_cast<int32_t>(PasteboardError::NO_DATA_ERROR),
        PASTEBOARD_MODULE_SERVICE, "Can not find data. userId: %{public}d", userId);
    if (it.second == nullptr) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "data is nullptr. userId: %{public}d", userId);
        return static_cast<int32_t>(PasteboardError::NO_DATA_ERROR);
    }
    auto &pasteData = *(it.second);
    std::shared_lock<std::shared_mutex> read(pasteDataMutex_);
    auto ret = IsDataValid(pasteData, IPCSkeleton::GetCallingTokenID(), userId);
    PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(ret == static_cast<int32_t>(PasteboardError::E_OK), ret,
        PASTEBOARD_MODULE_SERVICE, "pasteData is invalid, ret is %{public}d", ret);
    
    pasteDataInfo.isDelayedData = pasteData.IsDelayData();
    pasteDataInfo.isDelayedRecord = pasteData.IsDelayRecord();
    pasteDataInfo.mimeTypes = pasteData.GetMimeTypes();
    pasteDataInfo.rawDataSize = pasteData.rawDataSize_;

    int32_t textSize = 0;
    int32_t htmlSize = 0;
    for (size_t i = 0; i < pasteData.GetRecordCount(); ++i) {
        auto record = pasteData.GetRecordAt(i);
        if (record == nullptr) {
            continue;
        }
        auto plainText = record->GetPlainTextV0();
        if (plainText != nullptr) {
            textSize += static_cast<int32_t>(plainText->size());
        }
        auto htmlText = record->GetHtmlTextV0();
        if (htmlText != nullptr) {
            htmlSize += static_cast<int32_t>(htmlText->size());
        }
    }
    pasteDataInfo.textDataSize = textSize;
    pasteDataInfo.htmlDataSize = htmlSize;

    return ERR_OK;
}

int32_t PasteboardService::HasDataType(const std::string &mimeType, bool &funcResult)
{
    auto ret = PasteBoardCommon::IsValidMimeType(mimeType);
    PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(ret, static_cast<int32_t>(PasteboardError::INVALID_PARAM_ERROR),
        PASTEBOARD_MODULE_SERVICE, "Parameter error. MimeType size=%{public}zu.", mimeType.size());
    funcResult = HasDataType(mimeType);
    return ERR_OK;
}

bool PasteboardService::HasDataType(const std::string &mimeType)
{
    auto tokenId = IPCSkeleton::GetCallingTokenID();
    auto userId = GetAppInfo(tokenId).userId;
    if (userId == ERROR_USERID) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "userId invalid.");
        return false;
    }
    if (GetScreenStatus(userId) == ScreenEvent::ScreenUnlocked) {
        auto [distRet, distEvt] = GetValidDistributeEvent(userId);
        if (distRet == static_cast<int32_t>(PasteboardError::E_OK)) {
            auto it = std::find(distEvt.dataType.begin(), distEvt.dataType.end(), mimeType);
            if (it != distEvt.dataType.end()) {
                return true;
            }
            if (IsBasicType(mimeType)) {
                return false;
            }
            if (distEvt.version != ClipPlugin::InfoType::DEFAULT) {
                return HasRemoteDataType(mimeType, distEvt);
            }
            PasteData data;
            int32_t syncTime = 0;
            if (GetRemoteData(userId, distEvt, data, syncTime) != static_cast<int32_t>(PasteboardError::E_OK)) {
                return false;
            }
        }
    }
    return HasLocalDataType(mimeType, tokenId, userId);
}

int32_t PasteboardService::HasUtdType(const std::string &utdType, bool &funcResult)
{
    PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(!utdType.empty(), false, PASTEBOARD_MODULE_SERVICE, "parameter is invalid");
    funcResult = HasUtdType(utdType);
    return ERR_OK;
}

bool PasteboardService::HasUtdType(const std::string &utdType)
{
    auto tokenId = IPCSkeleton::GetCallingTokenID();
    auto appInfo = GetAppInfo(tokenId);
    auto userId = appInfo.userId;
    auto screenStatus = GetScreenStatus(appInfo.userId);
    PasteData data;
    if (screenStatus == ScreenEvent::ScreenUnlocked) {
        auto [distRet, distEvt] = GetValidDistributeEvent(userId);
        if (distRet == static_cast<int32_t>(PasteboardError::E_OK)) {
            int32_t syncTime = 0;
            if (GetRemoteData(userId, distEvt, data, syncTime) != static_cast<int32_t>(PasteboardError::E_OK)) {
                return false;
            }
            return data.HasUtdType(utdType);
        }
    }
    auto it = clips_.Find(userId);
    if (!it.first) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "can not find data. userId: %{public}d, utdType: %{public}s",
            userId, utdType.c_str());
        return false;
    }
    if (it.second == nullptr) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "data is nullptr. userId: %{public}d, utdType: %{public}s",
            userId, utdType.c_str());
        return false;
    }
    std::shared_lock<std::shared_mutex> read(pasteDataMutex_);
    auto ret = IsDataValid(*(it.second), tokenId, appInfo.userId);
    if (ret != static_cast<int32_t>(PasteboardError::E_OK)) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE,
            "pasteData is invalid, tokenId is %{public}d, userId: %{public}d,"
            "utdType: %{public}s, ret is %{public}d",
            tokenId, userId, utdType.c_str(), ret);
        return false;
    }
    if (it.second->GetScreenStatus() > screenStatus) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE,
            "current screen is %{public}d, set data screen is %{public}d."
            "userId: %{public}d, utdType: %{public}s",
            screenStatus, it.second->GetScreenStatus(), userId, utdType.c_str());
        return false;
    }
    return it.second->HasUtdType(utdType);
}

int32_t PasteboardService::DetectPatterns(const std::vector<Pattern> &patternsToCheck,
    std::vector<Pattern> &funcResult)
{
    auto tokenId = IPCSkeleton::GetCallingTokenID();
    auto userId = GetAppInfo(tokenId).userId;
    if (userId == ERROR_USERID) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "userId invalid.");
        return static_cast<int32_t>(PasteboardError::INVALID_USERID_ERROR);
    }
    bool hasPlain = HasLocalDataType(MIMETYPE_TEXT_PLAIN, tokenId, userId);
    bool hasHTML = HasLocalDataType(MIMETYPE_TEXT_HTML, tokenId, userId);
    if (!hasHTML && !hasPlain) {
        PASTEBOARD_HILOGW(PASTEBOARD_MODULE_SERVICE, "no text");
        std::vector<Pattern>().swap(funcResult);
        return static_cast<int32_t>(PasteboardError::NO_DATA_ERROR);
    }
    auto it = clips_.Find(userId);
    if (!it.first) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "error, no PasteData!");
        std::vector<Pattern>().swap(funcResult);
        return static_cast<int32_t>(PasteboardError::NO_DATA_ERROR);
    }
    std::shared_ptr<PasteData> pasteData = it.second;
    const std::set<Pattern> patterns(patternsToCheck.begin(), patternsToCheck.end());
    std::set<Pattern> result = {};
    {
        std::shared_lock<std::shared_mutex> read(pasteDataMutex_);
        result = OHOS::MiscServices::PatternDetection::Detect(patterns, *pasteData, hasHTML, hasPlain);
    }
    funcResult.assign(result.begin(), result.end());
    return ERR_OK;
}

std::pair<int32_t, ClipPlugin::GlobalEvent> PasteboardService::GetValidDistributeEvent(int32_t user)
{
    Event evt;
    std::shared_ptr<ClipPlugin> plugin = nullptr;
    {
        std::lock_guard<decltype(mutex)> lockGuard(mutex);
        plugin = clipPlugin_;
    }
    if (plugin == nullptr) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "plugin is null");
        return std::make_pair(static_cast<int32_t>(PasteboardError::PLUGIN_IS_NULL), evt);
    }
    PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(plugin->IsWiFiEnable(),
        std::make_pair(static_cast<int32_t>(PasteboardError::GET_LOCAL_DATA), evt), PASTEBOARD_MODULE_SERVICE,
        "wifi is disabled");
#ifdef PB_COCKPIT_PLATFORM_ENABLE
    auto events = plugin->GetTopEvents(1, user);
#else
    auto events = plugin->GetTopEvents(1, ERROR_USERID);
#endif
    if (events.empty()) {
        PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "plugin event is empty");
        return std::make_pair(static_cast<int32_t>(PasteboardError::PLUGIN_EVENT_EMPTY), evt);
    }
    evt = events[0];
    auto currentEvent = GetCurrentEvent();
    if (evt.deviceId == DMAdapter::GetInstance().GetLocalNetworkId() || evt.expiration < currentEvent.expiration) {
        PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "get local data");
        return std::make_pair(static_cast<int32_t>(PasteboardError::GET_LOCAL_DATA), evt);
    }
    if (evt.account != AccountManager::GetInstance().GetCurrentAccount()) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "account error");
        return std::make_pair(static_cast<int32_t>(PasteboardError::INVALID_EVENT_ACCOUNT), evt);
    }
#ifdef PB_DEVICE_MANAGER_ENABLE
    DmDeviceInfo remoteDevice;
    int32_t ret = DMAdapter::GetInstance().GetRemoteDeviceInfo(evt.deviceId, remoteDevice);
    if (ret != static_cast<int32_t>(PasteboardError::E_OK)) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "deviceId: %{public}.6s is offline", evt.deviceId.c_str());
        return std::make_pair(ret, evt);
    }

    if (evt.deviceId == currentEvent.deviceId && evt.seqId == currentEvent.seqId &&
        evt.expiration == currentEvent.expiration) {
        PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "get same remote data");
        return std::make_pair(static_cast<int32_t>(PasteboardError::GET_SAME_REMOTE_DATA), evt);
    }
    uint64_t curTime =
        static_cast<uint64_t>(PasteBoardTime::GetBootTimeMs());
    ret = evt.status == ClipPlugin::EVT_NORMAL ? ret : static_cast<int32_t>(PasteboardError::INVALID_EVENT_STATUS);
    PASTEBOARD_CHECK_AND_RETURN_RET_LOGE((curTime != 0 && evt.expiration != EXPIRATION_INTERVAL),
        std::make_pair(static_cast<int32_t>(PasteboardError::GET_BOOTTIME_FAILED), evt),
        PASTEBOARD_MODULE_SERVICE, "Failed to get the time."
        "expiration = %{public}" PRIu64 ", curTime = %{public}" PRIu64, evt.expiration, curTime);
    ret = curTime < evt.expiration ? ret : static_cast<int32_t>(PasteboardError::DATA_EXPIRED_ERROR);
    return std::make_pair(ret, evt);
#else
    return std::make_pair(static_cast<int32_t>(PasteboardError::NOT_SUPPORT), evt);
#endif
}

std::vector<std::string> PasteboardService::GetLocalMimeTypes()
{
    auto userId = GetAppInfo(IPCSkeleton::GetCallingTokenID()).userId;
    auto it = clips_.Find(userId);
    if (!it.first) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "can not find data. userId: %{public}d", userId);
        return {};
    }
    if (it.second == nullptr) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "data is nullptr. userId: %{public}d", userId);
        return {};
    }
    auto tokenId = IPCSkeleton::GetCallingTokenID();
    std::shared_lock<std::shared_mutex> read(pasteDataMutex_);
    auto ret = IsDataValid(*(it.second), tokenId, userId);
    if (ret != static_cast<int32_t>(PasteboardError::E_OK)) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE,
            "pasteData is invalid, tokenId is %{public}d, userId: %{public}d, ret is %{public}d",
            tokenId, userId, ret);
        return {};
    }
    return it.second->GetMimeTypes();
}

bool PasteboardService::HasLocalDataType(const std::string &mimeType, uint32_t tokenId, int32_t userId)
{
    auto it = clips_.Find(userId);
    if (!it.first) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "can not find data. userId: %{public}d, mimeType: %{public}s",
            userId, mimeType.c_str());
        return false;
    }
    if (it.second == nullptr) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "data is nullptr. userId: %{public}d, mimeType: %{public}s",
            userId, mimeType.c_str());
        return false;
    }
    auto screenStatus = GetScreenStatus(userId);
    std::shared_lock<std::shared_mutex> read(pasteDataMutex_);
    auto ret = IsDataValid(*(it.second), tokenId, userId);
    if (ret != static_cast<int32_t>(PasteboardError::E_OK)) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE,
            "pasteData is invalid, tokenId is %{public}d, userId: %{public}d,"
            "mimeType: %{public}s, ret is %{public}d",
            tokenId, userId, mimeType.c_str(), ret);
        return false;
    }
    if (it.second->GetScreenStatus() > screenStatus) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE,
            "current screen is %{public}d, set data screen is %{public}d."
            "userId: %{public}d, mimeType: %{public}s",
            screenStatus, it.second->GetScreenStatus(), userId, mimeType.c_str());
        return false;
    }
    std::vector<std::string> mimeTypes = it.second->GetMimeTypes();
    auto isExistType = std::find(mimeTypes.begin(), mimeTypes.end(), mimeType) != mimeTypes.end();
    return isExistType;
}

int32_t PasteboardService::WritePasteData(
    int fd, int64_t rawDataSize, const std::vector<uint8_t> &buffer, PasteData &pasteData, bool &hasData)
{
    if (rawDataSize > MIN_ASHMEM_DATA_SIZE) {
        auto actualSize = AshmemGetSize(fd);
        if (actualSize < 0 || rawDataSize > actualSize) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE,
                "rawDataSize invalid, actualSize=%{public}d, rawDataSize:%{public}" PRId64, actualSize, rawDataSize);
            CloseSharedMemFd(fd);
            return static_cast<int32_t>(PasteboardError::INVALID_DATA_SIZE);
        }
        void *ptr = ::mmap(nullptr, rawDataSize, PROT_READ, MAP_SHARED, fd, 0);
        if (ptr == MAP_FAILED) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "mmap failed, size:%{public}" PRId64, rawDataSize);
            CloseSharedMemFd(fd);
            return static_cast<int32_t>(PasteboardError::INVALID_DATA_ERROR);
        }
        const uint8_t *rawData = reinterpret_cast<const uint8_t *>(ptr);
        if (rawData == nullptr) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "rawData is nullptr, size:%{public}" PRId64, rawDataSize);
            ::munmap(ptr, rawDataSize);
            CloseSharedMemFd(fd);
            return static_cast<int32_t>(PasteboardError::INVALID_DATA_ERROR);
        }
        std::vector<uint8_t> pasteDataTlv(rawData, rawData + rawDataSize);
        hasData = pasteData.Decode(pasteDataTlv);
        ::munmap(ptr, rawDataSize);
    } else {
        hasData = pasteData.Decode(buffer);
    }
    CloseSharedMemFd(fd);
    pasteData.rawDataSize_ = rawDataSize;
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "set local data, dataSize=%{public}" PRId64, rawDataSize);
    return static_cast<int32_t>(PasteboardError::E_OK);
}

int32_t PasteboardService::SubscribeDisposableObserver(const sptr<IPasteboardDisposableObserver> &observer,
    int32_t targetWindowId, DisposableType type, uint32_t maxLength)
{
    constexpr pid_t SELECTION_SERVICE_UID = 1080;
    pid_t uid = IPCSkeleton::GetCallingUid();
    PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(uid == SELECTION_SERVICE_UID,
        static_cast<int32_t>(PasteboardError::NOT_SUPPORT), PASTEBOARD_MODULE_SERVICE, "not support");

    pid_t pid = IPCSkeleton::GetCallingPid();
    auto tokenId = IPCSkeleton::GetCallingTokenID();
    DisposableInfo info(pid, tokenId, targetWindowId, type, maxLength, observer);
    int32_t ret = DisposableManager::GetInstance().AddDisposableInfo(info);
    PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(ret == static_cast<int32_t>(PasteboardError::E_OK), ret,
        PASTEBOARD_MODULE_SERVICE, "add observer info failed, ret=%{public}d", ret);
    return ERR_OK;
}

int32_t PasteboardService::SetPasteDataInner(const AppInfo &appInfo, int fd, int64_t rawDataSize,
    const std::vector<uint8_t> &buffer, const sptr<IPasteboardDelayGetter> &delayGetter,
    const sptr<IPasteboardEntryGetter> &entryGetter)
{
    PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(
        fd >= 0, static_cast<int32_t>(PasteboardError::INVALID_PARAM_ERROR), PASTEBOARD_MODULE_SERVICE, "fd invalid");
    fdsan_exchange_owner_tag(fd, 0, PASTEBOARD_FD_TAG);
    MessageParcelWarp messageData;
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "fd=%{public}d, agedTime_ = %{public}d,"
        "rawDataSize=%{public}" PRId64, fd, agedTime_.load(), rawDataSize);
    SetCriticalTimer();
    if (rawDataSize <= 0 || rawDataSize > messageData.GetRawDataSize()) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "Invalid raw data size:%{public}" PRId64, rawDataSize);
        CloseSharedMemFd(fd);
        return static_cast<int32_t>(PasteboardError::INVALID_DATA_SIZE);
    }
    PasteData pasteData{};
    bool result = false;
    auto ret = WritePasteData(fd, rawDataSize, buffer, pasteData, result);
    PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(ret == static_cast<int32_t>(PasteboardError::E_OK),
        static_cast<int32_t>(PasteboardError::INVALID_DATA_ERROR), PASTEBOARD_MODULE_SERVICE,
        "Failed to write paste data");
    PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(result, static_cast<int32_t>(PasteboardError::NO_DATA_ERROR),
        PASTEBOARD_MODULE_SERVICE, "Failed to decode paste data in TLV");

    auto tokenId = GetDataTokenId(pasteData);
    pasteData.SetTokenId(tokenId);
    pasteData.SetRemote(false);
    for (auto &record : pasteData.AllRecords()) {
        record->SetGrantUriPermission(false);
    }

    AppInfo effectiveAppInfo = appInfo;
    if (static_cast<uint32_t>(tokenId) != appInfo.tokenId) {
        effectiveAppInfo = GetAppInfo(tokenId);
        effectiveAppInfo.userId = appInfo.userId;
    }
    PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(effectiveAppInfo.userId != ERROR_USERID,
        static_cast<int32_t>(PasteboardError::INVALID_USERID_ERROR), PASTEBOARD_MODULE_SERVICE,
        "data producer userId invalid.");

    UpdateShareOption(pasteData);
    if (DisposableManager::GetInstance().TryProcessDisposableData(pasteData, delayGetter, entryGetter)) {
        return ERR_OK;
    }
    ret = SaveData(effectiveAppInfo, pasteData, rawDataSize, delayGetter, entryGetter);
    if (entityObserverMap_.Size() != 0 && pasteData.HasMimeType(MIMETYPE_TEXT_PLAIN)) {
        RecognizePasteData(pasteData);
    }
    ReportUeCopyEvent(pasteData, rawDataSize, ret);
    HiViewAdapter::ReportUseBehaviour(pasteData, HiViewAdapter::COPY_STATE, ret);
    PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(ret == static_cast<int32_t>(PasteboardError::E_OK), ret,
        PASTEBOARD_MODULE_SERVICE, "Failed to save data, ret=%{public}d", ret);
    return ERR_OK;
}

int32_t PasteboardService::SetPasteDataOnlyInner(const AppInfo &appInfo, int fd, int64_t rawDataSize,
    const std::vector<uint8_t> &buffer)
{
    return SetPasteDataInner(appInfo, fd, rawDataSize, buffer, nullptr, nullptr);
}

int32_t PasteboardService::SetPasteDataDelayDataInner(const AppInfo &appInfo, int fd,
    int64_t rawDataSize, const std::vector<uint8_t> &buffer, const sptr<IPasteboardDelayGetter> &delayGetter)
{
    return SetPasteDataInner(appInfo, fd, rawDataSize, buffer, delayGetter, nullptr);
}

int32_t PasteboardService::SetPasteDataEntryDataInner(const AppInfo &appInfo, int fd,
    int64_t rawDataSize, const std::vector<uint8_t> &buffer, const sptr<IPasteboardEntryGetter> &entryGetter)
{
    return SetPasteDataInner(appInfo, fd, rawDataSize, buffer, nullptr, entryGetter);
}

int32_t PasteboardService::SetPasteData(int32_t userId, int fd, int64_t memSize,
    const std::vector<uint8_t> &buffer, const sptr<IPasteboardDelayGetter> &delayGetter,
    const sptr<IPasteboardEntryGetter> &entryGetter)
{
    if (IsValidUserId(userId)) {
        AppInfo appInfo;
        PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(GetAndCheckByUserAppInfo(appInfo, userId) == ERR_OK,
            static_cast<int32_t>(PasteboardError::INVALID_USERID_ERROR), PASTEBOARD_MODULE_SERVICE,
            "check failed, userId=%{public}d", userId);
        return SetPasteDataInner(appInfo, fd, memSize, buffer, delayGetter, entryGetter);
    }
    auto callerAppInfo = GetAppInfo(IPCSkeleton::GetCallingTokenID());
    return SetPasteDataInner(callerAppInfo, fd, memSize, buffer, delayGetter, entryGetter);
}

int32_t PasteboardService::SetPasteDataDelayData(int32_t userId, int fd, int64_t memSize,
    const std::vector<uint8_t> &buffer, const sptr<IPasteboardDelayGetter> &delayGetter)
{
    if (IsValidUserId(userId)) {
        AppInfo appInfo;
        PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(GetAndCheckByUserAppInfo(appInfo, userId) == ERR_OK,
            static_cast<int32_t>(PasteboardError::INVALID_USERID_ERROR), PASTEBOARD_MODULE_SERVICE,
            "check failed, userId=%{public}d", userId);
        return SetPasteDataDelayDataInner(appInfo, fd, memSize, buffer, delayGetter);
    }
    auto callerAppInfo = GetAppInfo(IPCSkeleton::GetCallingTokenID());
    return SetPasteDataDelayDataInner(callerAppInfo, fd, memSize, buffer, delayGetter);
}

int32_t PasteboardService::SetPasteDataEntryData(int32_t userId, int fd, int64_t memSize,
    const std::vector<uint8_t> &buffer, const sptr<IPasteboardEntryGetter> &entryGetter)
{
    if (IsValidUserId(userId)) {
        AppInfo appInfo;
        PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(GetAndCheckByUserAppInfo(appInfo, userId) == ERR_OK,
            static_cast<int32_t>(PasteboardError::INVALID_USERID_ERROR), PASTEBOARD_MODULE_SERVICE,
            "check failed, userId=%{public}d", userId);
        return SetPasteDataEntryDataInner(appInfo, fd, memSize, buffer, entryGetter);
    }
    auto callerAppInfo = GetAppInfo(IPCSkeleton::GetCallingTokenID());
    return SetPasteDataEntryDataInner(callerAppInfo, fd, memSize, buffer, entryGetter);
}

int32_t PasteboardService::SetPasteDataOnly(int32_t userId, int fd, int64_t memSize,
    const std::vector<uint8_t> &buffer)
{
    if (IsValidUserId(userId)) {
        AppInfo appInfo;
        PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(GetAndCheckByUserAppInfo(appInfo, userId) == ERR_OK,
            static_cast<int32_t>(PasteboardError::INVALID_USERID_ERROR), PASTEBOARD_MODULE_SERVICE,
            "check failed, userId=%{public}d", userId);
        return SetPasteDataOnlyInner(appInfo, fd, memSize, buffer);
    }
    auto callerAppInfo = GetAppInfo(IPCSkeleton::GetCallingTokenID());
    return SetPasteDataOnlyInner(callerAppInfo, fd, memSize, buffer);
}

void PasteboardService::RemovePasteData(int32_t userId)
{
    fuseGetters_.ComputeIfPresent(userId, [](auto, auto &value) {
        if (value.first != nullptr && value.second != nullptr) {
            value.first->AsObject()->RemoveDeathRecipient(value.second);
        }
        return true;
    });
    fuse_->OnRemoveData(userId);
    delayGetters_.ComputeIfPresent(userId, [](auto, auto &delayGetter) {
        RADAR_REPORT(DFX_SET_PASTEBOARD, DFX_CHECK_SET_DELAY_COPY, DFX_SUCCESS, COVER_DELAY_DATA, DFX_SUCCESS);
        if (delayGetter.first != nullptr && delayGetter.second != nullptr) {
            delayGetter.first->AsObject()->RemoveDeathRecipient(delayGetter.second);
        }
        return false;
    });
    entryGetters_.ComputeIfPresent(userId, [](auto, auto &entryGetter) {
        if (entryGetter.first != nullptr && entryGetter.second != nullptr) {
            entryGetter.first->AsObject()->RemoveDeathRecipient(entryGetter.second);
        }
        return false;
    });
}

int32_t PasteboardService::SetPasteDataVirtualFile(int32_t userId, int fd, int64_t memSize,
    const std::vector<uint8_t> &buffer, const sptr<IPasteboardFuseGetter> &fuseGetter)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SetPasteDataVirtualFile called");
    AppInfo appInfo;
    if (IsValidUserId(userId)) {
        PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(GetAndCheckByUserAppInfo(appInfo, userId) == ERR_OK,
            static_cast<int32_t>(PasteboardError::INVALID_USERID_ERROR), PASTEBOARD_MODULE_SERVICE,
            "check failed, userId=%{public}d", userId);
    } else {
        appInfo = GetAppInfo(IPCSkeleton::GetCallingTokenID());
    }
    int32_t result = SetPasteDataInner(appInfo, fd, memSize, buffer, nullptr, nullptr);
    if (result != ERR_OK) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "SetPasteData failed, result:%{public}d", result);
        return result;
    }
    auto clipData = clips_.Find(appInfo.userId);
    if (clipData.first && clipData.second != nullptr) {
        HandleVirtualFile(*clipData.second, fuseGetter, appInfo, IPCSkeleton::GetCallingPid());
    }
    return ERR_OK;
}

static bool HasPathSeparator(const std::string &s)
{
    return s.find('/') != std::string::npos || s.find('\\') != std::string::npos ||
           s.find('\0') != std::string::npos;
}

static bool ValidateVirtualFileEntry(const std::string &fileId, const std::string &fileName,
    size_t virtualFileCount, bool &limitReached)
{
    if (fileId.empty() && fileName.empty()) {
        return false;
    }
    if (virtualFileCount >= MAX_VIRTUAL_FILE_COUNT) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "virtual file count exceeds limit:%{public}zu",
            MAX_VIRTUAL_FILE_COUNT);
        limitReached = true;
        return false;
    }
    if (fileId.size() > MAX_VIRTUAL_FILE_ID_BYTES) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "virtual file skipped, fileId too long:%{public}zu",
            fileId.size());
        return false;
    }
    if (fileName.size() > MAX_VIRTUAL_FILE_NAME_BYTES) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "virtual file skipped, fileName too long:%{public}zu",
            fileName.size());
        return false;
    }
    if (HasPathSeparator(fileId) || HasPathSeparator(fileName)) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "virtual file skipped, path separator detected");
        return false;
    }
    return true;
}

bool PasteboardService::ProcessVirtualFileEntries(PasteDataRecord &record, uint32_t dataId,
    size_t &virtualFileCount, bool &limitReached)
{
    bool hasVirtualFile = false;
    auto entries = record.GetEntries();
    for (auto &entry : entries) {
        if (!entry) {
            continue;
        }
        auto value = entry->GetValue();
        if (!std::holds_alternative<std::shared_ptr<UDMF::Object>>(value)) {
            continue;
        }
        auto obj = std::get<std::shared_ptr<UDMF::Object>>(value);
        if (!obj) {
            continue;
        }
        std::string fileId;
        std::string fileName;
        int32_t fileType = 0;
        obj->GetValue("id", fileId);
        obj->GetValue("name", fileName);
        obj->GetValue("type", fileType);
        if (!ValidateVirtualFileEntry(fileId, fileName, virtualFileCount, limitReached)) {
            if (limitReached) {
                break;
            }
            continue;
        }
        auto uri = GenerateVirtualUri(dataId, record.GetRecordId(), fileName);
        record.SetUri(std::make_shared<Uri>(uri));
        hasVirtualFile = true;
        virtualFileCount++;
        PASTEBOARD_HILOGD(PASTEBOARD_MODULE_SERVICE, "generated virtual uri:%{public}s, recordId:%{public}u",
            uri.c_str(), record.GetRecordId());
    }
    return hasVirtualFile;
}

void PasteboardService::HandleVirtualFile(PasteData &pasteData,
    const sptr<IPasteboardFuseGetter> &fuseGetter, const AppInfo &appInfo, pid_t copierPid)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "HandleVirtualFile called, userId:%{public}d", appInfo.userId);
    bool hasVirtualFile = false;
    bool limitReached = false;
    size_t virtualFileCount = 0;
    uint32_t dataId = pasteData.GetDataId();
    for (auto &record : pasteData.AllRecords()) {
        if (limitReached) {
            break;
        }
        if (!record) {
            continue;
        }
        if (ProcessVirtualFileEntries(*record, dataId, virtualFileCount, limitReached)) {
            hasVirtualFile = true;
        }
    }
    if (hasVirtualFile && fuseGetter != nullptr) {
        auto rootNodes = CollectFuseNodeTrees(pasteData, fuseGetter, appInfo, dataId, virtualFileCount, copierPid);
        fuse_->SetProvider(appInfo.userId, fuseGetter, dataId, rootNodes, copierPid);
        fuseGetters_.ComputeIfPresent(appInfo.userId, [&fuseGetter](auto, auto &old) {
            if (old.first != nullptr && old.second != nullptr && old.first != fuseGetter) {
                old.first->AsObject()->RemoveDeathRecipient(old.second);
            }
            return false;
        });
        auto deathRecipient = sptr<FuseGetterDeathRecipient>::MakeSptr(appInfo.userId, *this);
        fuseGetter->AsObject()->AddDeathRecipient(deathRecipient);
        fuseGetters_.InsertOrAssign(appInfo.userId, std::make_pair(fuseGetter, deathRecipient));
        PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "virtual file provider registered, userId:%{public}d",
            appInfo.userId);
    }
}

std::vector<FuseNode> PasteboardService::CollectFuseNodeTrees(const PasteData &pasteData,
    const sptr<IPasteboardFuseGetter> &fuseGetter, const AppInfo &appInfo, uint32_t dataId,
    size_t virtualFileCount, pid_t copierPid)
{
    std::vector<FuseNode> rootNodes;
    size_t collectedCount = 0;
    for (auto &record : pasteData.AllRecords()) {
        if (collectedCount >= virtualFileCount) {
            break;
        }
        if (!record) {
            continue;
        }
        for (auto &entry : record->GetEntries()) {
            if (collectedCount >= virtualFileCount) {
                break;
            }
            auto node = BuildFuseNodeTree(entry, fuseGetter, appInfo, dataId, record->GetRecordId());
            if (node != nullptr) {
                rootNodes.push_back(*node);
                collectedCount++;
            }
        }
    }
    return rootNodes;
}

static std::shared_ptr<FuseNode> BuildFlatFallbackNode(const std::shared_ptr<UDMF::Object> &obj, uint32_t recordId)
{
    int32_t type = 0;
    obj->GetValue("type", type);
    std::string fileId;
    std::string fileName;
    obj->GetValue("id", fileId);
    obj->GetValue("name", fileName);
    if (fileId.empty() && fileName.empty()) {
        return nullptr;
    }
    if (HasPathSeparator(fileId) || HasPathSeparator(fileName)) {
        return nullptr;
    }
    if (fileId.size() > MAX_VIRTUAL_FILE_ID_BYTES || fileName.size() > MAX_VIRTUAL_FILE_NAME_BYTES) {
        return nullptr;
    }
    int64_t fileSize = 0;
    int64_t modifyTime = 0;
    obj->GetValue("size", fileSize);
    obj->GetValue("modifyTime", modifyTime);
    auto node = std::make_shared<FuseNode>();
    node->id = fileId;
    node->name = fileName;
    node->type = type;
    node->size = fileSize;
    node->modifyTime = modifyTime;
    node->recordId = recordId;
    return node;
}

std::shared_ptr<FuseNode> PasteboardService::BuildFuseNodeTree(const std::shared_ptr<PasteDataEntry> &entry,
    const sptr<IPasteboardFuseGetter> &fuseGetter, const AppInfo &appInfo,
    uint32_t dataId, uint32_t recordId)
{
    if (!entry) {
        return nullptr;
    }
    auto value = entry->GetValue();
    if (!std::holds_alternative<std::shared_ptr<UDMF::Object>>(value)) {
        return nullptr;
    }
    auto obj = std::get<std::shared_ptr<UDMF::Object>>(value);
    if (!obj) {
        return nullptr;
    }
    std::vector<uint8_t> treeBlob;
    if (obj->GetValue("treeBlob", treeBlob)) {
        auto node = DeserializeTree(treeBlob);
        if (node != nullptr) {
            node->recordId = recordId;
            return node;
        }
    }
    return BuildFlatFallbackNode(obj, recordId);
}

std::string PasteboardService::GenerateVirtualUri(uint32_t dataId, uint32_t recordId, const std::string &fileName)
{
    return std::string(FUSE_URI_SCHEME) + "://" + FUSE_URI_PATH + "/" +
        std::to_string(dataId) + "/" + std::to_string(recordId) + "/" + fileName;
}

bool PasteboardService::HasVirtualFileData()
{
    auto appInfo = GetAppInfo(IPCSkeleton::GetCallingTokenID());
    if (appInfo.userId == ERROR_USERID) {
        return false;
    }
    return fuse_->HasProvider(appInfo.userId);
}

PasteboardService::FuseGetterDeathRecipient::FuseGetterDeathRecipient(
    int32_t userId, PasteboardService &service) : userId_(userId), service_(service)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE,
        "Construct FuseGetterDeathRecipient, userId:%{public}d", userId);
}

void PasteboardService::FuseGetterDeathRecipient::OnRemoteDied(const wptr<IRemoteObject> &remote)
{
    auto dying = remote.promote();
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "virtual file provider died, userId:%{public}d", userId_);
    bool matches = false;
    service_.fuseGetters_.ComputeIfPresent(userId_, [&dying, &matches](auto, auto &value) {
        matches = (value.first != nullptr && value.first->AsObject() == dying);
        if (matches && value.second != nullptr) {
            value.first->AsObject()->RemoveDeathRecipient(value.second);
        }
        return false;
    });
    if (matches) {
        service_.fuse_->OnProviderDied(userId_);
    } else {
        PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE,
            "stale death recipient fired, ignoring userId:%{public}d", userId_);
    }
}

int32_t PasteboardService::GetCurrentAccountId() const
{
    if (userContextResolver_ == nullptr) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "resolver is null.");
        return ERROR_USERID;
    }
    auto context = userContextResolver_->ResolveCallingUser();
    int32_t userId = context.isValid ? context.userId : ERROR_USERID;
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "GetCurrentAccountId: return userId=%{public}d, isValid=%{public}d",
        userId, context.isValid);
    return userId;
}

UserContext PasteboardService::ResolveEventUser(const EventFwk::CommonEventData &data) const
{
    if (userContextResolver_ == nullptr) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "resolver is null.");
        return {};
    }
    return userContextResolver_->ResolveEventUser(data);
}

UserContext PasteboardService::ResolveUserIdFromWant(const AAFwk::Want &want) const
{
    if (userContextResolver_ == nullptr) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "resolver is null.");
        return {};
    }
    return userContextResolver_->ResolveUserIdFromWant(want);
}

std::vector<UserContext> PasteboardService::ResolveForegroundUsers() const
{
    if (userContextResolver_ == nullptr) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "resolver is null.");
        return {};
    }
    return userContextResolver_->ResolveForegroundUsers();
}

int32_t PasteboardService::ResolveMainDisplayUserId() const
{
    if (userContextResolver_ == nullptr) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "resolver is null.");
        return ERROR_USERID;
    }
    auto context = userContextResolver_->ResolveMainDisplayUser();
    int32_t userId = context.isValid ? context.userId : ERROR_USERID;
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE,
        "ResolveMainDisplayUserId: return userId=%{public}d, isValid=%{public}d", userId, context.isValid);
    return userId;
}

int32_t PasteboardService::ClearByEventUser(int32_t userId)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "enter, clips_.Size=%{public}zu, userId=%{public}d",
        clips_.Size(), userId);
    if (userId == ERROR_USERID) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "userId invalid.");
        return static_cast<int32_t>(PasteboardError::INVALID_USERID_ERROR);
    }
    AppInfo appInfo;
    appInfo.bundleName = PASTEBOARD_SERVICE_NAME;
    appInfo.tokenType = ATokenTypeEnum::TOKEN_NATIVE;
    appInfo.userId = userId;
    appInfo.tokenId = IPCSkeleton::GetSelfTokenID();
    return ClearInner(appInfo);
}

void PasteboardService::ClearByResolvedUser(int32_t userId)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "ClearByResolvedUser: userId=%{public}d", userId);
    if (userId == ERROR_USERID) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "clear resolved user failed, userId invalid");
        return;
    }
    AppInfo appInfo;
    appInfo.userId = userId;
    appInfo.bundleName = PASTEBOARD_SERVICE_NAME;
    appInfo.tokenType = ATokenTypeEnum::TOKEN_NATIVE;
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "ClearByResolvedUser: calling ClearInner for userId=%{public}d",
        userId);
    ClearInner(appInfo);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "ClearByResolvedUser completed: userId=%{public}d", userId);
}

ScreenEvent PasteboardService::GetScreenStatus(int32_t userId)
{
    auto [found, status] = screenStatusMap_.Find(userId);
    if (found) {
        return status;
    }
    PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "screen status not found for userId=%{public}d", userId);
    return ScreenEvent::Default;
}

bool PasteboardService::IsCopyable(uint32_t tokenId) const
{
#ifdef WITH_DLP
    bool copyable = false;
    auto ret = Security::DlpPermission::DlpPermissionKit::QueryDlpFileCopyableByTokenId(copyable, tokenId);
    if (ret != Security::DlpPermission::DLP_OK || !copyable) {
        PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "tokenId = 0x%{public}x ret = %{public}d, copyable = %{public}d.",
            tokenId, ret, copyable);
        return false;
    }
#endif
    return true;
}

void PasteboardService::SetInputMethodPid(int32_t userId, pid_t callPid)
{
    auto imc = InputMethodController::GetInstance();
    if (imc == nullptr) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "InputMethodController is nullptr!");
        return;
    }
    auto isImePid = imc->IsCurrentImeByPid(callPid, userId);
    if (isImePid) {
        imeMap_.InsertOrAssign(userId, callPid);
        PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "set inputMethod userId = %{public}d, pid = %{public}d",
            userId, callPid);
    }
}

void PasteboardService::ClearInputMethodPidByPid(int32_t userId, pid_t callPid)
{
    auto [hasPid, pid] = imeMap_.Find(userId);
    if (hasPid && callPid == pid) {
        imeMap_.Erase(userId);
        PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "clear inputMethod userId = %{public}d, pid = %{public}d",
            userId, callPid);
    }
}

int32_t PasteboardService::SubscribeObserver(PasteboardObserverType type,
    const sptr<IPasteboardChangedObserver> &observer)
{
    auto callPid = IPCSkeleton::GetCallingPid();
    auto appInfo = GetAppInfo(IPCSkeleton::GetCallingTokenID());
    bool isEventType = static_cast<uint32_t>(type) & static_cast<uint32_t>(PasteboardObserverType::OBSERVER_EVENT);
    int32_t userId = isEventType ? COMMON_USERID : appInfo.userId;
    SetInputMethodPid(userId, callPid);
    if (userId == ERROR_USERID) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "userId invalid.");
        return static_cast<int32_t>(PasteboardError::INVALID_USERID_ERROR);
    }
    bool addSucc = false;
    if (static_cast<uint32_t>(type) & static_cast<uint32_t>(PasteboardObserverType::OBSERVER_LOCAL)) {
        addSucc = AddObserver(userId, observer, observerLocalChangedMap_) || addSucc;
    }

    if (static_cast<uint32_t>(type) & static_cast<uint32_t>(PasteboardObserverType::OBSERVER_REMOTE)) {
        addSucc = AddObserver(userId, observer, observerRemoteChangedMap_) || addSucc;
    }

    if (isEventType && IsCallerUidValid()) {
        addSucc = AddObserver(userId, observer, observerEventMap_) || addSucc;
    }
    return addSucc ? ERR_OK : static_cast<int32_t>(PasteboardError::ADD_OBSERVER_FAILED);
}

int32_t PasteboardService::ResubscribeObserver(
    PasteboardObserverType type, const sptr<IPasteboardChangedObserver> &observer)
{
    auto appInfo = GetAppInfo(IPCSkeleton::GetCallingTokenID());
    if (appInfo.tokenType == ATokenTypeEnum::TOKEN_HAP) {
        return SubscribeObserver(type, observer);
    }
    return ERR_OK;
}

int32_t PasteboardService::UnsubscribeObserver(
    PasteboardObserverType type, const sptr<IPasteboardChangedObserver> &observer)
{
    auto callPid = IPCSkeleton::GetCallingPid();
    auto appInfo = GetAppInfo(IPCSkeleton::GetCallingTokenID());
    bool isEventType = static_cast<uint32_t>(type) & static_cast<uint32_t>(PasteboardObserverType::OBSERVER_EVENT);
    int32_t userId = isEventType ? COMMON_USERID : appInfo.userId;
    ClearInputMethodPidByPid(userId, callPid);
    if (userId == ERROR_USERID) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "userId invalid.");
        return static_cast<int32_t>(PasteboardError::INVALID_USERID_ERROR);
    }
    if (static_cast<uint32_t>(type) & static_cast<uint32_t>(PasteboardObserverType::OBSERVER_LOCAL)) {
        RemoveSingleObserver(userId, observer, observerLocalChangedMap_);
    }

    if (static_cast<uint32_t>(type) & static_cast<uint32_t>(PasteboardObserverType::OBSERVER_REMOTE)) {
        RemoveSingleObserver(userId, observer, observerRemoteChangedMap_);
    }

    if (isEventType && IsCallerUidValid()) {
        RemoveSingleObserver(userId, observer, observerEventMap_);
    }
    return ERR_OK;
}

int32_t PasteboardService::UnsubscribeAllObserver(PasteboardObserverType type)
{
    auto callPid = IPCSkeleton::GetCallingPid();
    bool isEventType = static_cast<uint32_t>(type) & static_cast<uint32_t>(PasteboardObserverType::OBSERVER_EVENT);
    int32_t userId = isEventType ? COMMON_USERID : GetAppInfo(IPCSkeleton::GetCallingTokenID()).userId;
    ClearInputMethodPidByPid(userId, callPid);
    if (userId == ERROR_USERID) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "userId invalid.");
        return static_cast<int32_t>(PasteboardError::INVALID_USERID_ERROR);
    }
    if (static_cast<uint32_t>(type) & static_cast<uint32_t>(PasteboardObserverType::OBSERVER_LOCAL)) {
        RemoveObserverByPid(userId, callPid, observerLocalChangedMap_);
    }

    if (static_cast<uint32_t>(type) & static_cast<uint32_t>(PasteboardObserverType::OBSERVER_REMOTE)) {
        RemoveObserverByPid(userId, callPid, observerRemoteChangedMap_);
    }

    if (isEventType && IsCallerUidValid()) {
        RemoveObserverByPid(userId, callPid, observerEventMap_);
    }
    return ERR_OK;
}

uint32_t PasteboardService::GetAllObserversSize(int32_t userId, pid_t pid)
{
    auto localObserverSize = GetObserversSize(userId, pid, observerLocalChangedMap_);
    auto remoteObserverSize = GetObserversSize(userId, pid, observerRemoteChangedMap_);
    auto eventObserverSize = GetObserversSize(COMMON_USERID, pid, observerEventMap_);
    return localObserverSize + remoteObserverSize + eventObserverSize;
}

uint32_t PasteboardService::GetObserversSize(int32_t userId, pid_t pid, ObserverMap &observerMap)
{
    auto countKey = std::make_pair(userId, pid);
    auto it = observerMap.find(countKey);
    if (it != observerMap.end()) {
        return it->second->size();
    }
    return 0;
}

bool PasteboardService::AddObserver(
    int32_t userId, const sptr<IPasteboardChangedObserver> &observer, ObserverMap &observerMap)
{
    if (observer == nullptr) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "observer null.");
        return false;
    }
    std::lock_guard<std::mutex> lock(observerMutex_);
    auto callPid = IPCSkeleton::GetCallingPid();
    auto callObserverKey = std::make_pair(userId, callPid);
    auto it = observerMap.find(callObserverKey);
    std::shared_ptr<std::set<sptr<IPasteboardChangedObserver>, classcomp>> observers;
    if (it != observerMap.end()) {
        observers = it->second;
    } else {
        observers = std::make_shared<std::set<sptr<IPasteboardChangedObserver>, classcomp>>();
        observerMap.insert(std::make_pair(callObserverKey, observers));
    }
    auto allObserverCount = GetAllObserversSize(userId, callPid);
    if (allObserverCount >= MAX_OBSERVER_COUNT) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "observer count over limit. callPid:%{public}d", callPid);
        return false;
    }
    observers->insert(observer);
    RADAR_REPORT(DFX_OBSERVER, DFX_ADD_OBSERVER, DFX_SUCCESS);
    PASTEBOARD_HILOGI(
        PASTEBOARD_MODULE_SERVICE, "observers->size = %{public}u.", static_cast<unsigned int>(observers->size()));
    return true;
}

void PasteboardService::RemoveSingleObserver(
    int32_t userId, const sptr<IPasteboardChangedObserver> &observer, ObserverMap &observerMap)
{
    if (observer == nullptr) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "observer null.");
        return;
    }
    std::lock_guard<std::mutex> lock(observerMutex_);
    auto callPid = IPCSkeleton::GetCallingPid();
    auto callObserverKey = std::make_pair(userId, callPid);
    auto it = observerMap.find(callObserverKey);
    if (it == observerMap.end()) {
        PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "user id not found userId is %{public}d", userId);
        return;
    }
    auto observers = it->second;
    PASTEBOARD_HILOGD(
        PASTEBOARD_MODULE_SERVICE, "observers size: %{public}u.", static_cast<unsigned int>(observers->size()));
    auto eraseNum = observers->erase(observer);
    RADAR_REPORT(DFX_OBSERVER, DFX_REMOVE_SINGLE_OBSERVER, DFX_SUCCESS);
    PASTEBOARD_HILOGD(PASTEBOARD_MODULE_SERVICE, "observers size = %{public}u, eraseNum = %{public}zu",
        static_cast<unsigned int>(observers->size()), eraseNum);
}

void PasteboardService::RemoveAllObserver(int32_t userId, ObserverMap &observerMap)
{
    std::lock_guard<std::mutex> lock(observerMutex_);
    for (auto it = observerMap.begin(); it != observerMap.end();) {
        if (it->first.first == userId) {
            it = observerMap.erase(it);
        } else {
            ++it;
        }
    }
    RADAR_REPORT(DFX_OBSERVER, DFX_REMOVE_ALL_OBSERVER, DFX_SUCCESS);
}

void PasteboardService::ThawInputMethod(pid_t imePid)
{
    auto type = ResourceSchedule::ResType::RES_TYPE_SA_CONTROL_APP_EVENT;
    auto statusStart = ResourceSchedule::ResType::SaControlAppStatus::SA_START_APP;
    auto statusStop = ResourceSchedule::ResType::SaControlAppStatus::SA_STOP_APP;

    std::unordered_map<std::string, std::string> payload = {
        { "saId", std::to_string(PASTEBOARD_SERVICE_ID) },
        { "saName", PASTEBOARD_SERVICE_SA_NAME },
        { "extensionType", std::to_string(static_cast<int32_t>(AppExecFwk::ExtensionAbilityType::INPUTMETHOD)) },
        { "pid", std::to_string(imePid) } };
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "report RSS need thaw:pid = %{public}d", imePid);
    ResourceSchedule::ResSchedClient::GetInstance().ReportData(type, statusStart, payload);
    ResourceSchedule::ResSchedClient::GetInstance().ReportData(type, statusStop, payload); // will stop after 6s
}

bool PasteboardService::IsNeedThaw(PasteboardEventStatus status)
{
    if (status == PasteboardEventStatus::PASTEBOARD_READ) {
        return false;
    }
    int32_t userId = GetAppInfo(IPCSkeleton::GetCallingTokenID()).userId;
    if (userId == ERROR_USERID) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "userId invalid.");
        return false;
    }
    auto imc = InputMethodController::GetInstance();
    if (imc == nullptr) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "InputMethodController is nullptr!");
        return false;
    }
    std::shared_ptr<Property> property;
    int32_t ret = imc->GetDefaultInputMethod(property, userId);
    if (ret != ErrorCode::NO_ERROR || property == nullptr) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "default input method is nullptr!");
        return false;
    }
    return true;
}

void PasteboardService::NotifyObservers(std::string bundleName, int32_t userId, PasteboardEventStatus status)
{
    auto [hasPid, pid] = imeMap_.Find(userId);
    if (hasPid && IsNeedThaw(status)) {
        ThawInputMethod(pid);
    }
    std::thread thread([this, bundleName, userId, status]() {
        std::lock_guard<std::mutex> lock(observerMutex_);
        for (auto &observers : observerLocalChangedMap_) {
            if (observers.second == nullptr) {
                PASTEBOARD_HILOGW(PASTEBOARD_MODULE_SERVICE, "observerLocalChangedMap_.second is nullptr");
                continue;
            }
            for (const auto &observer : *(observers.second)) {
                if (status != PasteboardEventStatus::PASTEBOARD_READ && userId == observers.first.first) {
                    observer->OnPasteboardChanged();
                }
            }
        }
        IPasteboardChangedObserver::PasteboardChangedEvent event;
        event.status = static_cast<int32_t>(status);
        event.userId = userId;
        event.bundleName = bundleName;
        for (auto &observers : observerEventMap_) {
            if (observers.second == nullptr) {
                PASTEBOARD_HILOGW(PASTEBOARD_MODULE_SERVICE, "observerEventMap_.second is nullptr");
                continue;
            }
            for (const auto &observer : *(observers.second)) {
                observer->OnPasteboardEvent(event);
            }
        }
    });
    PasteBoardCommonUtils::SetThreadTaskName(thread, "NotifyObservers");
    thread.detach();
}

bool PasteboardService::SetPasteboardHistory(HistoryInfo &info)
{
    PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(info.userId != ERROR_USERID, false,
        PASTEBOARD_MODULE_SERVICE, "invalid userId");
    std::string history = std::move(info.time) + " " + std::move(info.bundleName) + " " + std::move(info.state) + " " +
                          " " + std::move(info.remote) + " userId:" + std::to_string(info.userId);
    constexpr const size_t DATA_HISTORY_SIZE = 10;
    std::lock_guard<decltype(historyMutex_)> lg(historyMutex_);
    if (dataHistory_.size() == DATA_HISTORY_SIZE) {
        dataHistory_.erase(dataHistory_.begin());
    }
    dataHistory_.push_back(std::move(history));
    return true;
}

} // namespace MiscServices
} // namespace OHOS
