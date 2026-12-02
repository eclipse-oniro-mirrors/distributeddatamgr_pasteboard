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

#include "system_ability_listener.h"

#include "iservice_registry.h"
#include "pasteboard_error.h"
#include "pasteboard_hilog.h"

namespace OHOS {
namespace MiscServices {

class SystemAbilityListener::StatusChangeCallback : public OHOS::SystemAbilityStatusChangeStub {
public:
    StatusChangeCallback() = default;

    virtual ~StatusChangeCallback() = default;

    void OnAddSystemAbility(int32_t systemAbilityId, const std::string &deviceId) override
    {
        (void)deviceId;
        SystemAbilityListener::GetInstance().OnStatusChanged(systemAbilityId, Status::ON_ADD);
    }

    void OnRemoveSystemAbility(int32_t systemAbilityId, const std::string &deviceId) override
    {
        (void)deviceId;
        SystemAbilityListener::GetInstance().OnStatusChanged(systemAbilityId, Status::ON_REMOVE);
    }
};

SystemAbilityListener::SystemAbilityListener()
{
}

SystemAbilityListener::~SystemAbilityListener()
{
    std::lock_guard lock(mutex_);
    if (statusChangeCallback_ == nullptr) {
        return;
    }

    auto systemAbilityManager = SystemAbilityManagerClient::GetInstance().GetSystemAbilityManager();
    if (systemAbilityManager != nullptr) {
        for (auto &[systemAbilityId, _] : refCount_) {
            systemAbilityManager->UnSubscribeSystemAbility(systemAbilityId, statusChangeCallback_);
        }
    }

    statusChangeCallback_ = nullptr;
    observerMap_.clear();
    refCount_.clear();
}

int32_t SystemAbilityListener::AddObserver(StatusChangeObserver &observer, int32_t &observerId)
{
    observerId = 0;
    int32_t systemAbilityId = observer.systemAbilityId;
    std::lock_guard lock(mutex_);

    auto iter = refCount_.find(systemAbilityId);
    if (iter == refCount_.end()) {
        auto saMgr = SystemAbilityManagerClient::GetInstance().GetSystemAbilityManager();
        PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(saMgr != nullptr,
            static_cast<int32_t>(PasteboardError::GET_SAMGR_FAILED), PASTEBOARD_MODULE_SERVICE, "get samgr failed");

        if (statusChangeCallback_ == nullptr) {
            statusChangeCallback_ = new (std::nothrow) StatusChangeCallback();
        }
        PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(statusChangeCallback_ != nullptr,
            static_cast<int32_t>(PasteboardError::MALLOC_FAILED), PASTEBOARD_MODULE_SERVICE, "malloc listener failed");

        int32_t ret = saMgr->SubscribeSystemAbility(systemAbilityId, statusChangeCallback_);
        PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(ret == ERR_OK, ret, PASTEBOARD_MODULE_SERVICE,
            "subscribe failed, sa=%{public}d, ret=%{public}d", systemAbilityId, ret);

        PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "subscribe success, sa=%{public}d", systemAbilityId);
        refCount_.emplace(systemAbilityId, 1);
    } else {
        iter->second += 1;
    }

    observerId = ++observerId_;
    observerMap_.emplace(observerId, observer);
    return static_cast<int32_t>(PasteboardError::E_OK);
}

int32_t SystemAbilityListener::RemoveObserver(int32_t observerId)
{
    std::lock_guard lock(mutex_);
    auto it = observerMap_.find(observerId);
    PASTEBOARD_CHECK_AND_RETURN_RET_LOGI(it != observerMap_.end(), static_cast<int32_t>(PasteboardError::E_OK),
        PASTEBOARD_MODULE_SERVICE, "observerId=%{public}d already removed", observerId);

    int32_t systemAbilityId = it->second.systemAbilityId;
    observerMap_.erase(it);
    auto iter = refCount_.find(systemAbilityId);
    PASTEBOARD_CHECK_AND_RETURN_RET_LOGI(iter != refCount_.end(), static_cast<int32_t>(PasteboardError::E_OK),
        PASTEBOARD_MODULE_SERVICE, "systemAbilityId=%{public}d already removed", systemAbilityId);

    if (iter->second > 1) {
        iter->second -= 1;
        return static_cast<int32_t>(PasteboardError::E_OK);
    }

    auto saMgr = SystemAbilityManagerClient::GetInstance().GetSystemAbilityManager();
    PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(saMgr != nullptr,
        static_cast<int32_t>(PasteboardError::GET_SAMGR_FAILED), PASTEBOARD_MODULE_SERVICE, "get samgr failed");

    int32_t ret = saMgr->UnSubscribeSystemAbility(systemAbilityId, statusChangeCallback_);
    PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(ret == ERR_OK, ret, PASTEBOARD_MODULE_SERVICE,
        "unsubscribe failed, sa=%{public}d, ret=%{public}d", systemAbilityId, ret);

    refCount_.erase(iter);
    return static_cast<int32_t>(PasteboardError::E_OK);
}

void SystemAbilityListener::OnStatusChanged(int32_t systemAbilityId, Status status)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "sa=%{public}d, status=%{public}d", systemAbilityId, status);
    std::lock_guard lock(mutex_);
    for (auto &[observerId, observer] : observerMap_) {
        if (observer.systemAbilityId == systemAbilityId) {
            observer.onStatusChanged(systemAbilityId, status);
        }
    }
}
} // namespace MiscServices
} // namespace OHOS

