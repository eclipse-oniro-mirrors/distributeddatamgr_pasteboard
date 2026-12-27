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

#include "pasteboard_remote_data_manager.h"

#include "pasteboard_service.h"

#include <memory>
#include <mutex>
#include <shared_mutex>
#include <thread>

#include "calculate_time_consuming.h"
#include "common/pasteboard_common_utils.h"
#include "device/dm_adapter.h"
#include "ffrt/ffrt_utils.h"
#include "input_event_callback.h"
#include "input_manager.h"
#include "ipc_skeleton.h"
#include "pasteboard_common.h"
#include "pasteboard_error.h"
#include "pasteboard_event_dfx.h"
#include "pasteboard_hilog.h"
#include "pasteboard_img_extractor.h"
#include "pasteboard_time.h"
#include "reporter.h"

namespace OHOS::MiscServices {
using namespace RadarReporter;

PasteboardRemoteDataManager::PasteboardRemoteDataManager(PasteboardService &service) : service_(service) {}

bool PasteboardRemoteDataManager::RemoteDataTaskManager::IsRemoteDataPasting(const Event &event)
{
    auto key = event.deviceId + std::to_string(event.seqId);
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = dataTasks_.find(key);
    if (it == dataTasks_.end() || it->second == nullptr) {
        return false;
    }
    return it->second->pasting_;
}

bool PasteboardRemoteDataManager::RemoteDataTaskManager::HasRunningTask()
{
    std::lock_guard<std::mutex> lock(mutex_);
    for (const auto &[key, task] : dataTasks_) {
        if (task != nullptr && task->pasting_) {
            return true;
        }
    }
    return false;
}

int32_t PasteboardRemoteDataManager::GetData(const AppInfo &appInfo, PasteData &data, int32_t &syncTime,
    bool &isPeerOnline, std::string &peerNetId, std::string &peerUdid)
{
    CalculateTimeConsuming::SetBeginTime();
    int32_t userId = appInfo.userId;
    int32_t result = static_cast<int32_t>(PasteboardError::E_OK);
    std::string pasteId = data.GetPasteId();
    std::shared_ptr<BlockObject<int32_t>> pasteBlock = nullptr;
    auto [distRet, distEvt] = service_.GetValidDistributeEvent(userId);
    if (distRet == static_cast<int32_t>(PasteboardError::GET_SAME_REMOTE_DATA)) {
        auto isPasting = taskMgr_.IsRemoteDataPasting(distEvt);
        if (isPasting) {
            PASTEBOARD_HILOGW(PASTEBOARD_MODULE_SERVICE, "wait remote data, seqId=%{public}u", distEvt.seqId);
            taskMgr_.WaitRemoteData(distEvt);
        }
    }
    if (distRet != static_cast<int32_t>(PasteboardError::E_OK) ||
        service_.GetScreenStatus(userId) != ScreenEvent::ScreenUnlocked) {
        auto currentEvent = service_.GetCurrentEvent();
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
    return service_.CheckAndGrantRemoteUri(data, appInfo, pasteId, pasteBlock);
}

void PasteboardRemoteDataManager::HandleNotificationsAndStatusChecks(const AppInfo &appInfo,
    const PasteData &data, const std::string &peerNetId, bool &isPeerOnline)
{
    uint32_t observerMapSize = 0;
    {
        std::lock_guard<std::mutex> lock(service_.observerMutex_);
        observerMapSize = service_.observerEventMap_.size();
    }
    if (observerMapSize != 0) {
        std::string targetBundleName = PasteboardService::GetAppBundleName(appInfo);
        service_.NotifyObservers(targetBundleName, appInfo.userId, PasteboardEventStatus::PASTEBOARD_READ);
    }
    if (!peerNetId.empty()) {
        isPeerOnline = DMAdapter::GetInstance().IsDeviceOnline(peerNetId);
    }
}

void PasteboardRemoteDataManager::PublishServiceState(const PasteData &data, int32_t syncTime,
    const std::string &peerNetId, std::shared_ptr<BlockObject<int32_t>> pasteBlock)
{
    auto plugin = service_.GetClipPlugin();
    bool isNeedPublishState = data.IsRemote() && syncTime != 0 && pasteBlock == nullptr && plugin != nullptr;
    if (isNeedPublishState) {
        auto status = plugin->PublishServiceState(peerNetId, ClipPlugin::ServiceStatus::IDLE);
        if (status != RESULT_OK) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "Publish state idle error, status:%{public}d", status);
        }
    }
}

