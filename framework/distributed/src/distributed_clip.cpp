/*
 * Copyright (c) 2022-2026 Huawei Device Co., Ltd.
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
#include "distributed_clip.h"

#include "broadcast_manager_listener.h"
#include "c/ffrt_ipc.h"
#include "common/constant.h"
#include "common/pasteboard_common_utils.h"
#include "device/dev_profile.h"
#include "device_manager.h"
#include "eventcenter/pasteboard_event.h"
#include "eventcenter/event_center.h"
#include "distributed_kv_data_manager.h"
#include "hitrace_meter.h"
#include "wifi_device.h"
#include "pasteboard_error.h"
#include "pasteboard_event_dfx.h"
#include "pasteboard_hilog.h"
#include "securec.h"
#include "sync_callback.h"
#include "utils.h"

namespace OHOS::MiscServices {
using namespace OHOS::DistributedKv;
using namespace std::chrono;
using AllConnectErrorCode = AllConnectAdapter::ErrorCode;

constexpr const char *SEND_BROADCAST_TIME = "SEND_BROADCAST_TIME_64";
constexpr const char *RECEIVE_BROADCAST_TIME = "RECEIVE_BROADCAST_TIME_64";
constexpr const char *SEQ_ID = "SEQ_ID";
constexpr const char *DIS_SYNC_TIME = "DIS_SYNC_TIME";
constexpr const char *PEER_NET_ID = "PEER_NET_ID";
static constexpr int32_t AGING_CLEAR_TIME = 5 * 60 * 1000; // ms
static constexpr uint8_t MIMETYPE_ENABLED_VERSION = 7;

const std::map<std::string, uint8_t> DistributedClip::types_ = {
    {MIMETYPE_TEXT_PLAIN, PLAINTEXT_BROADCAST},
    {MIMETYPE_TEXT_URI, URI_BROADCAST},
    {MIMETYPE_TEXT_HTML, HTML_BROADCAST},
    {MIMETYPE_PIXELMAP, PIXELMAP_BROADCAST},
};

namespace {
void ResetPreSyncPasting(std::shared_ptr<PreSyncInfo> preSyncInfo)
{
    if (preSyncInfo) {
        std::lock_guard<std::mutex> tmpMutex(preSyncInfo->preSyncMutex);
        preSyncInfo->isPasting = false;
    }
}
} // namespace

DistributedClip &DistributedClip::GetInstance()
{
    static DistributedClip instance;
    return instance;
}

DistributedClip::DistributedClip()
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "construct");
    std::shared_lock<decltype(rwMutex_)> read(rwMutex_);
    InitTopEvent();
    LocalAgingDataClear();
    SyncAgingDataClear();
    DMAdapter::GetInstance().Register(this);
    preSyncHandler_ = std::make_shared<PreSyncHandler>();
    if (preSyncHandler_) {
        preSyncHandler_->Init(this);
    }
}

DistributedClip::~DistributedClip()
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "de-construct");
    BroadcastManager::GetInstance().StopPasteboardEvent();
    BroadcastManager::GetInstance().UnregisterPasteboardEventListener();
    DMAdapter::GetInstance().Unregister(this);
    preSyncHandler_ = nullptr;
    std::unique_lock<decltype(rwMutex_)> write(rwMutex_);
    DeInit(true);
}

bool DistributedClip::IsWiFiEnable()
{
    auto wifiMgr = OHOS::Wifi::WifiDevice::GetInstance(WIFI_DEVICE_ABILITY_ID);
    PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(
        wifiMgr, false, PASTEBOARD_MODULE_SERVICE, "Failed to get WifiDevice instance");
    OHOS::Wifi::WifiDetailState wifiState;
    wifiMgr->GetWifiDetailState(wifiState);
    return wifiState != OHOS::Wifi::WifiDetailState::STATE_INACTIVE;
}

std::shared_ptr<BroadcastManagerListener> DistributedClip::CreateBroadcastListener()
{
    std::shared_ptr<BroadcastManagerListener> broadcastListener = std::make_shared<BroadcastManagerListener>();
    auto callback = [this](const std::string& senderNetworkId, uint8_t* payload, uint32_t dataLen,
        uint8_t* exData, uint32_t exDataLen) {
        if (DistributedHardware::DeviceManager::GetInstance().IsSameAccount(senderNetworkId)) {
            NotifyDataReceive(senderNetworkId, payload, dataLen, exData, exDataLen);
        } else {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "not support different account, sender=%{public}.5s.",
                senderNetworkId.c_str());
        }
    };
    broadcastListener->SetNotify(callback);
    return broadcastListener;
}

void DistributedClip::RegisterListeners(int32_t userId)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "RegisterListeners userId=%{public}d", userId);
    PASTEBOARD_CHECK_AND_RETURN_LOGE(userId >= 0, PASTEBOARD_MODULE_SERVICE, "invalid userId=%{public}d", userId);
    auto accountHash = Utils::GetAccountHashByUserId(userId);
    registeredUserId_ = userId;
    auto broadcastListener = CreateBroadcastListener();
    BroadcastManager::GetInstance().RegisterPasteboardEventListener(broadcastListener, accountHash);
}

void DistributedClip::UnregisterListeners(int32_t userId)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "UnregisterListeners userId=%{public}d", userId);
    PASTEBOARD_CHECK_AND_RETURN_LOGE(userId >= 0, PASTEBOARD_MODULE_SERVICE, "invalid userId=%{public}d", userId);
    BroadcastManager::GetInstance().UnregisterPasteboardEventListener();
}

int32_t DistributedClip::SetPasteData(const GlobalEvent &event, const std::vector<uint8_t> &data, uint32_t version,
    const std::vector<uint8_t> &mimeTypes)
{
    PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(data.size() <= Utils::MAX_DISTRIBUTED_DATA_SIZE,
        static_cast<int32_t>(PasteboardError::INVALID_DATA_ERROR),
        PASTEBOARD_MODULE_SERVICE, "size invalid, size:%{public}zu", data.size());
    PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(
        IsWiFiEnable(), ERR_OK, PASTEBOARD_MODULE_SERVICE, "WiFi is disabled, not send Broadcast");
    GlobalEvent evt = event;
    evt.frameNum = (data.size() + Utils::MAX_VALUE_SIZE - 1) / Utils::MAX_VALUE_SIZE;
    std::unique_lock<decltype(rwMutex_)> write(rwMutex_);
    auto [userId, store] = GetStore(event.user);
    if (store == nullptr) {
        return ERR_OK;
    }
    store->RemoveDeviceData("");
    GlobalEvent eventDefault;
    eventDefault.deviceId = event.deviceId;
    if (!RemoveDirtyData(eventDefault, store)) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "RemoveDirtyData failed");
    }
    auto entries = Utils::Marshal(evt, data);
    store->PutBatch(entries);
    if (event.isDelay) {
        InitDelayRequestListener(store);
    }
    SaveLocalTopEvent(event);
    SaveTopEvent(event);
    SendBroadcastNotify(evt, data, false, version, mimeTypes);
    LocalAgingDataClear();
    return ERR_OK;
}

void DistributedClip::SetTopEventPullFinish(const GlobalEvent &event)
{
    std::lock_guard<std::mutex> lock(topEventMutex_);
    if (topEvent_ == event) {
        ClipPara::GetInstance().SetPullEvent(true);
    }
}

void DistributedClip::FillSyncTimeFromTopEvent(GlobalEvent &evt)
{
    if (evt.syncTime == 0) {
        std::lock_guard<std::mutex> lock(topEventMutex_);
        evt.syncTime = topEvent_.syncTime;
    }
}

std::pair<int32_t, int32_t> DistributedClip::GetPasteData(const GlobalEvent &event, std::vector<uint8_t> &data)
{
    if (!DistributedHardware::DeviceManager::GetInstance().IsSameAccount(event.deviceId)) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "device is not same account");
        return std::make_pair(0, -1);
    }

    int32_t syncTime = -1;
    if (GetExtPasteData(event, data, syncTime)) {
        ClearPreSyncCounter(event.deviceId, event.user);
        return std::make_pair(0, syncTime);
    }

    DataQuery query;
    query.KeyPrefix(Utils::GetDataPrefix(event));
    std::unique_lock<decltype(rwMutex_)> write(rwMutex_);
    auto [userId, store] = GetStore(event.user);
    if (store == nullptr) {
        return std::make_pair(0, -1);
    }
    std::shared_ptr<PreSyncInfo> preSyncInfo = CheckAndWaitPreSyncFinish(event);
    int frameNum = 0;
    std::vector<Entry> entries;
    store->GetEntries(query, entries);
    GlobalEvent evt = event;
    if (!entries.empty()) {
        frameNum = Utils::GetFrameNumFromDataKey(entries.front().key.ToString());
    }
    FillSyncTimeFromTopEvent(evt);
    if (entries.size() == 0 || static_cast<uint64_t>(frameNum) !=  entries.size()) {
        RADAR_REPORT(RadarReporter::DFX_DISTRIBUTED_PASTEBOARD_BROADCAST_PULL, RadarReporter::DFX_GET_PASTE_DATA_SYNC,
            RadarReporter::DFX_SUCCESS, RadarReporter::BIZ_STATE, RadarReporter::DFX_BEGIN);
        auto ret = DoSync(evt, query);
        PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "sync ret=%{public}d, seqId=%{public}d, deviceId=%{public}.5s",
            ret, event.seqId, event.deviceId.c_str());
        if (ret != 0) {
            return std::make_pair(ret, -1);
        }
        SetTopEventPullFinish(event);
        if (!RemoveDirtyData(event, store)) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "RemoveDirtyData failed");
        }
        entries.clear();
        store->GetEntries(query, entries);
    }
    ClearPreSyncCounter(event.deviceId, event.user);
    ResetPreSyncPasting(preSyncInfo);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "size=%{public}zu, seqId=%{public}d, deviceId=%{public}.5s",
        entries.size(), event.seqId, event.deviceId.c_str());
    data = Utils::Unmarshal(entries);
    return std::make_pair(0, evt.syncTime);
}

std::vector<ClipPlugin::GlobalEvent> DistributedClip::GetTopEvents(uint32_t topN, int32_t user)
{
    if (topN != 1) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "topN=%{public}d", topN);
    }
    std::lock_guard<std::mutex> lock(topEventMutex_);
    if (topEvent_.expiration == 0 || topEvent_.deviceId.empty()) {
        return {};
    }
    if (user != Utils::ERROR_USERID && topEvent_.user != static_cast<uint16_t>(user)) {
        return {};
    }
    std::vector<ClipPlugin::GlobalEvent> events;
    events.push_back(topEvent_);
    UpdateGetEventClipPara(events[0].expiration, events[0].deviceId);
    return events;
}

ClipPlugin::GlobalEvent DistributedClip::GetTopEvent()
{
    std::lock_guard<std::mutex> lock(topEventMutex_);
    return topEvent_;
}

void DistributedClip::Clear(int32_t user)
{
    std::unique_lock<decltype(rwMutex_)> write(rwMutex_);
    auto [userId, store] = GetStore(user);
    if (store == nullptr) {
        return;
    }
    store->RemoveDeviceData("");
    GlobalEvent event;
    event.deviceId = DMAdapter::GetInstance().GetLocalNetworkId();
    event.user = user;
    SaveTopEvent(event);
    if (!RemoveDirtyData(event, store)) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "RemoveDirtyData failed");
    }
    SendBroadcastNotify(event, std::vector<uint8_t>(), true);
}

int32_t DistributedClip::Close(int32_t user)
{
    std::unique_lock<ffrt::shared_mutex> write(storeInfoMapMutex_);
    DistributedKvDataManager manager;
    auto storeInfoIter = storeInfoMap_.find(user);
    if (storeInfoIter != storeInfoMap_.end() && storeInfoIter->second.status == CLOSED) {
        PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "is already close kv store");
        return Status::SUCCESS;
    }
    Status status = manager.CloseKvStore({ APP_ID }, { STORE_ID }, user);
    std::shared_ptr<Store> store = nullptr;
    if (storeInfoIter != storeInfoMap_.end()) {
        store = storeInfoIter->second.store;
    }
    if (store != nullptr) {
        store->isSubscibe_ = false;
    }
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "close kv store, userId=%{public}d, status=%{public}d", user, status);
    if (storeInfoIter != storeInfoMap_.end()) {
        storeInfoIter->second.status = status == Status::SUCCESS ? CLOSED : OPEN;
    }
    return status;
}

void DistributedClip::Online(const std::string &device)
{
}

void DistributedClip::Offline(const std::string &device)
{
}

void DistributedClip::OnReady(const std::string &device)
{
    std::vector<ClipPlugin::GlobalEvent> events = GetTopEvents(1, 0);
    if (events.empty()) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "events is nullptr");
        return;
    }
    GlobalEvent event = events[0];
    std::string localNetworkId = DMAdapter::GetInstance().GetLocalNetworkId();
    std::vector<std::string> netWorkIds;
    netWorkIds.push_back(device);
    auto cTime = static_cast<uint64_t>(Utils::GetBootTimeMs());
    PASTEBOARD_CHECK_AND_RETURN_LOGE(cTime != 0, PASTEBOARD_MODULE_SERVICE, "get time error");
    if (localNetworkId == event.deviceId && cTime < event.expiration) {
        SendBroadcastNotify(event);
    }
}

void DistributedClip::DeInit(bool destroy)
{
    (void)destroy;
    auto [userId, store] = GetStore();
    if (!RemoveDirtyData(GlobalEvent(), store)) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "RemoveDirtyData failed");
    }
    std::unique_lock<ffrt::shared_mutex> write(storeInfoMapMutex_);
    storeInfoMap_.clear();
    DistributedKvDataManager manager;
    manager.CloseKvStore({ APP_ID }, { STORE_ID }, userId);
}

std::shared_ptr<Store> DistributedClip::InitializeStore(int32_t userId)
{
    auto store = std::make_shared<Store>();
    if (store->Initialize() != Status::SUCCESS) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "initialize failed");
        return nullptr;
    }
    if (userId == Utils::ERROR_USERID) {
        userId = Utils::GetCurrentAccountId();
        if (userId == Utils::ERROR_USERID) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "userId is error");
            return nullptr;
        }
    }
    StoreInfo storeInfo{store, OPEN};
    storeInfoMap_.insert(std::make_pair(userId, storeInfo));
    return store;
}

bool DistributedClip::InitTopEvent()
{
    auto [userId, store] = GetStore();
    if (store == nullptr) {
        return false;
    }
    Value value;
    auto status = store->Get(Utils::BROADCAST_PREFIX, value);
    if (status != SUCCESS) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "Get BROADCAST_PREFIX failed, status is %{public}d", status);
        return false;
    }
    GlobalEvent event;
    if (!event.Unmarshall(value.ToString())) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "Unmarshall event failed");
        return false;
    }
    std::lock_guard<std::mutex> lock(topEventMutex_);
    uint64_t curTime = static_cast<uint64_t>(Utils::GetBootTimeMs());
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "event.expiration = %{public}" PRIu64 ", curTime = %{public}" PRIu64,
        event.expiration, curTime);
    if (event.expiration < curTime + EXPIRATION_INTERVAL) {
        PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "use event from store");
        topEvent_ = event;
    }
    return true;
}

bool DistributedClip::InitDelayRequestListener(std::shared_ptr<Store> store)
{
    PASTEBOARD_CHECK_AND_RETURN_RET_LOGI(store != nullptr, false, PASTEBOARD_MODULE_SERVICE, "store is nullptr");
    PASTEBOARD_CHECK_AND_RETURN_RET_LOGD(!store->isSubscibe_, false, PASTEBOARD_MODULE_SERVICE, "already registered");
    StoreObserver::RequestHandler handler = std::bind(&DistributedClip::ProcessDelayRequest, this,
        std::placeholders::_1);
    auto requestObserver = std::make_shared<StoreObserver>();
    requestObserver->InitRequestHandler(handler);
    auto status = store->SubscribeKvStore(SUBSCRIBE_TYPE_REMOTE, requestObserver);
    if (status != SUCCESS) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "subscribe store observer fail, status is %{public}d", status);
        return false;
    }
    store->isSubscibe_ = true;
    return true;
}

void DistributedClip::ProcessDelayRequest(const RequestEvent &reqEvent)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "request event=%{public}s", reqEvent.ToString().c_str());
    std::lock_guard<std::mutex> lock(delayMutex_);
    PASTEBOARD_CHECK_AND_RETURN_LOGE(delayDataCallback_ != nullptr, PASTEBOARD_MODULE_SERVICE,
        "delay data callback is null");
    PASTEBOARD_CHECK_AND_RETURN_LOGE(delayEntryCallback_ != nullptr, PASTEBOARD_MODULE_SERVICE,
        "delay entry callback is null");

    GlobalEvent event;
    {
        std::lock_guard<std::mutex> lock(localTopEventMutex_);
        event = localTopEvent_;
    }
    auto [userId, store] = GetStore(event.user);
    if (store == nullptr) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "store is nullptr");
        return;
    }
    if (reqEvent.seqId != event.seqId) {
        PASTEBOARD_HILOGW(PASTEBOARD_MODULE_SERVICE,
            "local seqId is out, current seqId=%{public}d, request seqId=%{public}d", event.seqId, reqEvent.seqId);
        NotifyDelayResponse(reqEvent, static_cast<int32_t>(PasteboardError::INVALID_EVENT_ERROR), store);
        return;
    }
    if (!event.isDelay) {
        PASTEBOARD_HILOGW(PASTEBOARD_MODULE_SERVICE,
            "local seqId is not delay, current seqId=%{public}d", event.seqId);
        NotifyDelayResponse(reqEvent, static_cast<int32_t>(PasteboardError::E_OK), store);
        return;
    }

    std::vector<uint8_t> rawData;
    int32_t result = reqEvent.dataType.empty() ? delayDataCallback_(event, reqEvent.version, rawData) :
        delayEntryCallback_(event, reqEvent.recordId, reqEvent.dataType, rawData);
    ProcessDataAndUpdateStore(reqEvent, event, rawData, store, result);
    int32_t ret = NotifyDelayResponse(reqEvent, result, store);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE,
        "response event=%{public}s, size=%{public}zu, result=%{public}d, ret=%{public}d",
        reqEvent.ToString().c_str(), rawData.size(), result, ret);
}

void DistributedClip::ProcessDataAndUpdateStore(const RequestEvent &reqEvent, GlobalEvent &event,
    std::vector<uint8_t> &rawData, std::shared_ptr<Store> store, int32_t result)
{
    if (result == static_cast<int32_t>(PasteboardError::E_OK)) {
        std::unique_lock<decltype(rwMutex_)> write(rwMutex_);
        event.frameNum = (rawData.size() + Utils::MAX_VALUE_SIZE - 1) / Utils::MAX_VALUE_SIZE;
        if (!RemoveDirtyData(event, store, event.frameNum)) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "RemoveDirtyData failed");
        }
        auto entries = reqEvent.dataType.empty() ? Utils::Marshal(event, rawData) :
            Utils::Marshal(event, reqEvent.recordId, reqEvent.dataType, rawData);
        store->PutBatch(entries);

        std::lock_guard<std::mutex> lock(localTopEventMutex_);
        if (event.seqId == localTopEvent_.seqId) {
            localTopEvent_.isDelay = true;
        }
    }
}

int32_t DistributedClip::NotifyDelayResponse(
    const RequestEvent &reqEvent, int32_t result, const std::shared_ptr<Store> store)
{
    PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(store != nullptr, Status::STORE_NOT_OPEN,
        PASTEBOARD_MODULE_SERVICE, "store is nullptr");
    ResponseEvent responseEvt;
    responseEvt.seqId = reqEvent.seqId;
    responseEvt.recordId = reqEvent.recordId;
    responseEvt.dataType = reqEvent.dataType;
    responseEvt.result = result;
    auto localNetworkId = DMAdapter::GetInstance().GetLocalNetworkId();
    auto responseData = responseEvt.Marshall();
    auto status = store->Put(Utils::GetStoreEventKey(localNetworkId, false), responseData);
    if (status != SUCCESS) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "put delay response event fail, source deviceId:%{public}.5s,"
            "status:%{public}d", reqEvent.deviceId.c_str(), status);
        return status;
    }
    DataQuery responseQuery;
    responseQuery.KeyPrefix(Utils::GetStoreEventKey(localNetworkId, false));
    status = store->Sync({ reqEvent.deviceId }, PUSH, responseQuery, true, nullptr);
    if (status != SUCCESS) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "sync delay response event fail, deviceId:%{public}.5s,"
            "status:%{public}d", reqEvent.deviceId.c_str(), status);
        return status;
    }
    return status;
}

bool DistributedClip::RemoveDirtyData(const GlobalEvent &event, std::shared_ptr<Store> store, uint32_t frameNum)
{
    if (store == nullptr) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "store is nullptr");
        return false;
    }
    auto prefix = Utils::GetAllDataPrefix(event);
    Key exceptPrefix = Utils::GetDataPrefix(event);
    if (frameNum != 0) {
        exceptPrefix = Utils::GetDataPrefix(event) + "_" + std::to_string(event.frameNum);
    }
    return store->RemoveDirtyData(prefix, exceptPrefix);
}

uint8_t DistributedClip::GetTypesDescription(const GlobalEvent& event)
{
    uint8_t typesDescription = 0;
    auto& types = event.dataType;
    for (auto const& type: types) {
        auto it = types_.find(type);
        if (it != types_.end()) {
            typesDescription |= it->second;
        }
    }
    return typesDescription;
}

void DistributedClip::SetTypes(GlobalEvent& event, uint8_t typesDescription)
{
    for (auto const& [type, offset]: types_) {
        if (typesDescription & offset) {
            event.dataType.emplace_back(type);
        }
    }
}

int32_t DistributedClip::DispatchBroadcast(uint32_t version, const std::vector<uint8_t> &exData,
    const std::vector<uint8_t> &mimeTypes, const GlobalEvent &event, int32_t accountHash,
    const std::vector<uint8_t> &rawInformation)
{
    int32_t ret = BroadcastManager::BROADCAST_OK;
    if (version >= MIMETYPE_ENABLED_VERSION) {
        if (exData.size() <= EVENT_DATA_MAX_LENGTH) {
            ret = BroadcastManager::GetInstance().SendPasteboardEvent(rawInformation.data(),
                ClipPara::MessageLen::LENGTH_DEFAULT, const_cast<uint8_t *>(exData.data()),
                exData.size(), accountHash);
        } else {
            ret = BroadcastManager::GetInstance().SendPasteboardEvent(rawInformation.data(),
                ClipPara::MessageLen::LENGTH_DEFAULT, const_cast<uint8_t *>(mimeTypes.data()),
                mimeTypes.size(), accountHash);
        }
    } else {
        if (exData.size() <= EVENT_DATA_MAX_LENGTH && !event.isDelay) {
            ret = BroadcastManager::GetInstance().SendPasteboardEvent(rawInformation.data(),
                ClipPara::MessageLen::LENGTH_DEFAULT, const_cast<uint8_t *>(exData.data()),
                exData.size(), accountHash);
        } else {
            ret = BroadcastManager::GetInstance().SendPasteboardEvent(rawInformation.data(),
                ClipPara::MessageLen::LENGTH_DEFAULT, nullptr, 0, accountHash);
        }
    }
    return ret;
}

ClipPlugin::InfoType DistributedClip::DecideSendVersion(
    const std::vector<uint8_t> &exData, uint32_t version, bool isDelay)
{
    if (exData.size() > EVENT_DATA_MAX_LENGTH && version >= MIMETYPE_ENABLED_VERSION) {
        return InfoType::MIMETYPE;
    } else if (exData.size() <= EVENT_DATA_MAX_LENGTH && isDelay) {
        return InfoType::DELAY_DATA;
    } else {
        return InfoType::DEFAULT;
    }
}

void DistributedClip::SendBroadcastNotify(const GlobalEvent &event, const std::vector<uint8_t> &exData, bool isClear,
    uint32_t version, const std::vector<uint8_t> &mimeTypes)
{
    SendInfoBrief sendInfoBrief;
    sendInfoBrief.seqId = event.seqId;
    sendInfoBrief.dataSize = static_cast<uint8_t>(std::ceil(exData.size() / Utils::SIZE_K / Utils::SIZE_K));
    auto userId = (event.user == 0) ? Utils::GetCurrentAccountId() : event.user;
    sendInfoBrief.accountHash = Utils::GetAccountHashByUserId(userId);
    sendInfoBrief.dataDescription |= GetTypesDescription(event);
    sendInfoBrief.version = DecideSendVersion(exData, version, event.isDelay);
    if (isClear) {
        sendInfoBrief.dataDescription |= CLEAR_BROADCAST;
    }
    if (event.isDelay) {
        sendInfoBrief.dataDescription |= DELAY_BROADCAST;
    }
    if (event.notNeedLink) {
        sendInfoBrief.dataDescription |= NOTLINK_BROADCAST;
    }
    auto dataDescription = sendInfoBrief.dataDescription;
    auto seqId = sendInfoBrief.seqId;
    std::vector<uint8_t> rawInformation(ClipPara::MessageLen::LENGTH_DEFAULT);
    if (!Utils::Encode(sendInfoBrief, &rawInformation[0])) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "encode fail, seqId=%{public}d, dataDescription=%{public}d",
            seqId, dataDescription);
        return;
    }
    auto clearTime = static_cast<uint64_t>(Utils::GetBootTimeMs());
    clearTime_ = clearTime;
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SendBroadcastNotify, isClear=%{public}d, dataDescription=%{public}d,"
        "seqId=%{public}d, sendTime=%{public}" PRIu64 ", exDataLen=%{public}zu, isDelay=%{public}d, version=%{public}u,"
        "userId=%{public}d, accountHash=%{public}d",
        isClear, dataDescription, seqId, clearTime, exData.size(), event.isDelay, version, userId,
        sendInfoBrief.accountHash);
    int32_t ret = BroadcastManager::BROADCAST_OK;
    auto accountHash = sendInfoBrief.accountHash;
    ret = DispatchBroadcast(version, exData, mimeTypes, event, accountHash, rawInformation);
    if (ret != BroadcastManager::BROADCAST_OK) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "SendBroadcastNotify fail, ret=%{public}d, seqId=%{public}d,"
            "dataDescription:%{public}d", ret, seqId, dataDescription);
    }
    if (isClear) {
        return;
    }
    RADAR_REPORT(RadarReporter::DFX_DISTRIBUTED_PASTEBOARD_BROADCAST_SEND, RadarReporter::DFX_RECORD_SEND_BROADCAST,
        RadarReporter::DFX_SUCCESS, SEND_BROADCAST_TIME, clearTime);
    UpdateSetDataClipPara(event.expiration);
}

bool DistributedClip::IsExpiredBroadcast(uint16_t seqId, const std::string& senderNetworkId, uint64_t time)
{
    BroadcastInfo info;
    info.seqId = seqId;
    info.networkId = senderNetworkId;
    info.time = time + EXPIRATION_INTERVAL;
    std::lock_guard<std::mutex> lock(broadcastInfoLock_);
    broadcastInfo_.erase(
        std::remove_if(broadcastInfo_.begin(), broadcastInfo_.end(),
            [time](const BroadcastInfo &item) {
                return time >= item.time;
            }),
        broadcastInfo_.end()
    );
    for (size_t i = 0; i < broadcastInfo_.size(); ++i) {
        if (broadcastInfo_[i].seqId == seqId && broadcastInfo_[i].networkId == senderNetworkId) {
            if (broadcastInfo_[i].time < (clearTime_ + EXPIRATION_INTERVAL)) {
                PASTEBOARD_HILOGD(PASTEBOARD_MODULE_SERVICE, "broadcast cleared, no need store");
                return true;
            } else {
                PASTEBOARD_HILOGD(PASTEBOARD_MODULE_SERVICE, "broadcast info need replace");
                broadcastInfo_[i].time = info.time;
                return false;
            }
        }
    }
    broadcastInfo_.push_back(info);
    return false;
}

bool DistributedClip::HandleClearBroadcast(const SendInfoBrief &sendInfoBrief, const std::string &senderNetworkId,
    GlobalEvent &event)
{
    if ((sendInfoBrief.dataDescription & CLEAR_BROADCAST) == 0) {
        return false;
    }
    {
        std::lock_guard<std::mutex> lock(topEventMutex_);
        if (topEvent_.deviceId != senderNetworkId) {
            return true;
        }
    }
    auto [userId, store] = GetStore(event.user);
    if (store == nullptr) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "store is nullptr");
        return true;
    }
    if (!RemoveDirtyData(event, store)) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "RemoveDirtyData failed");
    }
    event.deviceId = "";
    SaveTopEvent(event);
    return true;
}

void DistributedClip::FinalizeReceive(GlobalEvent &event)
{
    RemoveRemoteData();
    SyncAgingDataClear();
    SaveTopEvent(event);
}

void DistributedClip::NotifyDataReceive(const std::string& senderNetworkId, uint8_t* payload, uint32_t dataLen,
    uint8_t *exData, uint32_t exDataLen)
{
    SendInfoBrief sendInfoBrief;
    auto ret = Utils::Decode(sendInfoBrief, payload, dataLen);
    auto time = static_cast<uint64_t>(Utils::GetBootTimeMs());
    PASTEBOARD_CHECK_AND_RETURN_LOGE(time != 0, PASTEBOARD_MODULE_SERVICE, "get time error");
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "NotifyDataReceive networkId=%{public}.5s, seqId=%{public}d,"
        "dataDescription=%{public}d, dataLen=%{public}d, time=%{public}" PRIu64 ", accountHash=%{public}d",
        senderNetworkId.c_str(), sendInfoBrief.seqId, sendInfoBrief.dataDescription, dataLen, time,
        sendInfoBrief.accountHash);
    RADAR_REPORT(RadarReporter::DFX_DISTRIBUTED_PASTEBOARD_BROADCAST_RECEIVE,
        RadarReporter::DFX_RECORD_RECEIVE_BROADCAST, RadarReporter::DFX_SUCCESS, RECEIVE_BROADCAST_TIME,
        time, PEER_NET_ID, Utils::AnonymousDeviceId(senderNetworkId));
    PASTEBOARD_CHECK_AND_RETURN_LOGE(ret, PASTEBOARD_MODULE_SERVICE, "decode failed, ret=%{public}d", ret);
    PASTEBOARD_CHECK_AND_RETURN_LOGE(!(sendInfoBrief.version == InfoType::DEFAULT && sendInfoBrief.dataSize >
        maxLocalCapacity_), PASTEBOARD_MODULE_SERVICE, "dateSize exceeded, size=%{public}d", sendInfoBrief.dataSize);
    SendInformation sendInformation = Convert(sendInfoBrief, time);
    GlobalEvent event;
    auto registeredUserId = registeredUserId_.load();
    event.user = static_cast<uint16_t>(
        (registeredUserId == Utils::ERROR_USERID) ? Utils::GetCurrentAccountId() : registeredUserId);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "NotifyDataReceive userId=%{public}d, accountHash=%{public}d",
        event.user, sendInfoBrief.accountHash);
    event.version = sendInfoBrief.version;
    SetTypes(event, sendInfoBrief.dataDescription);
    event.deviceId = senderNetworkId;
    event.isDelay = (sendInfoBrief.dataDescription & DELAY_BROADCAST) != 0;
    event.notNeedLink = (sendInfoBrief.dataDescription & NOTLINK_BROADCAST) != 0;
    if (HandleClearBroadcast(sendInfoBrief, senderNetworkId, event)) {
        return;
    }
    bool isExpired = IsExpiredBroadcast(sendInfoBrief.seqId, senderNetworkId, time);
    PASTEBOARD_CHECK_AND_RETURN_LOGE(!isExpired, PASTEBOARD_MODULE_SERVICE, "broadcast is expired");
    event.expiration = sendInformation.timeStamp;
    event.seqId = sendInfoBrief.seqId;
    event.status = ClipPlugin::EVT_NORMAL;
    FinalizeReceive(event);
    UpdateDataReceiveClipPara(event, sendInformation);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "version=%{public}d, dataSize=%{public}d, exDataLen=%{public}u",
        sendInfoBrief.version, sendInfoBrief.dataSize, exDataLen);
    bool storeExData = SaveExtData(event, exData, exDataLen);

    auto evt = std::make_unique<Event>(Event::EVT_REMOTE_CHANGE);
    EventCenter::GetInstance().PostEvent(std::move(evt));
    if (event.isDelay) {
        return;
    }

    if (!storeExData) {
        AddPreSyncMonitor(event.user, senderNetworkId);
    }
}

void DistributedClip::OnAgingDataClear(bool isLocal, int32_t userId, std::shared_ptr<Store> store)
{
    std::unique_lock<decltype(rwMutex_)> write(rwMutex_);
    if (store != nullptr) {
        DistributedKvDataManager manager;
        bool isClose = false;
        {
            std::unique_lock<ffrt::shared_mutex> write(storeInfoMapMutex_);
            auto storeInfoIter = storeInfoMap_.find(userId);
            if (storeInfoIter != storeInfoMap_.end() && storeInfoIter->second.status == CLOSED) {
                Status status = store->OpenKvStore(userId);
                storeInfoIter->second.status = status == Status::SUCCESS ? OPEN : CLOSED;
                isClose = true;
            }
        }
        if (isLocal) {
            GlobalEvent event;
            event.deviceId = DMAdapter::GetInstance().GetLocalNetworkId();
            auto prefix = Utils::GetAllDataPrefix(event);
            store->RemoveLocalData(prefix);
        } else {
            store->RemoveDeviceData("");
        }
        if (isClose) {
            Close(userId);
        }
    }
}

void DistributedClip::AgingDataClear(bool isLocal)
{
    if (ffrtTimer == nullptr) {
        ffrtTimer = std::make_shared<FFRTTimer>("aging_data_clear");
    }
    auto [userId, store] = GetStore();
    FFRTTask task = [=, userId = userId, store = store] {
        std::thread thread([=]() {
            OnAgingDataClear(isLocal, userId, store);
            ClearExtData();
        });
        PasteBoardCommonUtils::SetThreadTaskName(thread, "AgingDataClear");
        thread.detach();
    };
    std::string timerId = isLocal ? "SendBroad_" : "ReceiveBroad_";
    timerId += std::to_string(userId);
    ffrtTimer->SetTimer(timerId, task, AGING_CLEAR_TIME);
}

void DistributedClip::LocalAgingDataClear()
{
    AgingDataClear(true);
}

void DistributedClip::SyncAgingDataClear()
{
    AgingDataClear(false);
}

void DistributedClip::RemoveRemoteData()
{
    std::unique_lock<decltype(rwMutex_)> write(rwMutex_);
    auto [userId, store] = GetStore();
    if (store == nullptr) {
        return;
    }
    store->RemoveDeviceData("");
}

void DistributedClip::SaveTopEvent(const GlobalEvent &event)
{
    auto [userId, store] = GetStore(event.user);
    if (store == nullptr) {
        return;
    }
    std::string data = event.Marshall();
    auto status = store->Put(Utils::BROADCAST_PREFIX, data);
    if (status != SUCCESS) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE,
            "Put BROADCAST failed, seqId=%{public}d, expiration=%{public}lu, status is %{public}d",
            event.seqId, event.expiration, status);
        return;
    }
    {
        std::lock_guard<std::mutex> lock(topEventMutex_);
        topEvent_ = event;
    }
}

void DistributedClip::SaveLocalTopEvent(const GlobalEvent &event)
{
    std::lock_guard<std::mutex> lock(localTopEventMutex_);
    localTopEvent_ = event;
}

void DistributedClip::UpdateSetDataClipPara(const uint64_t expiration)
{
    PASTEBOARD_HILOGD(PASTEBOARD_MODULE_SERVICE, "UpdateSetDataClipPara");
    ClipPara::GetInstance().InitMemberVariable();
    ClipPara::GetInstance().SetLocalExpiration(expiration);
}

void DistributedClip::UpdateGetEventClipPara(const uint64_t expiration, const std::string &deviceId)
{
    PASTEBOARD_HILOGD(PASTEBOARD_MODULE_SERVICE, "UpdateGetEventClipPara");
    ClipPara::GetInstance().SetLastSyncNetworkId(deviceId);
    ClipPara::GetInstance().SetPasted(true);
}

void DistributedClip::UpdateClearDataClipPara()
{
    PASTEBOARD_HILOGD(PASTEBOARD_MODULE_SERVICE, "UpdateClearDataClipPara");
    ClipPara::GetInstance().InitMemberVariable();
    ClipPara::GetInstance().SetLastLocalSyncKey("");
    ClipPara::GetInstance().SetLocalExpiration(0);
}

void DistributedClip::UpdateDataReceiveClipPara(const GlobalEvent &event, const SendInformation &sendInformation)
{
    PASTEBOARD_HILOGD(PASTEBOARD_MODULE_SERVICE, "UpdateDataReceiveClipPara");
    auto curRemoteSyncKey = Utils::GetDataPrefix(event);
    ClipPara::GetInstance().InitMemberVariable();
    ClipPara::GetInstance().SetSendInformation(sendInformation);
    ClipPara::GetInstance().SetLastSyncNetworkId(event.deviceId);
    ClipPara::GetInstance().SetLastRemoteSyncKey(curRemoteSyncKey);
    ClipPara::GetInstance().SetRemoteExpiration(sendInformation.timeStamp);
    PASTEBOARD_HILOGD(PASTEBOARD_MODULE_SERVICE,
        "UpdateDataReceiveClipPara end. curRemoteSyncKey=%{public}s", curRemoteSyncKey.c_str());
}

DistributedClip::SendInformation DistributedClip::Convert(const SendInfoBrief &sendInfoBrief, uint64_t curTime)
{
    SendInformation sendInformation;
    sendInformation.timeStamp = curTime + EXPIRATION_INTERVAL;
    sendInformation.seqId = sendInfoBrief.seqId;
    return sendInformation;
}

DistributedClip::SendInfoBrief DistributedClip::Convert(const SendInformation &sendInformation)
{
    SendInfoBrief sendInfoBrief;
    sendInfoBrief.seqId = sendInformation.seqId;
    return sendInfoBrief;
}

int32_t DistributedClip::ApplyAdvancedResource(const std::string &deviceId)
{
    return allConnect_.ApplyAdvancedResource(deviceId);
}

int32_t DistributedClip::PublishServiceState(const std::string &networkId, ClipPlugin::ServiceStatus status)
{
    return allConnect_.PublishServiceState(networkId, status);
}

int32_t DistributedClip::DoSync(GlobalEvent &event, const DataQuery &query, uint32_t recordId,
    const std::string &utdType)
{
    auto [userId, store] = GetStore(event.user);
    if (store == nullptr) {
        return Status::STORE_NOT_OPEN;
    }
    auto localNetworkId = DMAdapter::GetInstance().GetLocalNetworkId();
    if (event.isDelay) {
        RequestEvent requestEvt;
        requestEvt.version = 1;
        requestEvt.seqId = event.seqId;
        requestEvt.deviceId = localNetworkId;
        requestEvt.targetDeviceId = event.deviceId;
        requestEvt.recordId = recordId;
        requestEvt.dataType = utdType;
        auto requestData = requestEvt.Marshall();
        auto result = store->Put(Utils::GetStoreEventKey(localNetworkId, true), requestData);
        if (result != SUCCESS) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "put delay request event fail, source deviceId:%{public}.5s,"
                "status:%{public}d", event.deviceId.c_str(), result);
            return result;
        }
    }
    int32_t status = allConnect_.ApplyAdvancedResource(event.deviceId);
    PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(status == AllConnectErrorCode::SUCCESS, status, PASTEBOARD_MODULE_SERVICE,
        "apply recource failed, deviceId=%{public}.5s, ret=%{public}d", event.deviceId.c_str(), status);

    status = allConnect_.PublishServiceState(event.deviceId, ServiceStatus::CONNECT_SUCC);
    PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(status == AllConnectErrorCode::SUCCESS, status, PASTEBOARD_MODULE_SERVICE,
        "publish CONNECT_SUCC failed, deviceId=%{public}.5s, ret=%{public}d", event.deviceId.c_str(), status);

    if (event.isDelay) {
        status = DoSyncPush(event, localNetworkId, store);
        if (status != static_cast<int32_t>(PasteboardError::E_OK)) {
            return status;
        }
    }

    status = DoSyncPull(event, query);
    return status;
}

int32_t DistributedClip::DoSyncPush(
    GlobalEvent &event, const std::string &localNetworkId, const std::shared_ptr<Store> store)
{
    PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(store != nullptr, Status::STORE_NOT_OPEN,
        PASTEBOARD_MODULE_SERVICE, "store is nullptr");
    constexpr uint32_t SYNC_INTERVAL = 30 * 1000; // 30 seconds
    auto responseObserver = std::make_shared<StoreObserver>(static_cast<int32_t>(PasteboardError::TIMEOUT_ERROR));
    responseObserver->InitInterval(SYNC_INTERVAL);
    int32_t status = store->SubscribeKvStore(SUBSCRIBE_TYPE_REMOTE, responseObserver);
    auto requestCallback = std::make_shared<SyncCallback>(event.seqId, SYNC_INTERVAL);
    DataQuery requestQuery;
    requestQuery.KeyPrefix(Utils::GetStoreEventKey(localNetworkId, true));
    do {
        status = store->Sync({ event.deviceId }, PUSH, requestQuery, true, requestCallback);
        if (status != SUCCESS) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "sync delay request failed, deviceId=%{public}.5s,"
                "status=%{public}d", event.deviceId.c_str(), status);
            break;
        }
        status = requestCallback->GetSyncStatus();
        if (status != SUCCESS) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "sync delay request return fail, deviceId=%{public}.5s,"
                "status=%{public}d", event.deviceId.c_str(), status);
            break;
        }
        ResponseEvent responseEvt = responseObserver->GetResponseEvent();
        status = responseEvt.result;
        if (status != static_cast<int32_t>(PasteboardError::E_OK)) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "sync delay response return fail, deviceId=%{public}.5s,"
                "status=%{public}d", event.deviceId.c_str(), status);
            break;
        }
        PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "do sync push succ, deviceId=%{public}.5s",
            event.deviceId.c_str());
    } while (false);

    store->UnSubscribeKvStore(SUBSCRIBE_TYPE_REMOTE, responseObserver);
    return status;
}

int32_t DistributedClip::DoSyncPull(GlobalEvent &event, const DataQuery& query)
{
    constexpr const char* TRACE_INFO_PASTE = "DistributedClip::GetPasteData sync";
    constexpr int32_t TRACE_TASK_ID_PASTE = 2;
    auto startTime = static_cast<uint64_t>(duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count());
    StartAsyncTrace(HITRACE_TAG_MISC, TRACE_INFO_PASTE, TRACE_TASK_ID_PASTE);
    auto callback = std::make_shared<SyncCallback>(event.seqId, DATA_SYNC_INTERVAL);
    auto [userId, store] = GetStore(event.user);
    if (store == nullptr) {
        return Status::STORE_NOT_OPEN;
    }
    int32_t status = store->Sync({ event.deviceId }, PULL, query, true, callback);
    if (status != SUCCESS) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "sync request failed, status=%{public}d, deviceId=%{public}.5s",
            status, event.deviceId.c_str());
        FinishAsyncTrace(HITRACE_TAG_MISC, TRACE_INFO_PASTE, TRACE_TASK_ID_PASTE);
        return status;
    }
    status = callback->GetSyncStatus();
    FinishAsyncTrace(HITRACE_TAG_MISC, TRACE_INFO_PASTE, TRACE_TASK_ID_PASTE);
    if (status != SUCCESS) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "sync return failed, status=%{public}d, deviceId=%{public}.5s",
            status, event.deviceId.c_str());
    }
    uint64_t disSyncTime = 0;
    auto endTime = static_cast<uint64_t>(duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count());
    if (startTime < endTime) {
        disSyncTime = endTime - startTime;
    }
    if (disSyncTime > DATA_SYNC_INTERVAL) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE,
            "sync time is overtime seqId=%{public}d, sync time=%{public}lu, deviceId=%{public}.5s",
            event.seqId, disSyncTime, event.deviceId.c_str());
    }
    event.syncTime = static_cast<int32_t>(disSyncTime);
    RADAR_REPORT(RadarReporter::DFX_DISTRIBUTED_PASTEBOARD_BROADCAST_PULL, RadarReporter::DFX_SYNC_DETAIL,
        RadarReporter::DFX_SUCCESS, RadarReporter::BIZ_STATE, RadarReporter::DFX_END, SEQ_ID,
        event.seqId, DIS_SYNC_TIME, disSyncTime, PEER_NET_ID,
        Utils::AnonymousDeviceId(event.deviceId));
    return status;
}

void DistributedClip::RegisterDelayCallback(const DelayDataCallback &dataCallback,
    const DelayEntryCallback &entryCallback)
{
    std::lock_guard<std::mutex> lock(delayMutex_);
    delayDataCallback_ = std::move(dataCallback);
    delayEntryCallback_ = std::move(entryCallback);
}

int32_t DistributedClip::GetPasteDataEntry(const GlobalEvent &event, uint32_t recordId, const std::string &utdId,
    std::vector<uint8_t> &rawData)
{
    bool isSameAccount = DistributedHardware::DeviceManager::GetInstance().IsSameAccount(event.deviceId);
    PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(isSameAccount, 0, PASTEBOARD_MODULE_SERVICE,
        "invalid account, deviceId:%{public}.5s", event.deviceId.c_str());

    DataQuery query;
    query.KeyPrefix(Utils::GetEntryPrefix(event, recordId, utdId));

    std::unique_lock<decltype(rwMutex_)> write(rwMutex_);
    auto [userId, store] = GetStore(event.user);
    if (store == nullptr) {
        return 0;
    }

    std::vector<Entry> entries;
    store->GetEntries(query, entries);
    GlobalEvent evt = event;
    if (evt.syncTime == 0) {
        std::lock_guard<std::mutex> lock(topEventMutex_);
        evt.syncTime = topEvent_.syncTime;
    }
    if (entries.size() == 0) {
        int32_t ret = DoSync(evt, query, recordId, utdId);
        PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE,
            "sync ret:%{public}d, seqId:%{public}d, deviceId:%{public}.5s, recordId:%{public}u, type=%{public}s",
            ret, event.seqId, event.deviceId.c_str(), recordId, utdId.c_str());
        PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(ret == 0, ret, PASTEBOARD_MODULE_SERVICE,
            "sync failed, ret=%{public}d", ret);

        if (!RemoveDirtyData(event, store)) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "RemoveDirtyData failed");
        }
        entries.clear();
        store->GetEntries(query, entries);
    }

    rawData = Utils::Unmarshal(entries);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "size:%{public}zu, seqId:%{public}d, deviceId:%{public}.5s",
        rawData.size(), event.seqId, event.deviceId.c_str());
    return 0;
}

std::pair<int32_t, std::shared_ptr<Store>> DistributedClip::GetStore(int32_t hintUserId)
{
    auto userId = hintUserId;
    if (userId <= 0) {
        userId = registeredUserId_.load();
    }
    if (userId == Utils::ERROR_USERID) {
        userId = Utils::GetCurrentAccountId();
    }
    if (userId == Utils::ERROR_USERID) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "user id is error");
        return std::make_pair(userId, nullptr);
    }
    std::unique_lock<ffrt::shared_mutex> write(storeInfoMapMutex_);
    auto iter = storeInfoMap_.find(userId);
    if (iter == storeInfoMap_.end()) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "user id not found");
        auto store = InitializeStore(userId);
        return std::make_pair(userId, store);
    }
    Status status = Status::ERROR;
    if (iter->second.status == CLOSED && iter->second.store != nullptr) {
        status = iter->second.store->OpenKvStore(userId);
        if (status != Status::SUCCESS) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "open store error");
            iter->second.status = CLOSED;
            return std::make_pair(userId, nullptr);
        }
        iter->second.status = OPEN;
    }
    return std::make_pair(userId, iter->second.store);
}

void DistributedClip::ChangeStoreStatus(int32_t userId)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "change kv status start, userId=%{public}d", userId);
    std::vector<int32_t> needCloseUsers;
    {
        std::unique_lock<ffrt::shared_mutex> write(storeInfoMapMutex_);
        auto storeInfoIter = storeInfoMap_.find(userId);
        Status status = Status::ERROR;
        if (storeInfoIter != storeInfoMap_.end()) {
            if (storeInfoIter->second.status == CLOSED && storeInfoIter->second.store != nullptr) {
                status = storeInfoIter->second.store->OpenKvStore(userId);
            }
            storeInfoIter->second.status = status == Status::SUCCESS ? OPEN : CLOSED;
        }

        DistributedKvDataManager manager;
        for (auto it = storeInfoMap_.begin(); it != storeInfoMap_.end(); ++it) {
            if (it->first != userId && it->second.status == OPEN) {
                needCloseUsers.push_back(it->first);
            }
        }
    }
    for (auto needCloseUser : needCloseUsers) {
        Close(needCloseUser);
    }
}

void DistributedClip::AddPreSyncMonitor(int32_t userId, const std::string &networkId)
{
    if (preSyncMonitorCallback_) {
        preSyncMonitorCallback_();
    }
    UpdateLastBroadcastTimeForPreSync(userId, networkId);
}

std::shared_ptr<PreSyncInfo> DistributedClip::GetPreSyncInProgressByUser(int32_t userId, bool onlyGain)
{
    std::lock_guard<std::mutex> mapMutex(preSyncMapMutex_);
    auto preSyncMapIter = preSyncMap_.find(userId);
    if (preSyncMapIter != preSyncMap_.end()) {
        if (preSyncMapIter->second) {
            return preSyncMapIter->second;
        } else {
            preSyncMap_.erase(userId);
        }
    }
    if (onlyGain) {
        return nullptr;
    }
    std::shared_ptr<PreSyncInfo> preSyncInfo = std::make_shared<PreSyncInfo>();
    if (!preSyncInfo) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "failed to alloc PreSyncInfo");
        return nullptr;
    }
    preSyncInfo->userId = userId;
    auto result = preSyncMap_.insert(std::make_pair(userId, preSyncInfo));
    if (!result.second) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "failed to insert to preSyncMap_");
        return nullptr;
    }
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "preSyncMap_ insert success, userId = %{public}d", userId);
    return preSyncInfo;
}

void DistributedClip::UpdateLastBroadcastTimeForPreSync(int32_t userId, const std::string &networkId)
{
    std::shared_ptr<PreSyncInfo> preSyncInfo = GetPreSyncInProgressByUser(userId, true);
    if (!preSyncInfo) {
        return;
    }
    uint32_t curTime = static_cast<uint32_t>(Utils::GetBootTimeSeconds());
    std::lock_guard<std::mutex> tmpMutex(preSyncInfo->preSyncMutex);
    if (!(preSyncInfo->preSyncRunning)) {
        return;
    }
    std::shared_ptr<PreSyncRunning> preSyncRunning = preSyncInfo->preSyncRunning;
    preSyncRunning->lastCopySeconds = curTime;
    auto counterMapIter = preSyncRunning->preSyncCounterMap.find(networkId);
    if (counterMapIter == preSyncRunning->preSyncCounterMap.end()) {
        return;
    }
    if (!(counterMapIter->second)) {
        preSyncRunning->preSyncCounterMap.erase(networkId);
        return;
    }
    counterMapIter->second->lastCopySeconds = curTime;
}

void DistributedClip::ClearPreSyncResource()
{
    std::lock_guard<std::mutex> mapMutex(preSyncMapMutex_);
    uint32_t curTime = static_cast<uint32_t>(Utils::GetBootTimeSeconds());
    const uint32_t MAX_PRESYNC_USER_RESOURCE_RETAIN_SECONDS =  12 * 60 * 60; // 12 hour;
    const uint32_t MAX_PRESYNC_NETWORK_RESOURCE_RETAIN_SECONDS = 2 * 60 * 60; // 2 hour;
    std::vector<std::string> keyVec;
    for (auto it = preSyncMap_.begin(); it != preSyncMap_.end(); it++) {
        if (!(it->second)) {
            continue;
        }
        std::lock_guard<std::mutex> preSyncInfoMutex(it->second->preSyncMutex);
        std::shared_ptr<PreSyncRunning> preSyncRunning = it->second->preSyncRunning;
        if (!preSyncRunning) {
            continue;
        }
        if (preSyncRunning->lastCopySeconds > curTime) {
            preSyncRunning->lastCopySeconds = curTime;
        } else if (preSyncRunning->lastCopySeconds + MAX_PRESYNC_USER_RESOURCE_RETAIN_SECONDS <= curTime) {
            PASTEBOARD_HILOGI(
                PASTEBOARD_MODULE_SERVICE, "delete preSyncRunning and user = %{public}d", it->second->userId);
            it->second->preSyncRunning = nullptr;
            continue;
        }
        keyVec.clear();
        std::lock_guard<std::mutex> counterMutex(preSyncRunning->preSyncCounterMutex);
        for (auto &counter : preSyncRunning->preSyncCounterMap) {
            if (!(counter.second)) {
                keyVec.push_back(counter.first);
                continue;
            }
            if (counter.second->lastCopySeconds > curTime) {
                counter.second->lastCopySeconds = curTime;
            } else if (counter.second->lastCopySeconds + MAX_PRESYNC_NETWORK_RESOURCE_RETAIN_SECONDS <= curTime) {
                keyVec.push_back(counter.first);
            }
        }
        for (const auto &key : keyVec) {
            preSyncRunning->preSyncCounterMap.erase(key);
            PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE,
                "delete counter, user = %{public}d, networkId = %{public}.5s",
                it->second->userId, key.c_str());
        }
    }
}

bool DistributedClip::IsPreSyncCountGreaterThreshold(
    std::shared_ptr<PreSyncRunning> preSyncRunning, const std::string &deviceId)
{
    if (!preSyncRunning) {
        return false;
    }
    std::lock_guard<std::mutex> tmpMutex(preSyncRunning->preSyncCounterMutex);
    auto preSyncCounterIter = preSyncRunning->preSyncCounterMap.find(deviceId);
    if (preSyncCounterIter == preSyncRunning->preSyncCounterMap.end()) {
        return false;
    }
    if (!(preSyncCounterIter->second)) {
        preSyncRunning->preSyncCounterMap.erase(deviceId);
        return false;
    }
    if (preSyncCounterIter->second->counter >= MAX_PRESYNC_USE_DEVICE_COUNTER_VALUE) {
        return true;
    }
    return false;
}

void DistributedClip::AddPreSyncCounter(std::shared_ptr<PreSyncRunning> preSyncRunning)
{
    if (!preSyncRunning) {
        return;
    }
    std::lock_guard<std::mutex> tmpMutex(preSyncRunning->preSyncCounterMutex);
    auto preSyncCounterIter = preSyncRunning->preSyncCounterMap.find(preSyncRunning->deviceId);
    if (preSyncCounterIter != preSyncRunning->preSyncCounterMap.end()) {
        if (preSyncCounterIter->second) {
            preSyncCounterIter->second->counter++;
            return;
        } else {
            preSyncRunning->preSyncCounterMap.erase(preSyncRunning->deviceId);
        }
    }
    std::shared_ptr<PreSyncCounter> preSyncCounter = std::make_shared<PreSyncCounter>();
    if (!preSyncCounter) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "failed to alloc PreSyncCounter");
        return;
    }
    preSyncCounter->counter = 1;
    preSyncCounter->lastCopySeconds = static_cast<uint32_t>(Utils::GetBootTimeSeconds());
    auto result = preSyncRunning->preSyncCounterMap.insert(std::make_pair(preSyncRunning->deviceId, preSyncCounter));
    if (!result.second) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "failed to insert to preSyncCounterMap");
    }
}

std::shared_ptr<PreSyncInfo> DistributedClip::CheckAndWaitPreSyncFinish(const GlobalEvent &event)
{
    std::shared_ptr<PreSyncInfo> preSyncInfo = GetPreSyncInProgressByUser(event.user);
    if (!preSyncInfo) {
        return nullptr;
    }
    std::unique_lock<std::mutex> tmpMutex(preSyncInfo->preSyncMutex);
    preSyncInfo->isPasting = true;
    if (!preSyncInfo->preSyncRunning) {
        return preSyncInfo;
    }
    std::shared_ptr<PreSyncRunning> preSyncRunning = preSyncInfo->preSyncRunning;
    if (preSyncRunning->isSyncing && preSyncRunning->seqId == event.seqId &&
        preSyncRunning->deviceId == event.deviceId) {
        PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "wait presync finish");
        if (preSyncRunning->preSyncCV.wait_for(tmpMutex, std::chrono::milliseconds(DATA_SYNC_INTERVAL)) ==
            std::cv_status::timeout) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "CheckAndWaitPreSyncFinish timeout");
        }
    }
    return preSyncInfo;
}

int32_t DistributedClip::DoPreSyncPull(std::shared_ptr<PreSyncRunning> preSyncRunning, const GlobalEvent &event)
{
    if (!preSyncRunning) {
        return static_cast<int32_t>(PasteboardError::INVALID_PARAM_ERROR);
    }
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "DoPreSyncPull enter");
    auto [currUserId, store] = GetStore(event.user);
    if (!store) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "store is null");
        return Status::STORE_NOT_OPEN;
    }
    DataQuery query;
    query.KeyPrefix(Utils::GetDataPrefix(event));
    std::vector<Entry> entries;
    store->GetEntries(query, entries);
    if (entries.size() != 0) {
        PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "current event had synchronization completed");
        return Status::STORE_ALREADY_SUBSCRIBE;
    }

    auto callback =
        std::make_shared<SyncCallback>(event.seqId, DATA_SYNC_INTERVAL, true, event.user, event.deviceId, this);
    if (!callback) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "failed to alloc SyncCallback");
        return static_cast<int32_t>(PasteboardError::MALLOC_FAILED);
    }
    int32_t status = store->Sync({ event.deviceId }, PULL, query, false, callback);
    if (status != SUCCESS) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "sync request failed, status=%{public}d, deviceId=%{public}.5s",
            status, event.deviceId.c_str());
        return status;
    }
    status = allConnect_.PublishServiceState(event.deviceId, ServiceStatus::CONNECT_SUCC);
    if (status != AllConnectErrorCode::SUCCESS) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "publish CONNECT_SUCC failed, deviceId=%{public}.5s,"
            "status=%{public}d", event.deviceId.c_str(), status);
    }
    preSyncRunning->isSyncing = true;
    preSyncRunning->seqId = event.seqId;
    preSyncRunning->deviceId = event.deviceId;
    preSyncRunning->syncCallback = callback;
    preSyncRunning->startSyncTime = static_cast<uint64_t>(Utils::GetBootTimeMs());
    AddPreSyncCounter(preSyncRunning);
    return ERR_OK;
}

bool DistributedClip::IsContainUri(const GlobalEvent &evt)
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

void DistributedClip::CheckPreSyncInfoAndDoPreSync(int32_t userId, const GlobalEvent &curTopEvent, bool &isNeedP2p)
{
    std::shared_ptr<PreSyncInfo> preSyncInfo = GetPreSyncInProgressByUser(userId);
    if (!preSyncInfo) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "GetPreSyncInProgressByUser failed");
        return;
    }
    std::lock_guard<std::mutex> tmpMutex(preSyncInfo->preSyncMutex);
    if (preSyncInfo->isPasting) {
        return;
    }
    std::shared_ptr<PreSyncRunning> preSyncRunning = preSyncInfo->preSyncRunning;
    if (!preSyncRunning) {
        preSyncRunning = std::make_shared<PreSyncRunning>();
        if (!preSyncRunning) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "alloc PreSyncRunning failed");
            return;
        }
        preSyncRunning->lastCopySeconds = static_cast<uint32_t>(Utils::GetBootTimeSeconds());
        preSyncInfo->preSyncRunning = preSyncRunning;
    }
    if (IsPreSyncCountGreaterThreshold(preSyncRunning, curTopEvent.deviceId)) {
        PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "pre-synchronization times greater than the threshold");
        return;
    }

    if (preSyncRunning->isSyncing && userId == curTopEvent.user &&
        preSyncRunning->deviceId == curTopEvent.deviceId && preSyncRunning->seqId == curTopEvent.seqId) {
        return;
    }
    if (DoPreSyncPull(preSyncRunning, curTopEvent) != ERR_OK) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "DoPreSyncPull failed");
        return;
    }
    if (IsContainUri(curTopEvent)) {
        isNeedP2p = true;
    }
}

void DistributedClip::PreSyncTopEvent(int32_t userId)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "PreSyncTopEvent enter");
    if (userId <= 0) {
        userId = registeredUserId_.load();
        PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE,
            "PreSyncTopEvent: fallback to registeredUserId=%{public}d", userId);
    }
    GlobalEvent curTopEvent = GetTopEvent();
    auto currTime = static_cast<uint64_t>(Utils::GetBootTimeMs());
    if (curTopEvent.expiration == 0 || curTopEvent.deviceId.empty() || currTime >= curTopEvent.expiration) {
        PASTEBOARD_HILOGD(PASTEBOARD_MODULE_SERVICE, "top event is invalid");
        return;
    }
    if (curTopEvent.deviceId == DMAdapter::GetInstance().GetLocalNetworkId()) {
        PASTEBOARD_HILOGD(PASTEBOARD_MODULE_SERVICE, "Local replication events do not need to be updated");
        return;
    }
    if (curTopEvent.user != userId) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE,
            "User space mismatch, curTopEvent.user = %{public}d, userId = %{public}d", curTopEvent.user, userId);
        return;
    }
    if (ClipPara::GetInstance().GetPullEvent()) {
        PASTEBOARD_HILOGD(PASTEBOARD_MODULE_SERVICE, "Remote events have been synchronized");
        return;
    }
    bool isNeedP2p = false;
    CheckPreSyncInfoAndDoPreSync(userId, curTopEvent, isNeedP2p);
    if (isNeedP2p) {
        PreP2pEstablishCallback(curTopEvent.deviceId);
    }
}

bool DistributedClip::NeedSyncTopEvent()
{
    GlobalEvent curTopEvent = GetTopEvent();
    if (curTopEvent.isDelay) {
        PASTEBOARD_HILOGD(PASTEBOARD_MODULE_SERVICE, "Delay do not need presync");
        return false;
    }
    if (curTopEvent.expiration == 0 || curTopEvent.deviceId.empty()) {
        PASTEBOARD_HILOGD(PASTEBOARD_MODULE_SERVICE, "top event is invalid");
        return false;
    }
    if (curTopEvent.deviceId == DMAdapter::GetInstance().GetLocalNetworkId()) {
        PASTEBOARD_HILOGD(PASTEBOARD_MODULE_SERVICE, "Local replication events do not need to be updated");
        return false;
    }
    if (ClipPara::GetInstance().GetPullEvent()) {
        PASTEBOARD_HILOGD(PASTEBOARD_MODULE_SERVICE, "Remote events have been synchronized");
        return false;
    }
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "Need sync top event");
    return true;
}

void DistributedClip::ProcessPreSyncFinish(std::shared_ptr<PreSyncFinishInfo> finishInfo)
{
    PASTEBOARD_CHECK_AND_RETURN_LOGE(finishInfo != nullptr, PASTEBOARD_MODULE_SERVICE, "finishInfo is null");
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "ProcessPreSyncFinish enter");
    std::shared_ptr<PreSyncInfo> preSyncInfo = GetPreSyncInProgressByUser(finishInfo->userId, true);
    if (!preSyncInfo) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "GetPreSyncInProgressByUser failed");
        return;
    }
    std::lock_guard<std::mutex> tmpMutex(preSyncInfo->preSyncMutex);
    std::shared_ptr<PreSyncRunning> preSyncRunning = preSyncInfo->preSyncRunning;
    if (!preSyncRunning) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "preSyncRunning is null");
        return;
    }
    if (!preSyncRunning->isSyncing) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE,
            "presync error: currentPreSynInfo[userId = %{public}d, deviceId=%{public}.5s, seqId=%{public}d], "
            "finishPreSyncInfo[userId = %{public}d, deviceId=%{public}.5s, seqId=%{public}d]",
            preSyncInfo->userId, preSyncRunning->deviceId.c_str(), preSyncRunning->seqId,
            finishInfo->userId, finishInfo->deviceId.c_str(), finishInfo->seqId);
        return;
    }
    if (preSyncInfo->userId == finishInfo->userId && preSyncRunning->seqId == finishInfo->seqId &&
        preSyncRunning->deviceId == finishInfo->deviceId) {
        preSyncRunning->isSyncing = false;
        {
            std::lock_guard<std::mutex> lock(topEventMutex_);
            if (topEvent_.user == finishInfo->userId && topEvent_.seqId == finishInfo->seqId &&
                topEvent_.deviceId == finishInfo->deviceId) {
                uint64_t preSyncEndTime = static_cast<uint64_t>(Utils::GetBootTimeMs());
                uint64_t intervalTime = 0;
                if (preSyncEndTime > preSyncRunning->startSyncTime) {
                    intervalTime = preSyncEndTime - preSyncRunning->startSyncTime;
                }
                topEvent_.syncTime = static_cast<int32_t>(intervalTime);
                ClipPara::GetInstance().SetPullEvent(true);
                ClearKvStoreSyncData(topEvent_);
            }
        }
        preSyncRunning->preSyncCV.notify_all();
    } else {
        PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE,
            "restart presync: currentPreSynInfo[userId = %{public}d, deviceId=%{public}.5s, seqId=%{public}d], "
            "finishPreSyncInfo[userId = %{public}d, deviceId=%{public}.5s, seqId=%{public}d]",
            preSyncInfo->userId, preSyncRunning->deviceId.c_str(), preSyncRunning->seqId,
            finishInfo->userId, finishInfo->deviceId.c_str(), finishInfo->seqId);
    }
}

void DistributedClip::PreSyncFinish(std::shared_ptr<PreSyncFinishInfo> finishInfo)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "PreSyncFinish enter");
    PASTEBOARD_CHECK_AND_RETURN_LOGE(finishInfo != nullptr, PASTEBOARD_MODULE_SERVICE, "finishInfo is null");
    auto status = allConnect_.PublishServiceState(finishInfo->deviceId, ServiceStatus::IDLE);
    if (status != AllConnectErrorCode::SUCCESS) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "publish IDLE failed, deviceId=%{public}.5s,"
            "status=%{public}d", finishInfo->deviceId.c_str(), status);
    }
    ProcessPreSyncFinish(finishInfo);
}

void DistributedClip::ClearKvStoreSyncData(const GlobalEvent &event)
{
    auto [currUserId, store] = GetStore(event.user);
    if (store == nullptr) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "store is null");
        return;
    }
    if (!RemoveDirtyData(event, store)) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "RemoveDirtyData failed");
    }
}

void DistributedClip::ClearPreSyncCounter(const std::string &networkId, int32_t userId)
{
    std::shared_ptr<PreSyncInfo> preSyncInfo = GetPreSyncInProgressByUser(userId, true);
    if (!preSyncInfo) {
        return;
    }
    std::shared_ptr<PreSyncRunning> preSyncRunning = nullptr;
    {
        std::lock_guard<std::mutex> tmpMutex(preSyncInfo->preSyncMutex);
        preSyncRunning = preSyncInfo->preSyncRunning;
    }
    if (!preSyncRunning) {
        return;
    }
    std::lock_guard<std::mutex> counterMutex(preSyncRunning->preSyncCounterMutex);
    auto mapIter = preSyncRunning->preSyncCounterMap.find(networkId);
    if (mapIter == preSyncRunning->preSyncCounterMap.end()) {
        return;
    }
    if (mapIter->second) {
        mapIter->second->counter = 0;
    } else {
        preSyncRunning->preSyncCounterMap.erase(networkId);
    }
}

void DistributedClip::RegisterPreSyncCallback(const PreSyncCallback &callback)
{
    preSyncCallback_ = std::move(callback);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "RegisterPreSyncCallback");
}

void DistributedClip::RegisterPreSyncMonitorCallback(const PreSyncMonitorCallback &callback)
{
    preSyncMonitorCallback_ = std::move(callback);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "RegisterPreSyncMonitorCallback");
}

void DistributedClip::SendPreSyncEvent(int32_t userId)
{
    if (preSyncHandler_) {
        preSyncHandler_->SendPreSyncTask(userId);
    }
}

void DistributedClip::SetMaxLocalCapacity(int64_t maxLocalCapacity)
{
    maxLocalCapacity_.store(maxLocalCapacity);
}

void DistributedClip::SendPreSyncFinishEvent(int32_t userId, int32_t seqId, const std::string &deviceId)
{
    std::shared_ptr<PreSyncFinishInfo> finishInfo = std::make_shared<PreSyncFinishInfo>(seqId, userId, deviceId);
    if (preSyncHandler_ && finishInfo) {
        preSyncHandler_->SendPreSyncFinishEvent(finishInfo);
    }
}

void DistributedClip::PreP2pEstablishCallback(const std::string &networkId)
{
    if (preSyncCallback_) {
        preSyncCallback_(networkId, this);
    }
}

PreSyncHandler::~PreSyncHandler()
{
    distributedClip_ = nullptr;
}

void PreSyncHandler::Init(DistributedClip *distributedClip)
{
    auto eventLoop = AppExecFwk::EventRunner::Create("PreSyncHandler");
    if (!eventLoop) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "failed to create EventRunner.");
        return;
    }
    SetEventRunner(eventLoop);
    distributedClip_ = distributedClip;
    SendEvent(MSG_RESOURCE_CLEAN_EVENT, CLEAN_DELAY_MILLISECONDS);
}

void PreSyncHandler::ProcessEvent(const AppExecFwk::InnerEvent::Pointer &event)
{
    if (!event) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "PreSyncHandler: event is null.");
        return;
    }
    uint32_t eventId = event->GetInnerEventId();
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "PreSyncHandler handle event id: %{public}u.", eventId);
    if (eventId == MSG_START_PRESYNC_EVENT) {
        int32_t userId = event->GetParam();
        RemoveEvent(MSG_START_PRESYNC_EVENT);
        if (distributedClip_) {
            distributedClip_->PreSyncTopEvent(userId);
        }
    } else if (eventId == MSG_FINISH_PRESYNC_EVENT) {
        std::shared_ptr<PreSyncFinishInfo> finishInfo = event->GetSharedObject<PreSyncFinishInfo>();
        if (distributedClip_ && finishInfo) {
            distributedClip_->PreSyncFinish(finishInfo);
        }
    } else if (eventId == MSG_RESOURCE_CLEAN_EVENT) {
        if (distributedClip_) {
            distributedClip_->ClearPreSyncResource();
        }
        SendEvent(MSG_RESOURCE_CLEAN_EVENT, CLEAN_DELAY_MILLISECONDS);
    }
}

void PreSyncHandler::SendPreSyncTask(int32_t userId)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SendPreSyncTask enter");
    SendEvent(MSG_START_PRESYNC_EVENT, userId, 0);
}

void PreSyncHandler::SendPreSyncFinishEvent(std::shared_ptr<PreSyncFinishInfo> finishInfo)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SendPreSyncFinishEvent enter");
    SendEvent(MSG_FINISH_PRESYNC_EVENT, finishInfo);
}

bool DistributedClip::SaveExtMimeTypes(const GlobalEvent &event, const uint8_t *exData, uint32_t exDataLen)
{
    if (exData == nullptr) {
        return false;
    }
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "enter, exDataLen=%{public}u", exDataLen);
    std::lock_guard<std::mutex> lock(extDataLock_);
    std::vector<uint8_t> mimeTyps(exData, exData + exDataLen);
    extMimeTypes_ = std::make_unique<std::pair<GlobalEvent, std::vector<uint8_t>>>(std::make_pair(event, mimeTyps));
    return true;
}

bool DistributedClip::SaveExtPasteData(const GlobalEvent &event, const uint8_t *exData, uint32_t exDataLen)
{
    if (exData == nullptr) {
        return false;
    }
    std::lock_guard<std::mutex> lock(extDataLock_);
    ExtData extData;
    extData.event_ = event;
    extData.event_.frameNum = 1;
    extData.data_ = std::vector<uint8_t>(exData, exData + exDataLen);
    extData_ = std::make_unique<ExtData>(extData);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "save ext data success, len: %{public}zu",
        extData_->data_.size());
    return true;
}

bool DistributedClip::SaveExtData(const GlobalEvent &event, const uint8_t *exData, uint32_t exDataLen)
{
    if (exDataLen > EVENT_DATA_MAX_LENGTH) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "exDataLen exceeded limitation");
        return false;
    }
    if (exData == nullptr || exDataLen == 0) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "exData is empty, exDataLen=%{public}u", exDataLen);
        std::lock_guard<std::mutex> lock(extDataLock_);
        extData_ = nullptr;
        extMimeTypes_ = nullptr;
        return false;
    }
    if (event.version != InfoType::DEFAULT) {
        return SaveExtMimeTypes(event, exData, exDataLen);
    }
    return SaveExtPasteData(event, exData, exDataLen);
}

bool DistributedClip::GetExtPasteData(const GlobalEvent &event, std::vector<uint8_t> &data, int32_t &syncTime)
{
    std::lock_guard<std::mutex> lock(extDataLock_);
    if (extData_ == nullptr || !(extData_->event_ == event) || event.isDelay) {
        return false;
    }

    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "get ext data, len=%{public}zu,"
        " seqId=%{public}hu, deviceId=%{public}.5s",
        extData_->data_.size(), event.seqId, event.deviceId.c_str());
    data = extData_->data_;
    syncTime = 1;
    return true;
}


int32_t DistributedClip::GetMimeTypes(std::vector<uint8_t> &mimeTypes, const GlobalEvent &event)
{
    std::lock_guard<std::mutex> lock(extDataLock_);
    if (extMimeTypes_ == nullptr || !(extMimeTypes_->first == event)) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "get failed, data is nullptr:%{public}d",
            extMimeTypes_ == nullptr);
        return static_cast<int32_t>(PasteboardError::NO_DATA_ERROR);
    }
    mimeTypes = extMimeTypes_->second;
    return static_cast<int32_t>(PasteboardError::E_OK);
}

void DistributedClip::ClearExtData()
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "enter");
    std::lock_guard<std::mutex> lock(extDataLock_);
    extData_ = nullptr;
    extMimeTypes_ = nullptr;
}

} // namespace OHOS::MiscServices
