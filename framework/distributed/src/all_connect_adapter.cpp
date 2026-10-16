/*
 * Copyright (c) 2025 Huawei Device Co., Ltd.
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

#include "all_connect_adapter.h"

#include "pasteboard_error.h"
#include "pasteboard_hilog.h"
#include "eventcenter/pasteboard_event.h"
#include "eventcenter/event_center.h"
#include "system_ability_listener.h"

namespace OHOS {
namespace MiscServices {
using AllConnectManager = CollaborationFwk::AllConnectManager;
using CommunicationRequest = CollaborationFwk::CommunicationRequest;

constexpr const char *PASTEBOARD_SERVICE_NAME = "Pasteboard";
constexpr const char *DISCONNECT_EVENT_NAME = "lifecycle";
constexpr uint32_t BLOCK_INTERVAL_ALLCONNECT = 30 * 1000; // 30 seconds

// communication request params
constexpr int32_t MIN_BAND_WIDTH_DEFAULT = 90 * 1024 * 1024; // 90 MB
constexpr int32_t MAX_LATENCY = 10000;
constexpr int32_t MIN_LATENCY = 2000;
constexpr int32_t MAX_WAIT_TIME = 0;
constexpr int32_t MAX_BUFFER = 0;
constexpr const char *DATA_TYPE_BYTES = "DATA_TYPE_BYTES"; // data type

class AllConnectAdapter::ApplyCallback : public CollaborationFwk::CallbackSkeleton {
public:
    explicit ApplyCallback(AllConnectAdapter *allConnect) : allConnect_(allConnect)
    {
    }

    virtual ~ApplyCallback() = default;

    int32_t Stop(std::string peerNetworkId, std::string eventName, std::string serviceName, int pid) override
    {
        return allConnect_->Stop(peerNetworkId, eventName, serviceName, pid);
    }

    int32_t ApplyResult(std::string deviceId, std::string serviceName, std::string reason, int32_t errorCode,
        int32_t result) override
    {
        return allConnect_->ApplyResult(deviceId, serviceName, reason, errorCode, result);
    }

private:
    AllConnectAdapter *allConnect_ = nullptr;
};

AllConnectAdapter::AllConnectAdapter()
{
    static constexpr int32_t CFWK_SERVICE_ID = 70633;

    static SystemAbilityListener::StatusChangeObserver observer = {
        .systemAbilityId = CFWK_SERVICE_ID,
        .onStatusChanged = [this] (int32_t systemAbilityId, SystemAbilityListener::Status status) {
            PASTEBOARD_CHECK_AND_RETURN_LOGE(systemAbilityId == CFWK_SERVICE_ID, PASTEBOARD_MODULE_SERVICE,
                "OnStatusChanged, unexpect system ability, id=%{public}d", systemAbilityId);
            PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "OnStatusChanged, sa=%{public}d, status=%{public}d",
                systemAbilityId, status);

            switch (status) {
                case SystemAbilityListener::Status::ON_ADD:
                    RegisterLifecycleCallback();
                    break;
                case SystemAbilityListener::Status::ON_REMOVE:
                    UnRegisterLifeCycleCallback();
                    break;
                default:
                    break;
            }
        },
    };

    int32_t ret = SystemAbilityListener::GetInstance().AddObserver(observer, systemAbilityObserverId_);
    if (ret != static_cast<int32_t>(PasteboardError::E_OK)) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "add CFWK sa status observer failed");
    }

    RegisterLifecycleCallback();
}

AllConnectAdapter::~AllConnectAdapter()
{
    UnRegisterLifeCycleCallback();
    SystemAbilityListener::GetInstance().RemoveObserver(systemAbilityObserverId_);
    systemAbilityObserverId_ = 0;
}

int32_t AllConnectAdapter::RegisterLifecycleCallback()
{
    std::lock_guard lock(applyCallbackMutex_);
    applyCallback_ = new (std::nothrow) ApplyCallback(this);
    PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(applyCallback_ != nullptr,
        static_cast<int32_t>(PasteboardError::MALLOC_FAILED), PASTEBOARD_MODULE_SERVICE,
        "malloc all connect callback failed");

    int32_t ret = AllConnectManager::GetInstance().RegisterLifecycleCallback(PASTEBOARD_SERVICE_NAME,
        DISCONNECT_EVENT_NAME, applyCallback_);
    PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(ret == ErrorCode::SUCCESS, ret, PASTEBOARD_MODULE_SERVICE,
        "register lifecycle failed, ret=%{public}d", ret);
    return ret;
}

int32_t AllConnectAdapter::UnRegisterLifeCycleCallback()
{
    std::lock_guard lock(applyCallbackMutex_);
    applyCallback_ = nullptr;
    return AllConnectManager::GetInstance().UnRegisterLifeCycleCallback(PASTEBOARD_SERVICE_NAME);
}

sptr<CollaborationFwk::ResourceRequest> AllConnectAdapter::BuildResourceRequest()
{
    sptr<CommunicationRequest> communicationRequest = new (std::nothrow) CommunicationRequest(
        MIN_BAND_WIDTH_DEFAULT, MAX_LATENCY, MIN_LATENCY, MAX_WAIT_TIME, MAX_BUFFER);
    PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(communicationRequest != nullptr, nullptr, PASTEBOARD_MODULE_SERVICE,
        "malloc communication request failed");
    communicationRequest->SetDataType(DATA_TYPE_BYTES);

    bool canShare = true; // share DISPLAY
    sptr<CollaborationFwk::HardwareRequest> hardwareRequest = new (std::nothrow)
        CollaborationFwk::HardwareRequest(CollaborationFwk::HardwareType::DISPLAY, canShare);
    std::vector<sptr<CollaborationFwk::HardwareRequest>> remoteHardwareList = {hardwareRequest};
    std::vector<sptr<CollaborationFwk::HardwareRequest>> localHardwareList = {hardwareRequest};

    sptr<CollaborationFwk::ResourceRequest> resourceRequest = new (std::nothrow) CollaborationFwk::ResourceRequest();
    PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(resourceRequest != nullptr, nullptr, PASTEBOARD_MODULE_SERVICE,
        "malloc resource request failed");
    resourceRequest->SetRemoteHardwareList(remoteHardwareList);
    resourceRequest->SetLocalHardwareList(localHardwareList);
    resourceRequest->SetCommunicationRequest(communicationRequest);
    return resourceRequest;
}

int32_t AllConnectAdapter::ApplyAdvancedResource(const std::string &deviceId)
{
    PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(!deviceId.empty(),
        static_cast<int32_t>(PasteboardError::INVALID_PARAM_ERROR), PASTEBOARD_MODULE_SERVICE,
        "deviceId is empty");

    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "enter, deviceId:%{public}.5s", deviceId.c_str());
    auto noExist = applying_.ComputeIfAbsent(deviceId, [] (const std::string &key) {
        return true;
    });

    if (!noExist) {
        auto ret = taskMgr_.WaitApplyResult(deviceId);
        PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE,
            "reuse apply result, deviceId:%{public}.5s, ret=%{public}d", deviceId.c_str(), ret);
        return ret;
    }

    applyResultBlock_.ComputeIfAbsent(deviceId, [] (const std::string& key) {
        return std::make_shared<BlockObject<int32_t>>(BLOCK_INTERVAL_ALLCONNECT,
            static_cast<int32_t>(PasteboardError::RESOURCE_APPLY_TIMEOUT));
    });
    taskMgr_.AddApplyResultTask(deviceId);
    int32_t ret = ErrorCode::SUCCESS;
    {
        std::lock_guard lock(applyCallbackMutex_);
        if (applyCallback_ == nullptr) {
            applyCallback_ = new (std::nothrow) ApplyCallback(this);
            PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(applyCallback_ != nullptr,
                static_cast<int32_t>(PasteboardError::MALLOC_FAILED), PASTEBOARD_MODULE_SERVICE,
                "malloc all connect callback failed");
        }
        ret = AllConnectManager::GetInstance().ApplyAdvancedResource(deviceId, PASTEBOARD_SERVICE_NAME,
            BuildResourceRequest(), applyCallback_);
    }

    if (ret == ErrorCode::SUCCESS) {
        auto [exist, result] = applyResultBlock_.Find(deviceId);
        ret = exist ? result->GetValue() : static_cast<int32_t>(PasteboardError::RESOURCE_APPLY_NOT_FIND);
    }

    applying_.Erase(deviceId);
    applyResultBlock_.Erase(deviceId);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "exit, deviceId:%{public}.5s, ret=%{public}d", deviceId.c_str(), ret);
    return ret;
}

int32_t AllConnectAdapter::ApplyResult(std::string deviceId, std::string serviceName, std::string reason,
    int32_t errorCode, int32_t result)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE,
        "deviceId=%{public}.5s, result=%{public}d, error=%{public}d, reason=%{public}s",
        deviceId.c_str(), result, errorCode, reason.c_str());

    PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(serviceName == PASTEBOARD_SERVICE_NAME,
        static_cast<int32_t>(PasteboardError::INVALID_PARAM_ERROR), PASTEBOARD_MODULE_SERVICE,
        "invalid service, service=%{public}s", serviceName.c_str());

    int32_t ret = (result == ErrorCode::APPLY_RESOURCE_PASS) ? ErrorCode::SUCCESS : result;
    if (result != ErrorCode::APPLY_RESOURCE_PASS) {
        cJSON *json = cJSON_Parse(reason.c_str());
        cJSON *item = cJSON_GetObjectItemCaseSensitive(json, "subcode");
        if (item != nullptr && cJSON_IsNumber(item)) {
            ret = static_cast<int32_t>(item->valuedouble);
        }
        cJSON_Delete(json);
    }

    auto exist = applyResultBlock_.ComputeIfPresent(deviceId, [ret, this, deviceId] (const auto &key, auto &value) {
        PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(value != nullptr, false, PASTEBOARD_MODULE_SERVICE, "value is null");
        taskMgr_.Notify(deviceId, ret);
        value->SetValue(ret);
        return true;
    });
    taskMgr_.ClearApplyResultTask(deviceId);
    if (!exist) {
        ret = (ret == ErrorCode::SUCCESS) ? static_cast<int32_t>(PasteboardError::RESOURCE_APPLY_NOT_FIND) : ret;
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "device:%{public}.5s not applying", deviceId.c_str());
    }
    return ret;
}

int32_t AllConnectAdapter::Stop(std::string peerNetworkId, std::string eventName, std::string serviceName, int pid)
{
    PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(eventName == DISCONNECT_EVENT_NAME,
        static_cast<int32_t>(PasteboardError::INVALID_PARAM_ERROR), PASTEBOARD_MODULE_SERVICE,
        "invalid event, event=%{public}s, pid=%{public}d", eventName.c_str(), pid);
    PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(serviceName == PASTEBOARD_SERVICE_NAME,
        static_cast<int32_t>(PasteboardError::INVALID_PARAM_ERROR), PASTEBOARD_MODULE_SERVICE,
        "invalid service, service=%{public}s, pid=%{public}d", serviceName.c_str(), pid);

    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "networkId:%{public}.5s, pid:%{public}d", peerNetworkId.c_str(), pid);
    auto evt = std::make_unique<PasteboardEvent>(PasteboardEvent::DISCONNECT, peerNetworkId);
    EventCenter::GetInstance().PostEvent(std::move(evt));
    return ErrorCode::SUCCESS;
}

int32_t AllConnectAdapter::PublishServiceState(const std::string& networkId, ClipPlugin::ServiceStatus status)
{
    static const std::unordered_map<ClipPlugin::ServiceStatus, CollaborationFwk::BussinessStatus> TABLE = {
        {ClipPlugin::ServiceStatus::CONNECT_SUCC, CollaborationFwk::BussinessStatus::CONNECT_SUCC},
        {ClipPlugin::ServiceStatus::IDLE, CollaborationFwk::BussinessStatus::IDLE},
    };

    const auto it = TABLE.find(status);
    PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(it != TABLE.end(),
        static_cast<int32_t>(PasteboardError::INVALID_PARAM_ERROR),
        PASTEBOARD_MODULE_SERVICE, "status not find, status=%{public}d", status);
    PASTEBOARD_HILOGD(PASTEBOARD_MODULE_SERVICE, "networkId:%{public}.5s,status:%{public}d", networkId.c_str(), status);
    return AllConnectManager::GetInstance().PublishServiceState(networkId, PASTEBOARD_SERVICE_NAME, "", it->second);
}

void AllConnectAdapter::ApplyResultTaskManager::Notify(const std::string &deviceId, int32_t ret)
{
    auto key = deviceId;
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = dataTasks_.find(key);
    if (it == dataTasks_.end() || it->second == nullptr) {
        return;
    }
    auto task = it->second;
    task->ForEach([ret](const auto &key, auto value) -> bool {
        value->SetValue(ret);
        return false;
    });
}

int32_t AllConnectAdapter::ApplyResultTaskManager::WaitApplyResult(const std::string &deviceId)
{
    int32_t ret = static_cast<int32_t>(PasteboardError::RESOURCE_APPLY_NOT_FIND);
    std::shared_ptr<TasksMap> task;
    {
        auto key = deviceId;
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = dataTasks_.find(key);
        if (it == dataTasks_.end() || it->second == nullptr) {            
            return ret;
        }
        task = it->second;
    }

    auto key = ++mapKey_;
    auto block = std::make_shared<BlockObject<int32_t>>(BLOCK_INTERVAL_ALLCONNECT,
        static_cast<int32_t>(PasteboardError::RESOURCE_APPLY_TIMEOUT));
    task->InsertOrAssign(key, block);
    ret = block->GetValue();
    task->Erase(key);
    return ret;
}

void AllConnectAdapter::ApplyResultTaskManager::ClearApplyResultTask(const std::string &deviceId)
{
    std::lock_guard<std::mutex> lock(mutex_);
    dataTasks_.erase(deviceId);
}

void AllConnectAdapter::ApplyResultTaskManager::AddApplyResultTask(const std::string &deviceId)
{
    std::lock_guard<std::mutex> lock(mutex_);
    auto key = ++mapKey_;
    auto block = std::make_shared<BlockObject<int32_t>>(BLOCK_INTERVAL_ALLCONNECT,
        static_cast<int32_t>(PasteboardError::RESOURCE_APPLY_TIMEOUT));
    auto task = std::make_shared<TasksMap>();
    task->InsertOrAssign(key, block);
    dataTasks_.emplace(deviceId, task);
}
} // namespace MiscServices
} // namespace OHOS

