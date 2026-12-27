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

#include "pasteboard_distributed_manager.h"

#include "pasteboard_service.h"

#include <memory>
#include <mutex>
#include <shared_mutex>
#include <thread>

#include "account_manager.h"
#include "common/pasteboard_common_utils.h"
#include "ipc_skeleton.h"
#include "os_account_manager.h"
#include "pasteboard_common.h"
#include "pasteboard_error.h"
#include "pasteboard_event_dfx.h"
#include "pasteboard_hilog.h"
#include "pasteboard_time.h"
#include "pasteboard_web_controller.h"
#include "reporter.h"

namespace OHOS::MiscServices {
using namespace RadarReporter;
namespace {
constexpr int32_t DEVICE_COLLABORATION_UID = 5521;
constexpr uint16_t MAX_TRANSFER_SIZE = 1300;
const std::string CONSTRAINT = "constraint.distributed.transmission.outgoing";

static std::pair<std::shared_ptr<PasteData>, PasteDateResult> MakeRemoteTaskError()
{
    PasteDateResult result;
    result.syncTime = -1;
    result.errorCode = static_cast<int32_t>(PasteboardError::REMOTE_TASK_ERROR);
    return std::make_pair(nullptr, result);
}
} // namespace

PasteboardDistributedManager::PasteboardDistributedManager(PasteboardService &service) : service_(service) {}

void PasteboardDistributedManager::HandleWifiOffAndClearDistributedEvent(int32_t userId)
{
    bool isdeviceCollabSwitch = service_.switch_.GetDeviceCollabSwitch(userId);
    PASTEBOARD_CHECK_AND_RETURN_LOGD(!isdeviceCollabSwitch, PASTEBOARD_MODULE_SERVICE,
        "wifi off but DeviceCollabSwitch is on");
    PASTEBOARD_CHECK_AND_RETURN_LOGD(IsValidCurrentEvent(), PASTEBOARD_MODULE_SERVICE, "wifi off but no valid event");
    CleanDistributedData(userId);
}

std::pair<int32_t, ClipPlugin::GlobalEvent> PasteboardDistributedManager::GetValidDistributeEvent(int32_t user)
{
    ClipPlugin::GlobalEvent evt;
    std::shared_ptr<ClipPlugin> plugin = nullptr;
    {
        std::lock_guard<decltype(service_.mutex)> lockGuard(service_.mutex);
        plugin = service_.clipPlugin_;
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
    auto currentEvent = service_.GetCurrentEvent();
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
    PASTEBOARD_CHECK_AND_RETURN_RET_LOGE((curTime != 0 && evt.expiration != PasteboardService::EXPIRATION_INTERVAL),
        std::make_pair(static_cast<int32_t>(PasteboardError::GET_BOOTTIME_FAILED), evt),
        PASTEBOARD_MODULE_SERVICE, "Failed to get the time."
        "expiration = %{public}" PRIu64 ", curTime = %{public}" PRIu64, evt.expiration, curTime);
    ret = curTime < evt.expiration ? ret : static_cast<int32_t>(PasteboardError::DATA_EXPIRED_ERROR);
    return std::make_pair(ret, evt);
#else
    return std::make_pair(static_cast<int32_t>(PasteboardError::NOT_SUPPORT), evt);
#endif
}

int32_t PasteboardDistributedManager::GetRemoteMimeTypes(
    std::vector<std::string> &mimeTypes, const ClipPlugin::GlobalEvent &event)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "version=%{public}d, get remote mimeTypes", event.version);
    auto clipPlugin = GetClipPlugin();
    if (clipPlugin == nullptr) {
        return static_cast<int32_t>(PasteboardError::PLUGIN_IS_NULL);
    }
    std::vector<uint8_t> rawData;
    auto result = clipPlugin->GetMimeTypes(rawData, event);
    PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(result == static_cast<int32_t>(PasteboardError::E_OK),
        result, PASTEBOARD_MODULE_SERVICE, "get mimeTypes from plugin failed, result=%{public}d.", result);
    if (event.version == ClipPlugin::InfoType::MIMETYPE) {
        mimeTypes = DecodeMimeTypes(rawData);
    } else {
        PasteData pasteData;
        pasteData.Decode(rawData);
        mimeTypes = pasteData.GetMimeTypes();
    }
    return ERR_OK;
}