void PasteboardRemoteDataManager::HandleGetDataError(int32_t result,
    std::shared_ptr<BlockObject<int32_t>> pasteBlock, const std::string &deviceId, const std::string &pasteId)
{
    PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "get local or remote data err:%{public}d", result);
    if (pasteBlock) {
        PasteComplete(deviceId, pasteId);
    }
}

PasteboardRemoteDataManager::RemoteDataTaskManager::DataTask
PasteboardRemoteDataManager::RemoteDataTaskManager::GetRemoteDataTask(const Event &event)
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

void PasteboardRemoteDataManager::RemoteDataTaskManager::Notify(
    const Event &event, std::shared_ptr<PasteDateTime> data)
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

std::shared_ptr<PasteDateTime> PasteboardRemoteDataManager::RemoteDataTaskManager::WaitRemoteData(
    const Event &event)
{
    std::shared_ptr<PasteboardRemoteDataManager::RemoteDataTaskManager::TaskContext> task;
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
    auto block = std::make_shared<BlockObject<bool>>(PasteboardService::GET_REMOTE_DATA_WAIT_TIME);
    task->getDataBlocks_.InsertOrAssign(key, block);
    block->GetValue();

    task->getDataBlocks_.Erase(key);
    return task->data_;
}

void PasteboardRemoteDataManager::RemoteDataTaskManager::ClearRemoteDataTask(const Event &event)
{
    auto key = event.deviceId + std::to_string(event.seqId);
    std::lock_guard<std::mutex> lock(mutex_);
    dataTasks_.erase(key);
}

int32_t PasteboardRemoteDataManager::GetRemoteData(
    int32_t userId, const Event &event, PasteData &data, int32_t &syncTime)
{
    syncTime = -1;
    auto [task, isPasting] = taskMgr_.GetRemoteDataTask(event);
    if (task == nullptr) {
        return static_cast<int32_t>(PasteboardError::REMOTE_TASK_ERROR);
    }

    if (isPasting) {
        auto value = taskMgr_.WaitRemoteData(event);
        if (value != nullptr && value->data != nullptr) {
            syncTime = value->syncTime;
            data = *(value->data);
            return static_cast<int32_t>(PasteboardError::E_OK);
        }
        return static_cast<int32_t>(PasteboardError::TASK_PROCESSING);
    }

    auto [distRet, distEvt] = service_.GetValidDistributeEvent(userId);
    if (distRet != static_cast<int32_t>(PasteboardError::E_OK) || !(distEvt == event)) {
        int32_t ret = distRet == static_cast<int32_t>(PasteboardError::E_OK) ?
            static_cast<int32_t>(PasteboardError::INVALID_EVENT_ERROR) : distRet;
        auto it = service_.clips_.Find(userId);
        if (it.first) {
            {
                std::shared_lock<std::shared_mutex> read(PasteboardService::pasteDataMutex_);
                data = *it.second;
            }
            ret = static_cast<int32_t>(PasteboardError::E_OK);
        }
        taskMgr_.ClearRemoteDataTask(event);
        return ret;
    }

    return GetRemotePasteData(userId, event, data, syncTime);
}

