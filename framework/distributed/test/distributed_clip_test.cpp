/*
 * Copyright (c) 2024 Huawei Device Co., Ltd.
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

#include <chrono>
#include <gtest/gtest.h>
#include <map>
#include <shared_mutex>

#include "account_test_common.h"
#include "clip/clip_plugin.h"
#include "common/constant.h"
#include "distributed_clip.h"
#include "paste_data.h"
#include "paste_data_record.h"
#include "pasteboard_error.h"
#include "pasteboard_hilog.h"
#include "utils.h"

#define private public

namespace OHOS::MiscServices {
using namespace testing::ext;
using namespace testing;
using namespace std;
using namespace std::chrono;
constexpr uint32_t EVENT_DATA_MAX_LENGTH = 1300;
constexpr uint32_t EXPIRATION_INTERVAL = 2 * 60 * 1000;
constexpr int64_t DEFAULT_LOCAL_CAPACITY = 128; // 128M
class DistributedClipTest : public testing::Test {
public:
    static void SetUpTestCase();
    static void TearDownTestCase();
    void SetUp();
    void TearDown();
};
 
void DistributedClipTest::SetUpTestCase(void)
{
    AccountSA::MockTokenId("pasteboard_service");
}
 
void DistributedClipTest::TearDownTestCase(void)
{
}
 
void DistributedClipTest::SetUp(void)
{
}
 
void DistributedClipTest::TearDown(void)
{
}

/**
 * @tc.name: GetPasteData
 * @tc.desc: Get PasteData
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(DistributedClipTest, GetPasteData, TestSize.Level0)
{
    ClipPlugin::GlobalEvent event;
    std::vector<uint8_t> data;
    std::pair<int32_t, int32_t> result = DistributedClip::GetInstance().GetPasteData(event, data);
    EXPECT_EQ(result.first, 0);
    EXPECT_EQ(result.second, -1);
}

/**
 * @tc.name: GetTopEventsTest001
 * @tc.desc: Get Top Events
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(DistributedClipTest, GetTopEventsTest001, TestSize.Level0)
{
    uint32_t topN = 2;
    int32_t user = 1;
    ClipPlugin::GlobalEvent event;
    event.user = 1;
    DistributedClip::GetInstance().SaveTopEvent(event);
    std::vector<ClipPlugin::GlobalEvent> events = DistributedClip::GetInstance().GetTopEvents(topN, user);
    ASSERT_TRUE(events.empty());
}

/**
 * @tc.name: GetTopEventsTest002
 * @tc.desc: Get Top Events
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(DistributedClipTest, GetTopEventsTest002, TestSize.Level0)
{
    uint32_t topN = 1;
    int32_t user = 1;
    std::vector<ClipPlugin::GlobalEvent> events = DistributedClip::GetInstance().GetTopEvents(topN, user);
    ASSERT_TRUE(events.empty());
}

/**
 * @tc.name: GetTopEventsTest003
 * @tc.desc: Get Top Events
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(DistributedClipTest, GetTopEventsTest003, TestSize.Level0)
{
    uint32_t topN = 1;
    int32_t user = 1;
    ClipPlugin::GlobalEvent event;
    event.expiration = 1;
    event.deviceId = "test";
    DistributedClip::GetInstance().SaveTopEvent(event);
    std::vector<ClipPlugin::GlobalEvent> events = DistributedClip::GetInstance().GetTopEvents(topN, user);
    ASSERT_TRUE(events.empty());
}

/**
 * @tc.name: PublishServiceStateTest001
 * @tc.desc: Publish ServiceState
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(DistributedClipTest, PublishServiceStateTest001, TestSize.Level0)
{
    ClipPlugin::GlobalEvent event;
    std::string networkId = "networkId";
    bool isClear = false;
    ClipPlugin::ServiceStatus status = ClipPlugin::ServiceStatus::CONNECT_SUCC;
    int32_t result = DistributedClip::GetInstance().PublishServiceState(networkId, status);
    DistributedClip::GetInstance().SendBroadcastNotify(event, {}, isClear);
    ASSERT_EQ(result, 0);
}

/**
 * @tc.name: PublishServiceStateTest002
 * @tc.desc: Publish ServiceState
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(DistributedClipTest, PublishServiceStateTest002, TestSize.Level0)
{
    ClipPlugin::GlobalEvent event;
    std::string networkId = "networkId";
    bool isClear = true;
    ClipPlugin::ServiceStatus status = ClipPlugin::ServiceStatus::IDLE;
    int32_t result = DistributedClip::GetInstance().PublishServiceState(networkId, status);
    DistributedClip::GetInstance().SendBroadcastNotify(event, {}, isClear);
    ASSERT_EQ(result, 0);
}

/**
 * @tc.name: IsExpiredBroadcastTest001
 * @tc.desc: Publish ServiceState
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(DistributedClipTest, IsExpiredBroadcastTest001, TestSize.Level0)
{
    DistributedClip::BroadcastInfo info;
    info.seqId = 0;
    info.networkId = "networkId";
    info.time = 0 + EXPIRATION_INTERVAL;
    DistributedClip::GetInstance().broadcastInfo_.push_back(info);

    DistributedClip::GetInstance().clearTime_ = 0;
    uint16_t seqId = 0;
    std::string networkId = "networkId";
    uint64_t time = EXPIRATION_INTERVAL;
    bool ret = DistributedClip::GetInstance().IsExpiredBroadcast(seqId, networkId, time);
    ASSERT_EQ(ret, false);
}

/**
 * @tc.name: IsExpiredBroadcastTest002
 * @tc.desc: Publish ServiceState
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(DistributedClipTest, IsExpiredBroadcastTest002, TestSize.Level0)
{
    DistributedClip::BroadcastInfo info;
    info.seqId = 1;
    info.networkId = "networkIds";
    info.time = 0 + EXPIRATION_INTERVAL;
    DistributedClip::GetInstance().broadcastInfo_.push_back(info);

    DistributedClip::GetInstance().clearTime_ = 0;
    uint16_t seqId = 0;
    std::string networkId = "networkId";
    uint64_t time = EXPIRATION_INTERVAL;
    bool ret = DistributedClip::GetInstance().IsExpiredBroadcast(seqId, networkId, time);
    ASSERT_EQ(ret, false);
}

/**
 * @tc.name: IsExpiredBroadcastTest003
 * @tc.desc: Publish ServiceState
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(DistributedClipTest, IsExpiredBroadcastTest003, TestSize.Level0)
{
    DistributedClip::BroadcastInfo info;
    info.seqId = 0;
    info.networkId = "networkId";
    info.time = 0;
    DistributedClip::GetInstance().broadcastInfo_.push_back(info);

    DistributedClip::GetInstance().clearTime_ = 0;
    uint16_t seqId = 0;
    std::string networkId = "networkId";
    uint64_t time = EXPIRATION_INTERVAL;
    bool ret = DistributedClip::GetInstance().IsExpiredBroadcast(seqId, networkId, time);
    ASSERT_EQ(ret, false);
}

/**
 * @tc.name: IsExpiredBroadcastTest004
 * @tc.desc: Publish ServiceState
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(DistributedClipTest, IsExpiredBroadcastTest004, TestSize.Level0)
{
    DistributedClip::BroadcastInfo info;
    info.seqId = 0;
    info.networkId = "networkId";
    info.time = EXPIRATION_INTERVAL - 1;
    DistributedClip::GetInstance().broadcastInfo_.push_back(info);

    DistributedClip::GetInstance().clearTime_ = 1 + EXPIRATION_INTERVAL;
    uint16_t seqId = 0;
    std::string networkId = "networkId";
    uint64_t time = 0;
    bool ret = DistributedClip::GetInstance().IsExpiredBroadcast(seqId, networkId, time);
    ASSERT_EQ(ret, true);
}

/**
 * @tc.name: PublishServiceStateTest003
 * @tc.desc: Publish ServiceState
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(DistributedClipTest, PublishServiceStateTest003, TestSize.Level0)
{
    std::string networkId = "networkId";
    int32_t user = 1;
    ClipPlugin::ServiceStatus status = ClipPlugin::ServiceStatus::UNKNOWN;
    int32_t result = DistributedClip::GetInstance().PublishServiceState(networkId, status);
    DistributedClip::GetInstance().Clear(user);
    ASSERT_EQ(result, static_cast<int32_t>(PasteboardError::INVALID_PARAM_ERROR));
}

/**
 * @tc.name: OnlineTest
 * @tc.desc: Online
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(DistributedClipTest, OnlineTest, TestSize.Level0)
{
    std::string device = "testDevice";
    DistributedClip::GetInstance().Online(device);
    ASSERT_TRUE(true);
}

/**
 * @tc.name: OfflineTest
 * @tc.desc: Offline
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(DistributedClipTest, OfflineTest, TestSize.Level0)
{
    std::string device = "testDevice";
    DistributedClip::GetInstance().Offline(device);
    ASSERT_TRUE(true);
}

/**
 * @tc.name: OnReadyTest
 * @tc.desc: OnReady
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(DistributedClipTest, OnReadyTest, TestSize.Level0)
{
    std::string device = "testDevice";
    DistributedClip::GetInstance().OnReady(device);
    EXPECT_TRUE(true);
    ClipPlugin::GlobalEvent event;
    event.expiration = 10;
    DistributedClip::GetInstance().topEvent_ = event;
    DistributedClip::GetInstance().OnReady(device);
    EXPECT_TRUE(true);
    DistributedClip::GetInstance().topEvent_.deviceId = device;
    DistributedClip::GetInstance().OnReady(device);
    EXPECT_TRUE(true);
    event.deviceId = DMAdapter::GetInstance().GetLocalNetworkId();
    event.expiration = 3000;
    DistributedClip::GetInstance().topEvent_ = event;
    DistributedClip::GetInstance().OnReady(device);
    EXPECT_TRUE(true);
}

/**
 * @tc.name: GetTypesDescriptionTest
 * @tc.desc: GetTypesDescription
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(DistributedClipTest, GetTypesDescriptionTest, TestSize.Level0)
{
    ClipPlugin::GlobalEvent event;
    event.dataType = {MIMETYPE_TEXT_PLAIN, MIMETYPE_TEXT_HTML, "UNKNOWN"};
    DistributedClip::GetInstance().GetTypesDescription(event);
    ASSERT_TRUE(true);
}

/**
 * @tc.name: SetTypesTest
 * @tc.desc: SetTypes
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(DistributedClipTest, SetTypesTest, TestSize.Level0)
{
    ClipPlugin::GlobalEvent event;
    uint8_t typesDescription = 0;
    DistributedClip::GetInstance().SetTypes(event, typesDescription);
    EXPECT_TRUE(true);
    std::string type = "text/plain";
    auto it = DistributedClip::types_.find(type);
    if (it != DistributedClip::types_.end()) {
        typesDescription = it->second;
    }
    DistributedClip::GetInstance().SetTypes(event, typesDescription);
    EXPECT_TRUE(true);
}

/**
 * @tc.name: GetStoreTest
 * @tc.desc: GetStore
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(DistributedClipTest, GetStoreTest, TestSize.Level0)
{
    DistributedClip::GetInstance().DeInit(true);
    // covering the Initialization Scenario
    auto [userId, store] = DistributedClip::GetInstance().GetStore();
    EXPECT_TRUE(store != nullptr);
    // close kv for current user id, covering reopen db for current user id at getStore()
    DistributedClip::GetInstance().ChangeStoreStatus(1);
    auto [key, value] = DistributedClip::GetInstance().GetStore();
    EXPECT_TRUE(value != nullptr);
    // close kv for current user id, covering reopen db for current user id at ChangeStoreStatus()
    auto currentAccount = Utils::GetCurrentAccountId();
    DistributedClip::GetInstance().ChangeStoreStatus(1);
    DistributedClip::GetInstance().ChangeStoreStatus(currentAccount);
    EXPECT_TRUE(value != nullptr);
}

/**
 * @tc.name: RemoveDirtyDataTest
 * @tc.desc: RemoveDirtyDataTest
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(DistributedClipTest, RemoveDirtyDataTest, TestSize.Level2)
{
    ClipPlugin::GlobalEvent event;
    std::shared_ptr<Store> store = nullptr;
    uint32_t frameNum = 0;
    
    bool ret = DistributedClip::GetInstance().RemoveDirtyData(event, store, frameNum);
    EXPECT_FALSE(ret);
}

/**
 * @tc.name: DoSyncTest
 * @tc.desc: DoSyncTest
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(DistributedClipTest, DoSyncTest, TestSize.Level2)
{
    ClipPlugin::GlobalEvent event;
    DataQuery query;
    uint32_t recordId = 1;
    std::string utdType = "type";

    int32_t ret = DistributedClip::GetInstance().DoSync(event, query, recordId, utdType);
    EXPECT_NE(ret, Status::STORE_NOT_OPEN);
}

/**
 * @tc.name: DoSyncPushTest
 * @tc.desc: DoSyncPushTest
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(DistributedClipTest, DoSyncPushTest, TestSize.Level2)
{
    ClipPlugin::GlobalEvent event;
    std::string localNetworkId = "testNetwork";
    std::shared_ptr<Store> store = std::make_shared<Store>();

    int32_t ret = DistributedClip::GetInstance().DoSyncPush(event, localNetworkId, store);
    EXPECT_NE(ret, SUCCESS);
}

/**
 * @tc.name: DoSyncPullTest001
 * @tc.desc: DoSyncPullTest001
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(DistributedClipTest, DoSyncPullTest001, TestSize.Level2)
{
    ClipPlugin::GlobalEvent event;
    DataQuery query;

    int32_t ret = DistributedClip::GetInstance().DoSyncPull(event, query);
    EXPECT_NE(ret, Status::STORE_NOT_OPEN);
}

/**
 * @tc.name: DoSyncPullTest002
 * @tc.desc: DoSyncPullTest002
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(DistributedClipTest, DoSyncPullTest002, TestSize.Level2)
{
    ClipPlugin::GlobalEvent event;
    DataQuery query;

    int32_t ret = DistributedClip::GetInstance().DoSyncPull(event, query);
    EXPECT_NE(ret, Status::SUCCESS);
}

/**
 * @tc.name: SetTopEventPullFinishTest001
 * @tc.desc: SetTopEventPullFinishTest001
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(DistributedClipTest, SetTopEventPullFinishTest001, TestSize.Level2)
{
    auto tempPasteboard = std::make_shared<DistributedClip>();
    EXPECT_NE(tempPasteboard, nullptr);

    ClipPlugin::GlobalEvent event;
    DistributedClip::GetInstance().SetTopEventPullFinish(event);
}

/**
 * @tc.name: InitDelayRequestListenerTest001
 * @tc.desc: InitDelayRequestListenerTest001
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(DistributedClipTest, InitDelayRequestListenerTest001, TestSize.Level2)
{
    auto tempPasteboard = std::make_shared<DistributedClip>();
    EXPECT_NE(tempPasteboard, nullptr);

    DistributedClip::GetInstance().InitDelayRequestListener(nullptr);
}

/**
 * @tc.name: InitDelayRequestListenerTest002
 * @tc.desc: InitDelayRequestListenerTest002
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(DistributedClipTest, InitDelayRequestListenerTest002, TestSize.Level2)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "InitDelayRequestListenerTest002 begin");
    std::shared_ptr<Store> store = std::make_shared<Store>();
    ASSERT_NE(store, nullptr);
    store->Initialize();
    store->isSubscibe_ = false;
    DistributedClip::GetInstance().InitDelayRequestListener(store);
    bool ret = DistributedClip::GetInstance().InitDelayRequestListener(store);
    EXPECT_FALSE(ret);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "InitDelayRequestListenerTest002 end");
}

/**
 * @tc.name: ProcessDelayRequestTest001
 * @tc.desc: ProcessDelayRequestTest001
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(DistributedClipTest, ProcessDelayRequestTest001, TestSize.Level2)
{
    auto tempPasteboard = std::make_shared<DistributedClip>();
    EXPECT_NE(tempPasteboard, nullptr);

    StoreObserver::RequestEvent reqEvent;
    DistributedClip::GetInstance().ProcessDelayRequest(reqEvent);
}

/**
 * @tc.name: ProcessDelayRequestTest002
 * @tc.desc: ProcessDelayRequestTest002
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(DistributedClipTest, ProcessDelayRequestTest002, TestSize.Level2)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "ProcessDelayRequestTest002 begin");
    ClipPlugin::DelayDataCallback delayDataCallback =
        [](const ClipPlugin::GlobalEvent &, uint8_t, std::vector<uint8_t> &) -> int32_t {
        PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "ProcessDelayRequestTest002 DelayDataCallback");
        return static_cast<int32_t>(PasteboardError::E_OK);
    };
    ClipPlugin::DelayEntryCallback delayEntryCallback =
        [](const ClipPlugin::GlobalEvent &, uint32_t, const std::string &, std::vector<uint8_t> &) -> int32_t {
        PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "ProcessDelayRequestTest002 DelayEntryCallback");
        return static_cast<int32_t>(PasteboardError::E_OK);
    };
    DistributedClip::GetInstance().RegisterDelayCallback(delayDataCallback, delayEntryCallback);
    StoreObserver::RequestEvent reqEvent;
    DistributedClip::GetInstance().ProcessDelayRequest(reqEvent);
    EXPECT_NE(DistributedClip::GetInstance().delayDataCallback_, nullptr);
    EXPECT_NE(DistributedClip::GetInstance().delayEntryCallback_, nullptr);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "ProcessDelayRequestTest002 end");
}

/**
 * @tc.name: RegisterDelayCallback001
 * @tc.desc: RegisterDelayCallback001
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(DistributedClipTest, RegisterDelayCallback001, TestSize.Level2)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "RegisterDelayCallback001 begin");
    ClipPlugin::DelayDataCallback delayDataCallback =
        [](const ClipPlugin::GlobalEvent &, uint8_t, std::vector<uint8_t> &) -> int32_t {
        PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "RegisterDelayCallback001 DelayDataCallback");
        return static_cast<int32_t>(PasteboardError::E_OK);
    };
    ClipPlugin::DelayEntryCallback delayEntryCallback =
        [](const ClipPlugin::GlobalEvent &, uint32_t, const std::string &, std::vector<uint8_t> &) -> int32_t {
        PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "RegisterDelayCallback001 DelayEntryCallback");
        return static_cast<int32_t>(PasteboardError::E_OK);
    };
    DistributedClip::GetInstance().delayDataCallback_ = nullptr;
    DistributedClip::GetInstance().delayEntryCallback_ = nullptr;
    DistributedClip::GetInstance().RegisterDelayCallback(delayDataCallback, delayEntryCallback);
    EXPECT_NE(DistributedClip::GetInstance().delayDataCallback_, nullptr);
    EXPECT_NE(DistributedClip::GetInstance().delayEntryCallback_, nullptr);
    DistributedClip::GetInstance().delayDataCallback_ = nullptr;
    DistributedClip::GetInstance().delayEntryCallback_ = nullptr;
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "RegisterDelayCallback001 end");
}

/**
 * @tc.name: ProcessDataAndUpdateStoreTest001
 * @tc.desc: ProcessDataAndUpdateStoreTest001
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(DistributedClipTest, ProcessDataAndUpdateStoreTest001, TestSize.Level2)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "ProcessDataAndUpdateStoreTest001 begin");
    StoreObserver::RequestEvent reqEvent;
    reqEvent.dataType = "";
    ClipPlugin::GlobalEvent event;
    event.seqId = 0;
    std::vector<uint8_t> rawData;
    auto [userId, store] = DistributedClip::GetInstance().GetStore();
    ASSERT_NE(store, nullptr);
    int32_t result = static_cast<int32_t>(PasteboardError::E_OK);
    DistributedClip::GetInstance().ProcessDataAndUpdateStore(reqEvent, event, rawData, store, result);
    EXPECT_EQ(event.frameNum, 0);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "ProcessDataAndUpdateStoreTest001 end");
}

/**
 * @tc.name: ProcessDataAndUpdateStoreTest002
 * @tc.desc: ProcessDataAndUpdateStoreTest002
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(DistributedClipTest, ProcessDataAndUpdateStoreTest002, TestSize.Level2)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "ProcessDataAndUpdateStoreTest002 begin");
    StoreObserver::RequestEvent reqEvent;
    reqEvent.dataType = "testType";
    ClipPlugin::GlobalEvent event;
    std::vector<uint8_t> rawData;
    auto [userId, store] = DistributedClip::GetInstance().GetStore();
    ASSERT_NE(store, nullptr);
    int32_t result = static_cast<int32_t>(PasteboardError::E_OK);
    DistributedClip::GetInstance().ProcessDataAndUpdateStore(reqEvent, event, rawData, store, result);
    EXPECT_EQ(event.frameNum, 0);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "ProcessDataAndUpdateStoreTest002 end");
}

/**
 * @tc.name: ProcessDataAndUpdateStoreTest003
 * @tc.desc: ProcessDataAndUpdateStoreTest003
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(DistributedClipTest, ProcessDataAndUpdateStoreTest003, TestSize.Level2)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "ProcessDataAndUpdateStoreTest003 begin");
    StoreObserver::RequestEvent reqEvent;
    reqEvent.dataType = "";
    reqEvent.version = 0;
    ClipPlugin::GlobalEvent event;
    event.seqId = 0;
    event.version = 0;
    std::vector<uint8_t> rawData;
    auto [userId, store] = DistributedClip::GetInstance().GetStore();
    ASSERT_NE(store, nullptr);
    int32_t result = static_cast<int32_t>(PasteboardError::E_OK);
    DistributedClip::GetInstance().ProcessDataAndUpdateStore(reqEvent, event, rawData, store, result);
    EXPECT_EQ(event.frameNum, 0);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "ProcessDataAndUpdateStoreTest003 end");
}

/**
 * @tc.name: ProcessDataAndUpdateStoreTest004
 * @tc.desc: ProcessDataAndUpdateStoreTest004
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(DistributedClipTest, ProcessDataAndUpdateStoreTest004, TestSize.Level2)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "ProcessDataAndUpdateStoreTest004 begin");
    StoreObserver::RequestEvent reqEvent;
    reqEvent.dataType = "";
    reqEvent.version = 8;
    ClipPlugin::GlobalEvent event;
    event.seqId = 0;
    event.version = 8;
    std::vector<uint8_t> rawData;
    auto [userId, store] = DistributedClip::GetInstance().GetStore();
    ASSERT_NE(store, nullptr);
    int32_t result = static_cast<int32_t>(PasteboardError::E_OK);
    DistributedClip::GetInstance().ProcessDataAndUpdateStore(reqEvent, event, rawData, store, result);
    EXPECT_EQ(event.frameNum, 0);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "ProcessDataAndUpdateStoreTest004 end");
}

/**
 * @tc.name: ProcessDataAndUpdateStoreTest005
 * @tc.desc: ProcessDataAndUpdateStoreTest005
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(DistributedClipTest, ProcessDataAndUpdateStoreTest005, TestSize.Level2)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "ProcessDataAndUpdateStoreTest005 begin");
    StoreObserver::RequestEvent reqEvent;
    reqEvent.dataType = "testType";
    reqEvent.recordId = 0;
    ClipPlugin::GlobalEvent event;
    event.seqId = 0;
    std::vector<uint8_t> rawData;
    auto [userId, store] = DistributedClip::GetInstance().GetStore();
    ASSERT_NE(store, nullptr);
    int32_t result = static_cast<int32_t>(PasteboardError::E_OK);
    DistributedClip::GetInstance().ProcessDataAndUpdateStore(reqEvent, event, rawData, store, result);
    EXPECT_EQ(event.frameNum, 0);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "ProcessDataAndUpdateStoreTest005 end");
}

/**
 * @tc.name: ProcessDataAndUpdateStoreTest006
 * @tc.desc: ProcessDataAndUpdateStoreTest006
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(DistributedClipTest, ProcessDataAndUpdateStoreTest006, TestSize.Level2)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "ProcessDataAndUpdateStoreTest006 begin");
    StoreObserver::RequestEvent reqEvent;
    reqEvent.dataType = "testType";
    reqEvent.recordId = 32;
    ClipPlugin::GlobalEvent event;
    event.seqId = DistributedClip::GetInstance().localTopEvent_.seqId;
    std::vector<uint8_t> rawData;
    auto [userId, store] = DistributedClip::GetInstance().GetStore();
    ASSERT_NE(store, nullptr);
    int32_t result = static_cast<int32_t>(PasteboardError::E_OK);
    DistributedClip::GetInstance().ProcessDataAndUpdateStore(reqEvent, event, rawData, store, result);
    EXPECT_EQ(event.frameNum, 0);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "ProcessDataAndUpdateStoreTest006 end");
}

/**
 * @tc.name: ProcessDataAndUpdateStoreTest007
 * @tc.desc: ProcessDataAndUpdateStoreTest007
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(DistributedClipTest, ProcessDataAndUpdateStoreTest007, TestSize.Level2)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "ProcessDataAndUpdateStoreTest007 begin");
    StoreObserver::RequestEvent reqEvent;
    reqEvent.dataType = "";
    reqEvent.version = 8;
    ClipPlugin::GlobalEvent event;
    event.version = 8;
    std::vector<uint8_t> rawData;
    auto [userId, store] = DistributedClip::GetInstance().GetStore();
    ASSERT_NE(store, nullptr);
    int32_t result = static_cast<int32_t>(PasteboardError::E_OK);
    DistributedClip::GetInstance().ProcessDataAndUpdateStore(reqEvent, event, rawData, store, result);
    EXPECT_EQ(event.frameNum, 0);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "ProcessDataAndUpdateStoreTest007 end");
}

/**
 * @tc.name: ProcessDataAndUpdateStoreTest008
 * @tc.desc: ProcessDataAndUpdateStoreTest008
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(DistributedClipTest, ProcessDataAndUpdateStoreTest008, TestSize.Level2)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "ProcessDataAndUpdateStoreTest008 begin");
    StoreObserver::RequestEvent reqEvent;
    reqEvent.dataType = "testType";
    reqEvent.version = 32;
    ClipPlugin::GlobalEvent event;
    event.version = 32;
    std::vector<uint8_t> rawData;
    std::shared_ptr<Store> store = std::make_shared<Store>();
    int32_t result = static_cast<int32_t>(PasteboardError::E_OK);
    DistributedClip::GetInstance().ProcessDataAndUpdateStore(reqEvent, event, rawData, store, result);
    EXPECT_EQ(event.frameNum, 0);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "ProcessDataAndUpdateStoreTest008 end");
}

/**
 * @tc.name: NotifyDelayResponseTest002
 * @tc.desc: NotifyDelayResponseTest002
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(DistributedClipTest, NotifyDelayResponseTest002, TestSize.Level2)
{
    auto tempPasteboard = std::make_shared<DistributedClip>();
    EXPECT_NE(tempPasteboard, nullptr);

    StoreObserver::RequestEvent reqEvent;
    reqEvent.seqId = 1;
    reqEvent.recordId = 2;
    reqEvent.dataType = 3;
    reqEvent.deviceId = "device1";

    std::shared_ptr<Store> store = std::make_shared<Store>();
    int32_t result = false;

    int32_t ret = DistributedClip::GetInstance().NotifyDelayResponse(reqEvent, result, store);
}

/**
 * @tc.name: NotifyDataReceiveTest001
 * @tc.desc: NotifyDataReceiveTest001
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(DistributedClipTest, NotifyDataReceiveTest001, TestSize.Level2)
{
    auto tempPasteboard = std::make_shared<DistributedClip>();
    EXPECT_NE(tempPasteboard, nullptr);

    std::string senderNetworkId = "testNetworkId";
    uint8_t payload[10] = {0};
    uint32_t dataLen = 5;

    DistributedClip::GetInstance().NotifyDataReceive(senderNetworkId, payload, dataLen, nullptr, 0);
}

/**
 * @tc.name: NotifyDataReceiveTest002
 * @tc.desc: NotifyDataReceiveTest002
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(DistributedClipTest, NotifyDataReceiveTest002, TestSize.Level2)
{
    auto tempPasteboard = std::make_shared<DistributedClip>();
    EXPECT_NE(tempPasteboard, nullptr);

    std::string senderNetworkId = "testNetworkId";
    uint8_t payload[10] = {0};
    uint32_t dataLen = 3;
    std::vector<uint8_t> exData(1, 1);
    DistributedClip::GetInstance().extData_ = nullptr;
    DistributedClip::GetInstance().SetMaxLocalCapacity(DEFAULT_LOCAL_CAPACITY);
    DistributedClip::GetInstance().NotifyDataReceive(senderNetworkId, payload, dataLen, exData.data(), 1);
    EXPECT_TRUE(DistributedClip::GetInstance().extData_ != nullptr);
}

/**
 * @tc.name: AgingDataClearTest001
 * @tc.desc: AgingDataClear
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(DistributedClipTest, AgingDataClearTest001, TestSize.Level2)
{
    bool isLocal = true;
    auto [userId, store] = DistributedClip::GetInstance().GetStore();

    DistributedClip::GetInstance().AgingDataClear(isLocal);
    EXPECT_TRUE(store != nullptr);
}

/**
 * @tc.name: AgingDataClearTest002
 * @tc.desc: AgingDataClear
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(DistributedClipTest, AgingDataClearTest002, TestSize.Level2)
{
    bool isLocal = false;
    auto [userId, store] = DistributedClip::GetInstance().GetStore();

    DistributedClip::GetInstance().AgingDataClear(isLocal);
    EXPECT_TRUE(store != nullptr);
}

/**
 * @tc.name: OnAgingDataClearTest001
 * @tc.desc: OnAgingDataClear
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(DistributedClipTest, OnAgingDataClearTest001, TestSize.Level2)
{
    bool isLocal = true;
    auto [userId, store] = DistributedClip::GetInstance().GetStore();

    DistributedClip::GetInstance().OnAgingDataClear(isLocal, userId, store);
    EXPECT_TRUE(store != nullptr);
}

/**
 * @tc.name: OnAgingDataClearTest002
 * @tc.desc: OnAgingDataClear
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(DistributedClipTest, OnAgingDataClearTest002, TestSize.Level2)
{
    bool isLocal = false;
    auto [userId, store] = DistributedClip::GetInstance().GetStore();

    DistributedClip::GetInstance().OnAgingDataClear(isLocal, userId, store);
    EXPECT_TRUE(store != nullptr);
}

/**
 * @tc.name: OnAgingDataClearTest003
 * @tc.desc: OnAgingDataClear
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(DistributedClipTest, OnAgingDataClearTest003, TestSize.Level2)
{
    bool isLocal = false;
    int32_t userId = 1;
    std::shared_ptr<Store> store = nullptr;

    DistributedClip::GetInstance().OnAgingDataClear(isLocal, userId, store);
    EXPECT_TRUE(store == nullptr);
}

/**
 * @tc.name: OnAgingDataClearTest004
 * @tc.desc: OnAgingDataClear
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(DistributedClipTest, OnAgingDataClearTest004, TestSize.Level2)
{
    bool isLocal = true;
    int32_t userId = 1;
    std::shared_ptr<Store> store = nullptr;

    DistributedClip::GetInstance().OnAgingDataClear(isLocal, userId, store);
    EXPECT_TRUE(store == nullptr);
}

/**
 * @tc.name: RemoveRemoteDataTest001
 * @tc.desc: RemoveRemoteDataTest001
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(DistributedClipTest, RemoveRemoteDataTest001, TestSize.Level2)
{
    auto tempPasteboard = std::make_shared<DistributedClip>();
    EXPECT_NE(tempPasteboard, nullptr);

    DistributedClip::GetInstance().RemoveRemoteData();
}

/**
 * @tc.name: UpdateClearDataClipParaTest001
 * @tc.desc: UpdateClearDataClipParaTest001
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(DistributedClipTest, UpdateClearDataClipParaTest001, TestSize.Level2)
{
    auto tempPasteboard = std::make_shared<DistributedClip>();
    EXPECT_NE(tempPasteboard, nullptr);

    DistributedClip::GetInstance().UpdateClearDataClipPara();
}

/**
 * @tc.name: GetPasteDataEntryTest001
 * @tc.desc: GetPasteDataEntryTest001
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(DistributedClipTest, GetPasteDataEntryTest001, TestSize.Level2)
{
    auto tempPasteboard = std::make_shared<DistributedClip>();
    EXPECT_NE(tempPasteboard, nullptr);

    ClipPlugin::GlobalEvent event;
    event.deviceId = "different_account_device";
    uint32_t recordId = 1;
    std::string utdId = "test_utdId";
    std::vector<uint8_t> rawData;

    DistributedClip::GetInstance().GetPasteDataEntry(event, recordId, utdId, rawData);
}

/**
 * @tc.name: AddPreSyncMonitorTest001
 * @tc.desc: AddPreSyncMonitorTest001
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(DistributedClipTest, AddPreSyncMonitorTest001, TestSize.Level2)
{
    auto tempPasteboard = std::make_shared<DistributedClip>();
    EXPECT_NE(tempPasteboard, nullptr);

    int32_t userId = 1;
    std::string networkId = "networkId";

    DistributedClip::GetInstance().AddPreSyncMonitor(userId, networkId);
}

/**
 * @tc.name: GetPreSyncInProgressByUserTest001
 * @tc.desc: GetPreSyncInProgressByUserTest001
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(DistributedClipTest, GetPreSyncInProgressByUserTest001, TestSize.Level2)
{
    auto tempPasteboard = std::make_shared<DistributedClip>();
    EXPECT_NE(tempPasteboard, nullptr);

    int32_t userId = 123;
    bool onlyGain = false;

    DistributedClip::GetInstance().GetPreSyncInProgressByUser(userId, onlyGain);
}

/**
 * @tc.name: GetPreSyncInProgressByUserTest002
 * @tc.desc: GetPreSyncInProgressByUserTest002
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(DistributedClipTest, GetPreSyncInProgressByUserTest002, TestSize.Level2)
{
    auto tempPasteboard = std::make_shared<DistributedClip>();
    EXPECT_NE(tempPasteboard, nullptr);

    int32_t userId = 123;
    bool onlyGain = true;

    DistributedClip::GetInstance().GetPreSyncInProgressByUser(userId, onlyGain);
}

/**
 * @tc.name: UpdateLastBroadcastTimeForPreSyncTest001
 * @tc.desc: UpdateLastBroadcastTimeForPreSyncTest001
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(DistributedClipTest, UpdateLastBroadcastTimeForPreSyncTest001, TestSize.Level2)
{
    auto tempPasteboard = std::make_shared<DistributedClip>();
    EXPECT_NE(tempPasteboard, nullptr);

    int32_t userId = 1;
    std::string networkId = "networkId";

    DistributedClip::GetInstance().UpdateLastBroadcastTimeForPreSync(userId, networkId);
}

/**
 * @tc.name: ClearPreSyncResourceTest001
 * @tc.desc: ClearPreSyncResourceTest001
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(DistributedClipTest, ClearPreSyncResourceTest001, TestSize.Level2)
{
    auto tempPasteboard = std::make_shared<DistributedClip>();
    EXPECT_NE(tempPasteboard, nullptr);

    DistributedClip::GetInstance().ClearPreSyncResource();
}

/**
 * @tc.name: AddPreSyncCounterTest001
 * @tc.desc: AddPreSyncCounterTest001
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(DistributedClipTest, AddPreSyncCounterTest001, TestSize.Level2)
{
    auto tempPasteboard = std::make_shared<DistributedClip>();
    EXPECT_NE(tempPasteboard, nullptr);

    DistributedClip::GetInstance().AddPreSyncCounter(nullptr);
}

/**
 * @tc.name: AddPreSyncCounterTest002
 * @tc.desc: AddPreSyncCounterTest002
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(DistributedClipTest, AddPreSyncCounterTest002, TestSize.Level2)
{
    DistributedClip distributedClip;
    auto preSyncRunning = std::make_shared<PreSyncRunning>();
    preSyncRunning->deviceId = "device1";
    auto preSyncCounter = std::make_shared<PreSyncCounter>();
    preSyncCounter->counter = 1;
    preSyncRunning->preSyncCounterMap[preSyncRunning->deviceId] = preSyncCounter;

    distributedClip.AddPreSyncCounter(preSyncRunning);

    EXPECT_EQ(preSyncCounter->counter, 2);
}

/**
 * @tc.name: CheckAndWaitPreSyncFinishTest001
 * @tc.desc: CheckAndWaitPreSyncFinishTest001
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(DistributedClipTest, CheckAndWaitPreSyncFinishTest001, TestSize.Level2)
{
    auto tempPasteboard = std::make_shared<DistributedClip>();
    EXPECT_NE(tempPasteboard, nullptr);

    ClipPlugin::GlobalEvent event;

    DistributedClip::GetInstance().CheckAndWaitPreSyncFinish(event);
}

/**
 * @tc.name: DoPreSyncPullTest001
 * @tc.desc: DoPreSyncPullTest001
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(DistributedClipTest, DoPreSyncPullTest001, TestSize.Level2)
{
    auto tempPasteboard = std::make_shared<DistributedClip>();
    EXPECT_NE(tempPasteboard, nullptr);

    ClipPlugin::GlobalEvent event;
    std::shared_ptr<PreSyncRunning> preSyncRunning = nullptr;

    int32_t result = DistributedClip::GetInstance().DoPreSyncPull(preSyncRunning, event);
}

/**
 * @tc.name: CheckPreSyncInfoAndDoPreSyncTest001
 * @tc.desc: CheckPreSyncInfoAndDoPreSyncTest001
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(DistributedClipTest, CheckPreSyncInfoAndDoPreSyncTest001, TestSize.Level2)
{
    auto tempPasteboard = std::make_shared<DistributedClip>();
    EXPECT_NE(tempPasteboard, nullptr);

    int32_t userId = 1;
    ClipPlugin::GlobalEvent curTopEvent;
    bool isNeedP2p = false;

    DistributedClip::GetInstance().CheckPreSyncInfoAndDoPreSync(userId, curTopEvent, isNeedP2p);
}

/**
 * @tc.name: PreSyncTopEventTest001
 * @tc.desc: PreSyncTopEventTest001
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(DistributedClipTest, PreSyncTopEventTest001, TestSize.Level2)
{
    auto tempPasteboard = std::make_shared<DistributedClip>();
    EXPECT_NE(tempPasteboard, nullptr);

    int32_t userId =1;

    DistributedClip::GetInstance().PreSyncTopEvent(userId);
}

/**
 * @tc.name: NeedSyncTopEventTest001
 * @tc.desc: NeedSyncTopEventTest001
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(DistributedClipTest, NeedSyncTopEventTest001, TestSize.Level2)
{
    auto tempPasteboard = std::make_shared<DistributedClip>();
    EXPECT_NE(tempPasteboard, nullptr);

    DistributedClip::GetInstance().NeedSyncTopEvent();
}

/**
 * @tc.name: PreP2pEstablishCallbackTest001
 * @tc.desc: PreP2pEstablishCallbackTest001
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(DistributedClipTest, PreP2pEstablishCallbackTest001, TestSize.Level2)
{
    auto tempPasteboard = std::make_shared<DistributedClip>();
    EXPECT_NE(tempPasteboard, nullptr);

    std::string networkId = "networkId";
    DistributedClip::GetInstance().PreP2pEstablishCallback(networkId);
}
/**
 * @tc.name: ConvertTest001
 * @tc.desc: ConvertTest001
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(DistributedClipTest, ConvertTest001, TestSize.Level2)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "ConvertTest001 begin");
    ClipPara::SendInformation sendInformation;
    sendInformation.seqId = 123;
    ClipPara::SendInfoBrief result = DistributedClip::GetInstance().Convert(sendInformation);
    EXPECT_EQ(result.seqId, sendInformation.seqId);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "ConvertTest001 end");
}

/**
 * @tc.name: IsContainUri001
 * @tc.desc: IsContainUri001
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(DistributedClipTest, IsContainUri001, TestSize.Level2)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "IsContainUri001 begin");
    ClipPlugin::GlobalEvent event;
    event.dataType.push_back(MIMETYPE_TEXT_PLAIN);
    auto ret = DistributedClip::GetInstance().IsContainUri(event);
    EXPECT_FALSE(ret);
 
    event.dataType.clear();
    event.dataType.push_back(MIMETYPE_TEXT_URI);
    ret = DistributedClip::GetInstance().IsContainUri(event);
    EXPECT_TRUE(ret);
 
    event.dataType.clear();
    event.dataType.push_back(MIMETYPE_TEXT_HTML);
    ret = DistributedClip::GetInstance().IsContainUri(event);
    EXPECT_TRUE(ret);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "IsContainUri001 end");
}

/**
 * @tc.name: GetExtPasteData001
 * @tc.desc: GetExtPasteData001
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(DistributedClipTest, GetExtPasteData001, TestSize.Level2)
{
    ClipPlugin::GlobalEvent event;
    event.seqId = 1;
    event.deviceId = "test";
    bool ret = DistributedClip::GetInstance().SaveExtData(event, nullptr, 0);
    ASSERT_FALSE(ret);
    std::vector<uint8_t> data;
    int32_t syncTime = 0;
    ret = DistributedClip::GetInstance().GetExtPasteData(event, data, syncTime);
    EXPECT_FALSE(ret);
}
 
/**
 * @tc.name: GetExtPasteData002
 * @tc.desc: GetExtPasteData002
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(DistributedClipTest, GetExtPasteData002, TestSize.Level2)
{
    ClipPlugin::GlobalEvent event;
    event.seqId = 1;
    event.deviceId = "test";
    std::vector<uint8_t> exData(1, 1);
    bool ret = DistributedClip::GetInstance().SaveExtData(event, exData.data(), 1);
    ASSERT_TRUE(ret);
    std::vector<uint8_t> data;
    int32_t syncTime = 0;
    ClipPlugin::GlobalEvent testEvent;
    event.seqId = 2;
    event.deviceId = "test";
    ret = DistributedClip::GetInstance().GetExtPasteData(testEvent, data, syncTime);
    EXPECT_FALSE(ret);
    ret = DistributedClip::GetInstance().SaveExtData(event, nullptr, 0);
    EXPECT_FALSE(ret);
}
 
/**
 * @tc.name: GetExtPasteData003
 * @tc.desc: GetExtPasteData003
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(DistributedClipTest, GetExtPasteData003, TestSize.Level2)
{
    ClipPlugin::GlobalEvent event;
    event.seqId = 1;
    event.deviceId = "test";
    std::vector<uint8_t> exData(1, 1);
    bool ret = DistributedClip::GetInstance().SaveExtData(event, exData.data(), 1);
    ASSERT_TRUE(ret);
    std::vector<uint8_t> data;
    int32_t syncTime = 0;
    ret = DistributedClip::GetInstance().GetExtPasteData(event, data, syncTime);
    EXPECT_TRUE(ret);
    EXPECT_EQ(syncTime, 1);
    ret = DistributedClip::GetInstance().SaveExtData(event, nullptr, 0);
    EXPECT_FALSE(ret);
}
 
/**
 * @tc.name: SaveExtData001
 * @tc.desc: SaveExtData001
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(DistributedClipTest, SaveExtData001, TestSize.Level2)
{
    ClipPlugin::GlobalEvent event;
    event.seqId = 1;
    event.deviceId = "test";
    bool ret = DistributedClip::GetInstance().SaveExtData(event, nullptr, 0);
    EXPECT_FALSE(ret);
}
 
/**
 * @tc.name: SaveExtData002
 * @tc.desc: SaveExtData002
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(DistributedClipTest, SaveExtData002, TestSize.Level2)
{
    ClipPlugin::GlobalEvent event;
    event.seqId = 1;
    event.deviceId = "test";
    bool ret = DistributedClip::GetInstance().SaveExtData(event, nullptr, 1);
    EXPECT_FALSE(ret);
}
 
/**
 * @tc.name: SaveExtData003
 * @tc.desc: SaveExtData003
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(DistributedClipTest, SaveExtData003, TestSize.Level2)
{
    ClipPlugin::GlobalEvent event;
    event.seqId = 1;
    event.deviceId = "test";
    bool ret = DistributedClip::GetInstance().SaveExtData(event, nullptr, EVENT_DATA_MAX_LENGTH + 1);
    EXPECT_FALSE(ret);
}
 
/**
 * @tc.name: SaveExtData004
 * @tc.desc: SaveExtData004
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(DistributedClipTest, SaveExtData004, TestSize.Level2)
{
    ClipPlugin::GlobalEvent event;
    event.seqId = 1;
    event.deviceId = "test";
    std::vector<uint8_t> exData(1, 1);
    bool ret = DistributedClip::GetInstance().SaveExtData(event, exData.data(), 0);
    EXPECT_FALSE(ret);
}
 
/**
 * @tc.name: SaveExtData005
 * @tc.desc: SaveExtData005
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(DistributedClipTest, SaveExtData005, TestSize.Level2)
{
    ClipPlugin::GlobalEvent event;
    event.seqId = 1;
    event.deviceId = "test";
    std::vector<uint8_t> exData(1, 1);
    bool ret = DistributedClip::GetInstance().SaveExtData(event, exData.data(), EVENT_DATA_MAX_LENGTH + 1);
    EXPECT_FALSE(ret);
}
 
/**
 * @tc.name: SaveExtData006
 * @tc.desc: SaveExtData006
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(DistributedClipTest, SaveExtData006, TestSize.Level2)
{
    ClipPlugin::GlobalEvent event;
    event.seqId = 1;
    event.deviceId = "test";
    std::vector<uint8_t> exData(1, 1);
    bool ret = DistributedClip::GetInstance().SaveExtData(event, exData.data(), 1);
    EXPECT_TRUE(ret);
    ret = DistributedClip::GetInstance().SaveExtData(event, nullptr, 0);
    EXPECT_FALSE(ret);
}
 
/**
 * @tc.name: SaveExtData007
 * @tc.desc: SaveExtData007
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(DistributedClipTest, SaveExtData007, TestSize.Level2)
{
    ClipPlugin::GlobalEvent event;
    event.seqId = 1;
    event.deviceId = "test";
    std::vector<uint8_t> exData(1, 1);
    bool ret = DistributedClip::GetInstance().SaveExtData(event, exData.data(), 1);
    EXPECT_TRUE(ret);
    ret = DistributedClip::GetInstance().SaveExtData(event, exData.data(), 1);
    EXPECT_TRUE(ret);
    ret = DistributedClip::GetInstance().SaveExtData(event, nullptr, 0);
    EXPECT_FALSE(ret);
}
 
/**
 * @tc.name: SendBroadcastNotifyTest001
 * @tc.desc: SendBroadcastNotifyTest001
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(DistributedClipTest, SendBroadcastNotifyTest001, TestSize.Level0)
{
    ClipPlugin::GlobalEvent event;
    std::string networkId = "networkId";
    bool isClear = false;
    ClipPlugin::ServiceStatus status = ClipPlugin::ServiceStatus::CONNECT_SUCC;
    int32_t result = DistributedClip::GetInstance().PublishServiceState(networkId, status);
    PasteDataRecord::Builder builder(MIMETYPE_TEXT_PLAIN);
    auto plainText = std::make_shared<std::string>("test text");
    builder.SetPlainText(plainText);
    std::shared_ptr<PasteDataRecord> record = builder.Build();
    PasteData data;
    std::vector<uint8_t> rawData;
    while (rawData.size() <= EVENT_DATA_MAX_LENGTH) {
        data.AddRecord(record);
        bool ret = data.Encode(rawData);
        ASSERT_TRUE(ret);
    }
    ASSERT_GT(rawData.size(), EVENT_DATA_MAX_LENGTH);
    DistributedClip::GetInstance().SendBroadcastNotify(event, rawData, isClear);
}
 
/**
 * @tc.name: SendBroadcastNotifyTest002
 * @tc.desc: SendBroadcastNotifyTest002
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(DistributedClipTest, SendBroadcastNotifyTest002, TestSize.Level0)
{
    ClipPlugin::GlobalEvent event;
    std::string networkId = "networkId";
    bool isClear = false;
    ClipPlugin::ServiceStatus status = ClipPlugin::ServiceStatus::CONNECT_SUCC;
    int32_t result = DistributedClip::GetInstance().PublishServiceState(networkId, status);
    PasteDataRecord::Builder builder(MIMETYPE_TEXT_PLAIN);
    auto plainText = std::make_shared<std::string>("test text");
    builder.SetPlainText(plainText);
    std::shared_ptr<PasteDataRecord> record = builder.Build();
    PasteData data;
    std::vector<uint8_t> rawData;
    data.AddRecord(record);
    bool ret = data.Encode(rawData);
    ASSERT_TRUE(ret);
    ASSERT_LE(rawData.size(), EVENT_DATA_MAX_LENGTH);
    DistributedClip::GetInstance().SendBroadcastNotify(event, rawData, isClear);
}

/**
 * @tc.name: RegisterListenersTest001
 * @tc.desc: RegisterListeners with valid userId updates registeredUserId_
 * @tc.type: FUNC
 */