bool PasteboardDistributedManager::HasRemoteDataType(
    const std::string &mimeType, const ClipPlugin::GlobalEvent &event)
{
    std::vector<std::string> mimeTypes;
    if (GetRemoteMimeTypes(mimeTypes, event) != ERR_OK) {
        return false;
    }
    return std::find(mimeTypes.begin(), mimeTypes.end(), mimeType) != mimeTypes.end();
}

std::vector<std::string> PasteboardDistributedManager::GetLocalMimeTypes()
{
    auto userId = service_.GetAppInfo(IPCSkeleton::GetCallingTokenID()).userId;
    auto it = service_.clips_.Find(userId);
    if (!it.first) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "can not find data. userId: %{public}d", userId);
        return {};
    }
    if (it.second == nullptr) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "data is nullptr. userId: %{public}d", userId);
        return {};
    }
    auto tokenId = IPCSkeleton::GetCallingTokenID();
    std::shared_lock<std::shared_mutex> read(PasteboardService::pasteDataMutex_);
    auto ret = service_.IsDataValid(*(it.second), tokenId, userId);
    if (ret != static_cast<int32_t>(PasteboardError::E_OK)) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE,
            "pasteData is invalid, tokenId is %{public}d, userId: %{public}d, ret is %{public}d",
            tokenId, userId, ret);
        return {};
    }
    return it.second->GetMimeTypes();
}

bool PasteboardDistributedManager::HasLocalDataType(
    const std::string &mimeType, uint32_t tokenId, int32_t userId)
{
    auto it = service_.clips_.Find(userId);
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
    auto screenStatus = service_.GetScreenStatus(userId);
    std::shared_lock<std::shared_mutex> read(PasteboardService::pasteDataMutex_);
    auto ret = service_.IsDataValid(*(it.second), tokenId, userId);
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

std::pair<std::shared_ptr<PasteData>, PasteDateResult> PasteboardDistributedManager::GetDistributedData(
    const ClipPlugin::GlobalEvent &event, int32_t user)
{
    if (!service_.IsCallerOnMainDisplay(user)) {
        return MakeRemoteTaskError();
    }
    auto clipPlugin = GetClipPlugin();
    PasteDateResult pasteDateResult;
    if (clipPlugin == nullptr) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "clipPlugin null.");
        return MakeRemoteTaskError();
    }
    std::vector<uint8_t> rawData;
    auto result = clipPlugin->GetPasteData(event, rawData);
    if (result.first != 0) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "get data failed");
        Reporter::GetInstance().PasteboardFault().Report({ user, "GET_REMOTE_DATA_FAILED" });
        pasteDateResult.syncTime = -1;
        pasteDateResult.errorCode = result.first;
        return std::make_pair(nullptr, pasteDateResult);
    }
    if (static_cast<int64_t>(rawData.size()) > service_.maxLocalCapacity_.load()) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "remote dataSize exceeded, dataSize=%{public}zu", rawData.size());
        pasteDateResult.syncTime = 0;
        pasteDateResult.errorCode = static_cast<int32_t>(PasteboardError::REMOTE_DATA_SIZE_EXCEEDED);
        return std::make_pair(nullptr, pasteDateResult);
    }
    service_.SetCurrentEvent(std::move(event));
    std::shared_ptr<PasteData> pasteData = std::make_shared<PasteData>();
    pasteData->Decode(rawData);
    pasteData->SetOriginAuthority(std::make_pair(pasteData->GetBundleName(), pasteData->GetAppIndex()));
    pasteData->rawDataSize_ = static_cast<int64_t>(rawData.size());
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "set remote data, dataSize=%{public}" PRId64, pasteData->rawDataSize_);
    for (size_t i = 0; i < pasteData->GetRecordCount(); i++) {
        auto item = pasteData->GetRecordAt(i);
        if (item == nullptr || item->GetConvertUri().empty()) {
            continue;
        }
        if (item->GetOriginUri() == nullptr) {
            item->SetConvertUri("");
            continue;
        }
        item->isConvertUriFromRemote = true;
    }
    pasteDateResult.syncTime = result.second;
    pasteDateResult.errorCode = static_cast<int32_t>(PasteboardError::E_OK);
    return std::make_pair(pasteData, pasteDateResult);
}