int32_t PasteboardRemoteDataManager::GetRemotePasteData(
    int32_t userId, const Event &event, PasteData &data, int32_t &syncTime)
{
    auto block = std::make_shared<BlockObject<std::shared_ptr<PasteDateTime>>>(
        PasteboardService::GET_REMOTE_DATA_WAIT_TIME);
    std::thread thread([this, event, block, userId]() mutable {
        auto result = service_.GetDistributedData(event, userId);
        auto [distRet, distEvt] = service_.GetValidDistributeEvent(userId);
        std::shared_ptr<PasteDateTime> pasteDataTime = std::make_shared<PasteDateTime>();
        if (result.first != nullptr) {
            result.first->SetRemote(true);
            if (distEvt == event) {
                service_.clips_.InsertOrAssign(userId, result.first);
                service_.IncreaseChangeCount(userId);
                auto curTime =
                    static_cast<uint64_t>(PasteBoardTime::GetBootTimeMs());
                service_.copyTime_.InsertOrAssign(userId, curTime);
                service_.SetDataExpirationTimer(userId);
            }
            pasteDataTime->syncTime = result.second.syncTime;
            pasteDataTime->data = result.first;
            pasteDataTime->errorCode = result.second.errorCode;
            taskMgr_.Notify(event, pasteDataTime);
        } else {
            pasteDataTime->data = nullptr;
            pasteDataTime->errorCode = result.second.errorCode;
            taskMgr_.Notify(event, pasteDataTime);
        }
        block->SetValue(pasteDataTime);
        taskMgr_.ClearRemoteDataTask(event);
    });
    PasteBoardCommonUtils::SetThreadTaskName(thread, "GetRemotePaste");
    thread.detach();
    auto value = block->GetValue();
    if (value != nullptr && value->data != nullptr) {
        syncTime = value->syncTime;
        data = std::move(*(value->data));
        return value->errorCode;
    } else if (value != nullptr && value->data == nullptr) {
        return value->errorCode;
    }
    return static_cast<int32_t>(PasteboardError::TIMEOUT_ERROR);
}

int32_t PasteboardRemoteDataManager::GetLocalData(const AppInfo &appInfo, PasteData &data)
{
    int32_t userId = appInfo.userId;
    std::string pasteId = data.GetPasteId();
    auto it = service_.clips_.Find(userId);
    auto tempTime = service_.copyTime_.Find(userId);
    if (!it.first || !tempTime.first) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "no data userId is %{public}d.", userId);
        return static_cast<int32_t>(PasteboardError::NO_DATA_ERROR);
    }
    bool isDelayData = false;
    bool isDelayRecord = false;
    std::string originBundleName;
    {
        std::shared_lock<std::shared_mutex> read(PasteboardService::pasteDataMutex_);
        auto ret = service_.IsDataValid(*(it.second), appInfo.tokenId, userId);
        if (ret != static_cast<int32_t>(PasteboardError::E_OK)) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "paste data is invalid. ret = %{public}d "
                "userId = %{public}d", ret, userId);
            return ret;
        }
        data = *(it.second);
        originBundleName = it.second->GetBundleName();
        isDelayData = it.second->IsDelayData();
        isDelayRecord = it.second->IsDelayRecord();
    }
    if (isDelayData) {
        service_.GetDelayPasteData(userId, data);
        RADAR_REPORT(DFX_GET_PASTEBOARD, DFX_CHECK_GET_DELAY_PASTE, DFX_SUCCESS, CONCURRENT_ID, pasteId);
    }
    if (isDelayRecord) {
        service_.GetDelayPasteRecord(userId, data);
    }
    data.SetBundleInfo(appInfo.bundleName, appInfo.appIndex);
    auto result = service_.copyTime_.Find(userId);
    if (!result.first) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "userId not found userId is %{public}d", userId);
        return static_cast<int32_t>(PasteboardError::INVALID_USERID_ERROR);
    }
    auto curTime = result.second;
    UpdateClipOnRead(userId, data, originBundleName, tempTime.second, curTime);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "GetPasteData success. userId = %{public}d", userId);
    PasteboardService::SetLocalPasteFlag(data.IsRemote(), appInfo.tokenId, data);
    return static_cast<int32_t>(PasteboardError::E_OK);
}

void PasteboardRemoteDataManager::UpdateClipOnRead(int32_t userId, const PasteData &data,
    const std::string &originBundleName, uint64_t startTime, uint64_t curTime)
{
    if (startTime != curTime) {
        return;
    }
    bool isNotify = false;
    {
        std::unique_lock<std::shared_mutex> write(PasteboardService::pasteDataMutex_);
        service_.clips_.ComputeIfPresent(userId, [&data, &isNotify](auto &key, auto &value) {
            if (value->IsDelayData()) {
                value = std::make_shared<PasteData>(data);
                isNotify = true;
            }
            if (value->IsDelayRecord()) {
                value = std::make_shared<PasteData>(data);
            }
            return true;
        });
    }
    if (isNotify) {
        service_.NotifyObservers(originBundleName, userId, PasteboardEventStatus::PASTEBOARD_WRITE);
    }
}