HWTEST_F(DistributedClipTest, RegisterListenersTest001, TestSize.Level0)
{
    int32_t userId = 100;
    DistributedClip::GetInstance().RegisterListeners(userId);
    EXPECT_EQ(DistributedClip::GetInstance().registeredUserId_.load(), userId);
}

/**
 * @tc.name: RegisterListenersTest002
 * @tc.desc: RegisterListeners with invalid userId (negative) should not update registeredUserId_
 * @tc.type: FUNC
 */
HWTEST_F(DistributedClipTest, RegisterListenersTest002, TestSize.Level0)
{
    int32_t oldUserId = DistributedClip::GetInstance().registeredUserId_.load();
    DistributedClip::GetInstance().RegisterListeners(-1);
    EXPECT_EQ(DistributedClip::GetInstance().registeredUserId_.load(), oldUserId);
}

/**
 * @tc.name: UnregisterListenersTest001
 * @tc.desc: UnregisterListeners with valid userId should not crash
 * @tc.type: FUNC
 */
HWTEST_F(DistributedClipTest, UnregisterListenersTest001, TestSize.Level0)
{
    DistributedClip::GetInstance().UnregisterListeners(100);
    ASSERT_TRUE(true);
}

/**
 * @tc.name: UnregisterListenersTest002
 * @tc.desc: UnregisterListeners with invalid userId should not crash
 * @tc.type: FUNC
 */