bool PasteboardDistributedManager::IsConstraintEnabled(int32_t user)
{
    bool isConstraintEnabled = false;
    ErrCode err = AccountSA::OsAccountManager::CheckOsAccountConstraintEnabled(user, CONSTRAINT, isConstraintEnabled);
    PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(
        err == ERR_OK, false, PASTEBOARD_MODULE_SERVICE, "CheckOsAccountConstraintEnabled failed, %{public}d", err);
    return isConstraintEnabled;
}

bool PasteboardDistributedManager::IsDisallowDistributed()
{
    pid_t uid = IPCSkeleton::GetCallingUid();
    if (uid == DEVICE_COLLABORATION_UID) {
        PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "uid from device collaboration");
        return true;
    }
    return false;
}

bool PasteboardDistributedManager::IsNeedLink(PasteData &data)
{
    for (const auto &record : data.AllRecords()) {
        if (record == nullptr) {
            continue;
        }
        auto uri = record->GetConvertUri();
        if (uri.empty()) {
            continue;
        }
        if (uri.find("networkid=") != std::string::npos) {
            return true;
        }
    }
    return false;
}

bool PasteboardDistributedManager::SetDistributedData(int32_t user, PasteData &data)
{
    if (SecurityGuardAdapter::GetInstance().ShouldRestrictDistributedData()) {
        PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "authClientInfo present, data stays on device.");
        return false;
    }
    auto networkId = DMAdapter::GetInstance().GetLocalNetworkId();
    PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(!networkId.empty(), false, PASTEBOARD_MODULE_SERVICE, "networkId is empty.");
    ClipPlugin::GlobalEvent event;
    event.user = user;
    event.seqId = ++service_.sequenceId_;
    auto expiration = PasteBoardTime::GetBootTimeMs() + PasteboardService::EXPIRATION_INTERVAL;
    event.expiration = static_cast<uint64_t>(expiration);
    event.deviceId = networkId;
    event.account = AccountManager::GetInstance().GetCurrentAccount();
    event.status = ClipPlugin::EVT_NORMAL;
    event.dataType = data.GetMimeTypes();
    event.isDelay = data.IsDelayRecord();
    event.dataId = data.GetDataId();
    service_.SetCurrentEvent(event);

    if (IsConstraintEnabled(user) || IsDisallowDistributed()) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "not allowed to send, user:%{public}d", user);
        return false;
    }
    if (!service_.IsCallerOnMainDisplay(user)) {
        return false;
    }
    auto clipPlugin = GetClipPlugin();
    if (clipPlugin == nullptr) {
        RADAR_REPORT(DFX_SET_PASTEBOARD, DFX_CHECK_ONLINE_DEVICE, DFX_SUCCESS);
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "clip plugin is null, dataId:%{public}u", data.GetDataId());
        return false;
    }
    ShareOption shareOpt = data.GetShareOption();
    PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(shareOpt != ShareOption::InApp, false, PASTEBOARD_MODULE_SERVICE,
        "data share option is in app, dataId:%{public}u", data.GetDataId());
    if (service_.CheckMdmShareOption(data)) {
        PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(shareOpt != ShareOption::LocalDevice, false, PASTEBOARD_MODULE_SERVICE,
            "data share option is local device, dataId:%{public}u", data.GetDataId());
    }
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "dataId:%{public}u, seqId:%{public}hu, isDelay:%{public}d,"
        "expiration:%{public}" PRIu64, event.dataId, event.seqId, event.isDelay, event.expiration);
    return SetCurrentDistributedData(data, event);
}