void PasteboardRemoteDataManager::EstablishP2PLink(const std::string &networkId, const std::string &pasteId)
{
#ifdef PB_DEVICE_MANAGER_ENABLE
    auto callPid = IPCSkeleton::GetCallingPid();
    {
        std::lock_guard<std::mutex> tmpMutex(service_.pasteSessionsMutex_);
        service_.pasteSessions_.Compute(networkId, [pasteId, callPid](const auto &key, auto &value) {
            value.Compute(pasteId, [callPid](const auto &key, auto &value) {
                value.callPid = callPid;
                return true;
            });
            return true;
        });
    }
    if (service_.ffrtTimer_) {
        FFRTTask task = [this, networkId, pasteId] {
            std::thread thread([=]() {
                PasteComplete(networkId, pasteId);
            });
            PasteBoardCommonUtils::SetThreadTaskName(thread, "PasteComplete01");
            thread.detach();
        };
        service_.ffrtTimer_->SetTimer(pasteId, task, PasteboardService::MIN_TRANMISSION_TIME);
    }
    service_.p2pLinkManager_.EnsureLink(networkId);
#endif
}

bool PasteboardRemoteDataManager::IsContainUri(const Event &evt)
{
    if (evt.notNeedLink && !evt.isDelay) {
        return false;
    }
    std::vector<std::string> keyVecs;
    keyVecs.push_back(MIMETYPE_TEXT_URI);
    keyVecs.push_back(MIMETYPE_TEXT_HTML);
    bool result = std::any_of(keyVecs.begin(), keyVecs.end(), [dataType = evt.dataType](const std::string &key) {
        return std::find(dataType.begin(), dataType.end(), key) != dataType.end();
    });
    return result;
}

std::shared_ptr<BlockObject<int32_t>> PasteboardRemoteDataManager::EstablishP2PLinkTask(
    const std::string &pasteId, const ClipPlugin::GlobalEvent &event)
{
#ifdef PB_DEVICE_MANAGER_ENABLE
    const std::string &networkId = event.deviceId;
    if (networkId.empty() || networkId == DMAdapter::GetInstance().GetLocalNetworkId()) {
        PASTEBOARD_HILOGD(PASTEBOARD_MODULE_SERVICE, "local device");
        return nullptr;
    }
    if (!IsContainUri(event)) {
        PASTEBOARD_HILOGD(PASTEBOARD_MODULE_SERVICE, "no MIMETYPE_TEXT_URI and no MIMETYPE_TEXT_HTML");
        return nullptr;
    }
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "EstablishP2PLinkTask enter");
    auto callPid = IPCSkeleton::GetCallingPid();
    {
        std::lock_guard<std::mutex> tmpMutex(service_.pasteSessionsMutex_);
        service_.pasteSessions_.Compute(networkId, [pasteId, callPid](const auto &key, auto &value) {
            value.Compute(pasteId, [callPid](const auto &key, auto &value) {
                value.callPid = callPid;
                return true;
            });
            return true;
        });
    }
    if (service_.ffrtTimer_) {
        FFRTTask task = [this, networkId, pasteId] {
            std::thread thread([=]() {
                PasteComplete(networkId, pasteId);
            });
            PasteBoardCommonUtils::SetThreadTaskName(thread, "PasteComplete02");
            thread.detach();
        };
        service_.ffrtTimer_->SetTimer(pasteId, task, PasteboardService::MIN_TRANMISSION_TIME);
    }
    return service_.p2pLinkManager_.EnsureLink(networkId, false);
#else
    return nullptr;
#endif
}

void PasteboardRemoteDataManager::CloseP2PLink(const std::string &networkId)
{
#ifdef PB_DEVICE_MANAGER_ENABLE
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "CloseP2PLink enter");
    service_.p2pLinkManager_.ForceClose(networkId);
