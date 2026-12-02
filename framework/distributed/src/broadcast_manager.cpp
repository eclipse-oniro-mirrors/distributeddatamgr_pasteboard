/*
 * Copyright (c) 2023 Huawei Device Co., Ltd.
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
#include "broadcast_manager.h"

#include "broadcast.h"
#include "errors.h"
#include "pasteboard_event_dfx.h"
#include "pasteboard_hilog.h"
#include "utils.h"

namespace OHOS {
namespace MiscServices {
BroadcastManager::BroadcastManager()
{
}

BroadcastManager &BroadcastManager::GetInstance()
{
    static BroadcastManager instance;
    return instance;
}

int32_t BroadcastManager::SendPasteboardEvent(uint8_t* sendData, uint32_t dataLen,
    uint8_t* exData, uint32_t exDataLen, uint16_t accountHash)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "start send event, data len: %{public}u,"
        " ex data len: %{public}u, accountHash: %{private}u", dataLen, exDataLen, accountHash);

    EventData eventData = {
        .event = CLIP_BROAD_COPIED,
        .freq = EVENT_HIGH_FREQ,
        .data = sendData,
        .dataLen = dataLen,
        .screenOff = false,
        .extData = exData,
        .extDataLen = exDataLen,
        .uidHash = {0},
    };
    Utils::FillUidHash(eventData.uidHash, accountHash);
    int32_t ret = SendEvent(pkgName_.c_str(), BROADCAST_TARGET_AREA, &eventData);
    if (ret != BROADCAST_OK) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "SendEvent failed, ret:%{public}d.", ret);
    }
    return ret;
}

int32_t BroadcastManager::StopPasteboardEvent()
{
    int32_t ret = StopEvent(pkgName_.c_str(), BROADCAST_TARGET_AREA, CLIP_BROAD_COPIED);
    if (ret != BROADCAST_OK) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "StopEvent failed, ret:%{public}d.", ret);
    }
    return ret;
}

static void EventListenerReceived(const EventNotify *eventNotify)
{
    if (eventNotify == nullptr) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "eventNotify is null");
        return;
    }
    PASTEBOARD_HILOGD(PASTEBOARD_MODULE_SERVICE, "recv event, data len: %{public}u, extra data len: %{public}u",
        eventNotify->dataLen, eventNotify->extDataLen);
    std::string networkId(eventNotify->senderNetworkId);
    uint16_t accountHash = Utils::ExtractAccountHash(eventNotify->uidHash);
    BroadcastManager::GetInstance().OnBroadcastReceive(networkId, eventNotify->data, eventNotify->dataLen,
        eventNotify->extData, eventNotify->extDataLen, accountHash);
}

void BroadcastManager::OnBroadcastReceive(std::string& networkId, uint8_t* data, uint32_t dataLen,
    uint8_t* exData, uint32_t exDataLen, uint16_t accountHash)
{
    PASTEBOARD_HILOGD(PASTEBOARD_MODULE_SERVICE, "%{public}s called, accountHash=%{private}u.", __func__, accountHash);
    std::shared_ptr<BroadcastManagerListener> listener;
    {
        std::lock_guard<std::mutex> lock(listenerMutex_);
        listener = broadcastManagerListener_;
    }
    if (listener == nullptr) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "listener is nullptr");
        return;
    }
    listener->OnReceiveData(networkId, data, dataLen, exData, exDataLen);
}

int32_t BroadcastManager::RegisterPasteboardEventListener(const std::shared_ptr<BroadcastManagerListener>& listener,
    uint16_t accountHash)
{
    RADAR_REPORT(RadarReporter::DFX_DISTRIBUTED_PASTEBOARD_BROADCAST_SEND, RadarReporter::DFX_REGISTER_SEND_LISTEN,
        RadarReporter::DFX_SUCCESS, RadarReporter::BIZ_STATE, RadarReporter::DFX_BEGIN);
    if (listener == nullptr) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "Registering listener failed");
        return BROADCAST_INVALID_PARAM;
    }
    {
        std::lock_guard<std::mutex> lock(listenerMutex_);
        broadcastManagerListener_ = listener;
        registeredAccountHash_ = accountHash;
    }
    EventListener eventListener = {
        .event = CLIP_BROAD_COPIED,
        .freq = EVENT_MID_FREQ,
        .deduplicate = true,
        .uidHash = {0},
        .OnEventReceived = EventListenerReceived,
    };
    Utils::FillUidHash(eventListener.uidHash, accountHash);
    int32_t ret = RegisterEventListener(pkgName_.c_str(), &eventListener);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "Register broadcast ret:%{public}d, accountHash:%{private}u.",
        ret, accountHash);
    RADAR_REPORT(RadarReporter::DFX_DISTRIBUTED_PASTEBOARD_BROADCAST_SEND, RadarReporter::DFX_REGISTER_SEND_LISTEN,
        RadarReporter::DFX_SUCCESS, RadarReporter::BIZ_STATE, RadarReporter::DFX_END);
    return ret;
}

int32_t BroadcastManager::UnregisterPasteboardEventListener()
{
    uint16_t accountHash;
    {
        std::lock_guard<std::mutex> lock(listenerMutex_);
        accountHash = registeredAccountHash_;
        broadcastManagerListener_ = nullptr;
        registeredAccountHash_ = 0;
    }
    EventListener eventListener = {
        .event = CLIP_BROAD_COPIED,
        .freq = EVENT_MID_FREQ,
        .deduplicate = true,
        .uidHash = {0},
        .OnEventReceived = EventListenerReceived,
    };
    Utils::FillUidHash(eventListener.uidHash, accountHash);
    int32_t ret = UnregisterEventListener(pkgName_.c_str(), &eventListener);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "Unregister broadcast ret:%{public}d, accountHash:%{private}u.",
        ret, accountHash);
    return ret;
}
} // namespace MiscServices
} // namespace OHOS