bool PasteboardDistributedManager::SetCurrentDistributedData(PasteData &data, ClipPlugin::GlobalEvent event)
{
    std::thread thread([this, data, event]() mutable {
        {
            std::lock_guard<std::mutex> lock(service_.setDistributedMemory_.mutex);
            service_.setDistributedMemory_.latestEvent = event;
            service_.setDistributedMemory_.latestData = std::make_shared<PasteData>(data);
            PASTEBOARD_CHECK_AND_RETURN_LOGD(!service_.setDistributedMemory_.isRunning, PASTEBOARD_MODULE_SERVICE,
                "running");
            service_.setDistributedMemory_.isRunning = true;
        }
        bool isNeedCheck = false;
        while (true) {
            auto block = std::make_shared<BlockObject<bool>>(PasteboardService::SET_DISTRIBUTED_DATA_INTERVAL, false);
            {
                std::lock_guard<std::mutex> lock(service_.setDistributedMemory_.mutex);
                if ((service_.setDistributedMemory_.currentEvent.seqId
                        == service_.setDistributedMemory_.latestEvent.seqId
                        && isNeedCheck) || service_.setDistributedMemory_.latestData == nullptr) {
                    service_.setDistributedMemory_.latestData = nullptr;
                    service_.setDistributedMemory_.isRunning = false;
                    break;
                }
            }
            if (!isNeedCheck) {
                isNeedCheck = true;
            }
            std::thread innerThread([this, block]() mutable {
                auto result = SetCurrentData();
                block->SetValue(true);
            });
            PasteBoardCommonUtils::SetThreadTaskName(innerThread, "SetCurrentData");
            innerThread.detach();
            bool ret = block->GetValue();
            if (!ret) {
                PASTEBOARD_HILOGE(
                    PASTEBOARD_MODULE_SERVICE, "SetCurrentData timeout,seqId:%{public}hu", event.seqId);
            }
        }
    });
    PasteBoardCommonUtils::SetThreadTaskName(thread, "SetDistributeDa");
    thread.detach();
    return true;
}

bool PasteboardDistributedManager::SetCurrentData()
{
    PasteData currentData;
    ClipPlugin::GlobalEvent currentEvent;
    {
        std::lock_guard<std::mutex> lock(service_.setDistributedMemory_.mutex);
        if (service_.setDistributedMemory_.latestData == nullptr) {
            return false;
        }
        service_.setDistributedMemory_.currentEvent = service_.setDistributedMemory_.latestEvent;
        currentEvent = service_.setDistributedMemory_.currentEvent;
        currentData = *service_.setDistributedMemory_.latestData;
    }
    auto clipPlugin = GetClipPlugin();
    if (clipPlugin == nullptr) {
        RADAR_REPORT(DFX_SET_PASTEBOARD, DFX_CHECK_ONLINE_DEVICE, DFX_SUCCESS);
        PASTEBOARD_HILOGE(
            PASTEBOARD_MODULE_SERVICE, "clip plugin is null, dataId:%{public}u", currentData.GetDataId());
        return false;
    }
    RADAR_REPORT(DFX_SET_PASTEBOARD, DFX_LOAD_DISTRIBUTED_PLUGIN, DFX_SUCCESS);
    bool needFull = currentData.IsDelayRecord() &&
        service_.moduleConfig_.GetRemoteDeviceMinVersion() == DistributedModuleConfig::Version::VERSION_FOUR;
    if (needFull) {
        service_.GetFullDelayPasteData(currentEvent.user, currentData);
        currentEvent.isDelay = false;
        {
            std::unique_lock<std::shared_mutex> write(PasteboardService::pasteDataMutex_);
            std::string bundleIndex = PasteBoardCommon::GetDirByAuthority(currentData.GetOriginAuthority());
            PasteboardWebController::GetInstance().SplitWebviewPasteData(
                currentData, bundleIndex, currentData.userId_);
            PasteboardWebController::GetInstance().SetWebviewPasteData(currentData, bundleIndex);
            PasteboardWebController::GetInstance().CheckAppUriPermission(currentData);
        }
    }
    service_.GenerateDistributedUri(currentData);
    currentEvent.notNeedLink = !IsNeedLink(currentData);
    std::vector<uint8_t> rawData;
    auto remoteVersionMin = service_.moduleConfig_.GetRemoteDeviceMinVersion();
    {
        std::shared_lock<std::shared_mutex> read(PasteboardService::pasteDataMutex_);
        if (!currentData.Encode(rawData, remoteVersionMin <= DistributedModuleConfig::Version::VERSION_FIVE)) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE,
                "distributed data encode failed, dataId:%{public}u, seqId:%{public}hu",
                currentEvent.dataId, currentEvent.seqId);
            return false;
        }
    }
    if (currentData.IsDelayRecord() && !needFull) {
        clipPlugin->RegisterDelayCallback(
            std::bind(&PasteboardService::GetDistributedDelayData, &service_, std::placeholders::_1,
                std::placeholders::_2, std::placeholders::_3),
            std::bind(&PasteboardService::GetDistributedDelayEntry, &service_, std::placeholders::_1,
                std::placeholders::_2, std::placeholders::_3, std::placeholders::_4));
    }
    std::vector<uint8_t> rawMimeTypes;
    if (rawData.size() > MAX_TRANSFER_SIZE) {
        auto mimeTypes = currentData.GetMimeTypes();
        rawMimeTypes = EncodeMimeTypes(mimeTypes);
    }
    clipPlugin->SetPasteData(currentEvent, rawData, remoteVersionMin, rawMimeTypes);
    return true;
}