#endif
}

int32_t PasteboardRemoteDataManager::PasteStart(const std::string &pasteId)
{
    if (service_.ffrtTimer_) {
        service_.ffrtTimer_->CancelTimer(pasteId);
    }
    return ERR_OK;
}

int32_t PasteboardRemoteDataManager::PasteComplete(const std::string &deviceId, const std::string &pasteId)
{
    if (deviceId.empty()) {
        PASTEBOARD_HILOGW(PASTEBOARD_MODULE_SERVICE, "deviceId is empty");
        return static_cast<int32_t>(PasteboardError::NO_DATA_ERROR);
    }
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "deviceId is %{public}.6s, taskId is %{public}s", deviceId.c_str(),
        pasteId.c_str());
    RADAR_REPORT(RadarReporter::DFX_GET_PASTEBOARD, RadarReporter::DFX_DISTRIBUTED_FILE_END, RadarReporter::DFX_SUCCESS,
        RadarReporter::BIZ_STATE, RadarReporter::DFX_END, RadarReporter::CONCURRENT_ID, pasteId);
    if (service_.ffrtTimer_) {
        service_.ffrtTimer_->CancelTimer(pasteId);
    }
    {
        std::lock_guard<std::mutex> tmpMutex(service_.pasteSessionsMutex_);
        service_.pasteSessions_.ComputeIfPresent(deviceId, [pasteId](const auto &key, auto &value) {
            value.ComputeIfPresent(pasteId, [](const auto &key, auto &value) {
                return false;
            });
            if (value.Empty()) {
                return false;
            }
            return true;
        });
    }
    service_.p2pLinkManager_.Release(deviceId);
    return ERR_OK;
}

int32_t PasteboardRemoteDataManager::GetRemoteDeviceName(std::string &deviceName, bool &isRemote)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "enter");
    auto tokenId = IPCSkeleton::GetCallingTokenID();
    auto appInfo = service_.GetAppInfo(tokenId);
    auto event = service_.GetValidDistributeEvent(appInfo.userId);
#ifdef PB_DEVICE_MANAGER_ENABLE
    DmDeviceInfo remoteDevice;
    if (!event.second.deviceId.empty()) {
        auto ret = DMAdapter::GetInstance().GetRemoteDeviceInfo(event.second.deviceId, remoteDevice);
        if (ret != static_cast<int32_t>(PasteboardError::E_OK)) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "remote device is not exist");
            return static_cast<int32_t>(PasteboardError::INVALID_PARAM_ERROR);
        }
        deviceName = remoteDevice.deviceName;
        isRemote = true;
    } else {
        deviceName = "local";
        isRemote = false;
    }
#endif
    if (deviceName.empty()) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "Failed to get remote device name");
        return static_cast<int32_t>(PasteboardError::INVALID_PARAM_ERROR);
    }
    return ERR_OK;
}

int32_t PasteboardRemoteDataManager::HasPasteData(bool &funcResult)
{
    funcResult = HasPasteData();
    return ERR_OK;
}

bool PasteboardRemoteDataManager::HasPasteData()
{
    auto userId = service_.GetAppInfo(IPCSkeleton::GetCallingTokenID()).userId;
    if (userId == ERROR_USERID) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "userId invalid.");
        return false;
    }

    if (service_.GetScreenStatus(userId) == ScreenEvent::ScreenUnlocked) {
        auto [distRet, distEvt] = service_.GetValidDistributeEvent(userId);
        if (distRet == static_cast<int32_t>(PasteboardError::E_OK)) {
            return true;
        }
    }

    auto it = service_.clips_.Find(userId);
    if (it.first && (it.second != nullptr)) {
        auto tokenId = IPCSkeleton::GetCallingTokenID();
        auto ret = service_.IsDataValid(*(it.second), tokenId, userId);
        if (ret != static_cast<int32_t>(PasteboardError::E_OK)) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE,
                "pasteData is invalid, tokenId: %{public}d, userId: %{public}d,"
                "ret is %{public}d", tokenId, userId, ret);
            return false;
        }
        return true;
    }
    return false;
}