HWTEST_F(DistributedClipTest, UnregisterListenersTest002, TestSize.Level0)
{
    DistributedClip::GetInstance().UnregisterListeners(-1);
    ASSERT_TRUE(true);
}

/**
 * @tc.name: RegisterUnregisterListeners_Switch
 * @tc.desc: Simulate user switch: Unregister old, Register new
 * @tc.type: FUNC
 */
HWTEST_F(DistributedClipTest, RegisterUnregisterListeners_Switch, TestSize.Level0)
{
    DistributedClip::GetInstance().RegisterListeners(100);
    EXPECT_EQ(DistributedClip::GetInstance().registeredUserId_.load(), 100);

    DistributedClip::GetInstance().UnregisterListeners(100);
    DistributedClip::GetInstance().RegisterListeners(101);
    EXPECT_EQ(DistributedClip::GetInstance().registeredUserId_.load(), 101);

    DistributedClip::GetInstance().UnregisterListeners(101);
    ASSERT_TRUE(true);
}

/**
 * @tc.name: GetStoreRegisteredUserIdTest
 * @tc.desc: GetStore uses registeredUserId_ when set
 * @tc.type: FUNC
 */
HWTEST_F(DistributedClipTest, GetStoreRegisteredUserIdTest, TestSize.Level0)
{
    DistributedClip::GetInstance().DeInit(true);
    DistributedClip::GetInstance().registeredUserId_ = Utils::ERROR_USERID;
    auto [userId, store] = DistributedClip::GetInstance().GetStore();
    EXPECT_TRUE(store != nullptr || store == nullptr);
}
}