std::shared_ptr<ClipPlugin> PasteboardDistributedManager::GetClipPlugin()
{
    auto isOn = service_.moduleConfig_.IsOn();
    if (isOn) {
        auto isSupported = service_.securityLevel_.IsSupportedDistributed(false);
        if (!isSupported) {
            return nullptr;
        }
    }
    std::lock_guard<decltype(service_.mutex)> lockGuard(service_.mutex);
    if (!isOn || service_.clipPlugin_ != nullptr) {
        return service_.clipPlugin_;
    }
    Loader loader;
    loader.LoadComponents();
    auto release = [this](ClipPlugin *plugin) {
        ClipPlugin::DestroyPlugin(PasteboardService::PLUGIN_NAME, plugin);
    };

    service_.clipPlugin_ = std::shared_ptr<ClipPlugin>(ClipPlugin::CreatePlugin(PasteboardService::PLUGIN_NAME), release);
    service_.InitPlugin(service_.clipPlugin_);
    return service_.clipPlugin_;
}

void PasteboardDistributedManager::CleanDistributedData(int32_t user)
{
    if (!service_.IsCallerOnMainDisplay(user)) {
        return;
    }
    auto clipPlugin = GetClipPlugin();
    if (clipPlugin == nullptr) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "clipPlugin null.");
        return;
    }
    clipPlugin->Clear(user);
}

bool PasteboardDistributedManager::IsValidCurrentEvent()
{
    auto expiration = PasteBoardTime::GetBootTimeMs();
    auto currentEvent = service_.GetCurrentEvent();
    PASTEBOARD_CHECK_AND_RETURN_RET_LOGD(static_cast<uint64_t>(expiration) < currentEvent.expiration,
        false, PASTEBOARD_MODULE_SERVICE, "event is invalid");
    return true;
}

void PasteboardDistributedManager::CloseDistributedStore(int32_t user, bool isNeedClear)
{
    if (!service_.IsCallerOnMainDisplay(user)) {
        return;
    }
    std::lock_guard<decltype(service_.mutex)> lockGuard(service_.mutex);
    PASTEBOARD_CHECK_AND_RETURN_LOGE(service_.clipPlugin_ != nullptr, PASTEBOARD_MODULE_SERVICE, "clipPlugin is null");
    if (isNeedClear) {
        service_.clipPlugin_->Clear(user);
    }
    service_.clipPlugin_->Close(user);
}

void PasteboardDistributedManager::OnConfigChange(bool isOn)
{
    std::thread thread([=]() {
        OnConfigChangeInner(isOn);
    });
    PasteBoardCommonUtils::SetThreadTaskName(thread, "OnConfigChange");
    thread.detach();
}