bool PasteboardRemoteDataManager::HasRemoteUri(std::shared_ptr<PasteData> data)
{
    std::shared_lock<std::shared_mutex> read(PasteboardService::pasteDataMutex_);
    for (const auto &record : data->AllRecords()) {
        if (record == nullptr) {
            continue;
        }
        auto recordTypes = record->GetMimeTypes();
        if (recordTypes.find(MIMETYPE_TEXT_URI) == recordTypes.end()) {
            continue;
        }
        auto convertUri = record->GetConvertUri();
        if (!convertUri.empty() && convertUri.find(PasteboardImgExtractor::FILE_SCHEME_PREFIX) == 0 &&
            convertUri.find("networkid=") != std::string::npos) {
            PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "record has convert uri");
            return true;
        }
        auto entry = record->GetEntryByMimeType(MIMETYPE_TEXT_URI);
        if (entry == nullptr) {
            continue;
        }
        if (!entry->HasContentByMimeType(MIMETYPE_TEXT_URI)) {
            PASTEBOARD_HILOGD(PASTEBOARD_MODULE_SERVICE, "uri is delay, has no content");
            return true;
        }
        auto uri = entry->ConvertToUri();
        if (uri == nullptr) {
            continue;
        }
        auto uriStr = uri->ToString();
        if (!uriStr.empty() && uriStr.find(PasteboardImgExtractor::FILE_SCHEME_PREFIX) == 0 &&
            uriStr.find("networkid=") != std::string::npos) {
            PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "has remote uri");
            return true;
        }
    }
    return false;
}

int32_t PasteboardRemoteDataManager::HasRemoteData(bool &funcResult)
{
    funcResult = HasRemoteData();
    return ERR_OK;
}

bool PasteboardRemoteDataManager::HasRemoteData()
{
    auto tokenId = IPCSkeleton::GetCallingTokenID();
    auto appInfo = service_.GetAppInfo(tokenId);
    PASTEBOARD_CHECK_AND_RETURN_RET_LOGI(service_.GetScreenStatus(appInfo.userId) == ScreenEvent::ScreenUnlocked,
        false, PASTEBOARD_MODULE_SERVICE, "screen is locked.");
    auto [distRet, distEvt] = service_.GetValidDistributeEvent(appInfo.userId);
    if (distRet == static_cast<int32_t>(PasteboardError::E_OK)) {
        return true;
    }
    if (distRet == static_cast<int32_t>(PasteboardError::GET_SAME_REMOTE_DATA)) {
        auto isPasting = taskMgr_.IsRemoteDataPasting(distEvt);
        PASTEBOARD_CHECK_AND_RETURN_RET_LOGI(!isPasting, true, PASTEBOARD_MODULE_SERVICE, "remote data is pasting.");
    }
    auto [hasData, data] = service_.clips_.Find(appInfo.userId);
    if (!hasData || data == nullptr) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "local data is null");
        return false;
    }
    PASTEBOARD_CHECK_AND_RETURN_RET_LOGI(data->IsRemote(), false,
        PASTEBOARD_MODULE_SERVICE, "not contains remote data.");
    bool hasRemoteUri = HasRemoteUri(data);
    return hasRemoteUri;
}

int32_t PasteboardRemoteDataManager::IsRemoteData(bool &funcResult)
{
    funcResult = IsRemoteData();
    return ERR_OK;
}

bool PasteboardRemoteDataManager::IsRemoteData()
{
    auto userId = service_.GetAppInfo(IPCSkeleton::GetCallingTokenID()).userId;
    if (userId == ERROR_USERID) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "userId is error");
        return false;
    }
    auto it = service_.clips_.Find(userId);
    if (!it.first) {
        auto [distRet, distEvt] = service_.GetValidDistributeEvent(userId);
        return distRet == static_cast<int32_t>(PasteboardError::E_OK);
    }
    return it.second->IsRemote();
}

void PasteboardRemoteDataManager::PreEstablishP2PLinkCallback(const std::string &networkId, ClipPlugin *clipPlugin)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "PreEstablishP2PLinkCallback enter");
    if (networkId.empty()) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "PreEstablishP2PLinkCallback failed, networkId is null");
        return;
    }
    if (!clipPlugin) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "clipPlugin is null");
        return;
    }
    if (!service_.ffrtTimer_) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "ffrtTimer_ is null");
        return;
    }