void PasteboardDistributedManager::OnConfigChangeInner(bool isOn)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "ConfigChange isOn: %{public}d.", isOn);
    if (!isOn) {
        service_.p2pLinkManager_.CloseAll();
        {
            std::lock_guard<std::mutex> tmpMutex(service_.pasteSessionsMutex_);
            service_.pasteSessions_.Clear();
        }
    }
    std::lock_guard<decltype(service_.mutex)> lockGuard(service_.mutex);
    if (!isOn) {
        PASTEBOARD_CHECK_AND_RETURN_LOGE(
            service_.clipPlugin_ != nullptr, PASTEBOARD_MODULE_SERVICE, "clipPlugin is null");
        int32_t userId = service_.ResolveMainDisplayUserId();
        PASTEBOARD_CHECK_AND_RETURN_LOGE(userId != ERROR_USERID, PASTEBOARD_MODULE_SERVICE,
            "main display user invalid");
        service_.clipPlugin_->Close(userId);
        service_.clipPlugin_ = nullptr;
        return;
    }
    service_.SetCriticalTimer();
    auto isSupported = service_.securityLevel_.IsSupportedDistributed(true);
    if (!isSupported) {
        return;
    }
    if (service_.clipPlugin_ != nullptr) {
        return;
    }
    service_.SubscribeKeyboardEvent();
    Loader loader;
    loader.LoadComponents();
    auto release = [this](ClipPlugin *plugin) {
        ClipPlugin::DestroyPlugin(PasteboardService::PLUGIN_NAME, plugin);
    };

    service_.clipPlugin_ = std::shared_ptr<ClipPlugin>(ClipPlugin::CreatePlugin(PasteboardService::PLUGIN_NAME), release);
    service_.InitPlugin(service_.clipPlugin_);
}

void PasteboardDistributedManager::ChangeStoreStatus(int32_t userId)
{
    PasteboardService::currentUserId_.store(userId);
    if (!service_.IsCallerOnMainDisplay(userId)) {
        return;
    }
    auto clipPlugin = GetClipPlugin();
    if (clipPlugin == nullptr) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "clipPlugin null.");
        return;
    }
    clipPlugin->ChangeStoreStatus(userId);
}

std::function<void(const Event &)> PasteboardDistributedManager::RemotePasteboardChange()
{
    return [this](const Event &event) {
        (void)event;
        std::lock_guard<std::mutex> lock(service_.observerMutex_);
        for (auto &observers : service_.observerRemoteChangedMap_) {
            for (const auto &observer : *(observers.second)) {
                observer->OnPasteboardChanged();
            }
        }
    };
}

std::vector<uint8_t> PasteboardDistributedManager::EncodeMimeTypes(const std::vector<std::string> &mimeTypes)
{
    std::vector<uint8_t> result;
    result.reserve(MAX_TRANSFER_SIZE);
    for (const auto &mimeType : mimeTypes) {
        auto len = mimeType.size();
        if (len > UINT16_MAX) {
            continue;
        }
        uint16_t strLen = static_cast<uint16_t>(len);
        if (result.size() + strLen + 2 > MAX_TRANSFER_SIZE) {
            break;
        }
        result.emplace_back(static_cast<uint8_t>(len & 0xFF));
        result.emplace_back(static_cast<uint8_t>((len >> 8) & 0xFF));
        const uint8_t *data = reinterpret_cast<const uint8_t *>(mimeType.data());
        result.insert(result.end(), data, data + strLen);
    }
    result.shrink_to_fit();
    return result;
}

std::vector<std::string> PasteboardDistributedManager::DecodeMimeTypes(const std::vector<uint8_t> &rawData)
{
    std::vector<std::string> mimeTypes;
    const uint8_t *data = rawData.data();
    size_t size = rawData.size();
    size_t index = 0;
    while (index + 2 <= size) {
        uint16_t len = static_cast<uint16_t>(data[index]) | (static_cast<uint16_t>(data[index + 1]) << 8);
        index += 2;
        if (index + len > size) {
            break;
        }
        mimeTypes.emplace_back(reinterpret_cast<const char *>(data + index), len);
        index += len;
    }
    return mimeTypes;
}
} // namespace OHOS::MiscServices