#ifdef PB_DEVICE_MANAGER_ENABLE
    FFRTTask p2pTask = [this, networkId] {
        std::thread thread([=]() {
            service_.p2pLinkManager_.PreEstablish(networkId);
        });
        PasteBoardCommonUtils::SetThreadTaskName(thread, "PreEstablishP2P");
        thread.detach();
    };
    std::string taskName = "PreEstablishP2PLink_";
    taskName += networkId;
    service_.ffrtTimer_->SetTimer(taskName, p2pTask);
#endif
}

void PasteboardRemoteDataManager::PreSyncRemotePasteboardData()
{
    auto clipPlugin = service_.GetClipPlugin();
    if (!clipPlugin) {
        return;
    }
    if (!clipPlugin->NeedSyncTopEvent()) {
        return;
    }
    const int32_t DEFAULT_USER_ID = 0;
    clipPlugin->SendPreSyncEvent(DEFAULT_USER_ID);
}

void PasteboardRemoteDataManager::PreSyncSwitchMonitorCallback()
{
    if (!service_.ffrtTimer_) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "ffrtTimer_ is null");
        return;
    }
    FFRTTask monitorTask = [this] {
        std::thread thread([=]() {
            RegisterPreSyncMonitor();
        });
        PasteBoardCommonUtils::SetThreadTaskName(thread, "PreSyncSwitchMo");
        thread.detach();
    };
    service_.ffrtTimer_->SetTimer(PasteboardService::REGISTER_PRESYNC_MONITOR, monitorTask);
}

void PasteboardRemoteDataManager::RegisterPreSyncMonitor()
{
    if (!service_.ffrtTimer_) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "ffrtTimer_ is null");
        return;
    }
    if (!MMI::InputManager::GetInstance()) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "MMI::InputManager is null");
        return;
    }
    FFRTTask monitorTask = [this] {
        std::thread thread([=]() {
            UnRegisterPreSyncMonitor();
        });
        PasteBoardCommonUtils::SetThreadTaskName(thread, "RegisterPreSync");
        thread.detach();
    };
    if (service_.subscribeActiveId_ != PasteboardService::INVALID_SUBSCRIBE_ID) {
        service_.ffrtTimer_->SetTimer(
            PasteboardService::UNREGISTER_PRESYNC_MONITOR, monitorTask, PasteboardService::PRESYNC_MONITOR_TIME);
        return;
    }
    std::shared_ptr<InputEventCallback> preSyncMonitor =
        std::make_shared<InputEventCallback>(InputEventCallback::INPUTTYPE_PRESYNC, &service_);
    if (!preSyncMonitor) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "failed to alloc InputEventCallback");
        return;
    }
    service_.subscribeActiveId_ = MMI::InputManager::GetInstance()->SubscribeInputActive(
        std::static_pointer_cast<MMI::IInputEventConsumer>(preSyncMonitor),
        PasteboardService::PRESYNC_MONITOR_INTERVAL_MILLISECONDS);
    if (service_.subscribeActiveId_ < 0) {
        service_.subscribeActiveId_ = PasteboardService::INVALID_SUBSCRIBE_ID;
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "SubscribeInputActive failed");
        return;
    }
    service_.ffrtTimer_->SetTimer(
        PasteboardService::UNREGISTER_PRESYNC_MONITOR, monitorTask, PasteboardService::PRESYNC_MONITOR_TIME);
}

void PasteboardRemoteDataManager::UnRegisterPreSyncMonitor()
{
    if (!MMI::InputManager::GetInstance()) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "MMI::InputManager is null");
        return;
    }
    if (service_.subscribeActiveId_ != PasteboardService::INVALID_SUBSCRIBE_ID) {
        MMI::InputManager::GetInstance()->UnsubscribeInputActive(service_.subscribeActiveId_);
        service_.subscribeActiveId_ = PasteboardService::INVALID_SUBSCRIBE_ID;
    }
}
} // namespace OHOS::MiscServices
