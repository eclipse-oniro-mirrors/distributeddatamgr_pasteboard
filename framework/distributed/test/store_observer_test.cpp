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

#include <gtest/gtest.h>
#include <shared_mutex>
#include <map>
#include <chrono>

#include "clip/clip_plugin.h"
#include "distributed_clip.h"
#include "pasteboard_error.h"
#include "pasteboard_hilog.h"
#include "common/constant.h"
#include "utils.h"

#define private public

namespace OHOS::MiscServices {
using namespace testing::ext;
using namespace testing;
using namespace std;
using namespace std::chrono;
class StoreObserverTest : public testing::Test {
public:
    using ChangeNotification = DistributedKv::ChangeNotification;
    using RequestEvent = StoreObserver::RequestEvent;
    using ResponseEvent = StoreObserver::ResponseEvent;
    static void SetUpTestCase();
    static void TearDownTestCase();
    void SetUp();
    void TearDown();
};

void StoreObserverTest::SetUpTestCase(void)
{
}

void StoreObserverTest::TearDownTestCase(void)
{
}

void StoreObserverTest::SetUp(void)
{
}

void StoreObserverTest::TearDown(void)
{
}

/**
 * @tc.name: OnChangeTest001
 * @tc.desc: OnChangeTest001
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(StoreObserverTest, OnChangeTest001, TestSize.Level2)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "OnChangeTest001 begin");
    std::string strBase = Utils::REQUEST_PREFIX;
    strBase.append("_DATA_");

    Entry insert;
    insert.key = strBase + "INSERT";
    insert.value = R"({
        "recordId" : 10,
        "seqId" : 20,
        "version" : 30,
        "deviceId" : "deviceId12345",
        "targetDeviceId" : "targetDeviceId67890",
        "dataType" : "image"
    })";
    std::vector<Entry> inserts;
    inserts.push_back(insert);
    ChangeNotification changeNotification(std::move(inserts), {}, {}, strBase, true);

    bool ret = false;
    StoreObserver::RequestHandler handler = [&ret](const RequestEvent &reqEvent) {
        PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "OnChangeTest001 request:%{public}s", reqEvent.ToString().c_str());
        ret = (reqEvent.recordId == 10) &&
            (reqEvent.seqId == 20) &&
            (reqEvent.version == 30) &&
            (reqEvent.deviceId == "deviceId12345") &&
            (reqEvent.targetDeviceId == "targetDeviceId67890") &&
            (reqEvent.dataType == "image");
    };

    StoreObserver obs;
    obs.OnChange(changeNotification);
    EXPECT_FALSE(ret);

    obs.InitRequestHandler(handler);
    ASSERT_NE(obs.handler_, nullptr);
    obs.OnChange(changeNotification);
    EXPECT_TRUE(ret);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "OnChangeTest001 end");
}

/**
 * @tc.name: OnChangeTest002
 * @tc.desc: OnChangeTest002
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(StoreObserverTest, OnChangeTest002, TestSize.Level2)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "OnChangeTest002 begin");
    std::string strBase = Utils::RESPONSE_PREFIX;
    strBase.append("_DATA_");

    Entry update;
    update.key = strBase + "UPDATE";
    update.value = R"({
        "result" : 11,
        "recordId" : 22,
        "seqId" : 33,
        "version" : 44,
        "dataType" : "text"
    })";
    std::vector<Entry> updates;
    updates.push_back(update);
    ChangeNotification changeNotification({}, std::move(updates), {}, strBase, true);

    StoreObserver obs;
    obs.OnChange(changeNotification);
    ResponseEvent response = obs.GetResponseEvent();
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "OnChangeTest002 response:%{public}s", response.ToString().c_str());
    EXPECT_EQ(response.result, 11);
    EXPECT_EQ(response.recordId, 22);
    EXPECT_EQ(response.seqId, 33);
    EXPECT_EQ(response.version, 44);
    EXPECT_EQ(response.dataType, "text");
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "OnChangeTest002 end");
}

/**
 * @tc.name: InitRequestHandlerTest001
 * @tc.desc: InitRequestHandlerTest001
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(StoreObserverTest, InitRequestHandlerTest001, TestSize.Level2)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "InitRequestHandlerTest001 begin");
    bool ret = false;
    StoreObserver::RequestHandler handler = [&ret](const RequestEvent &reqEvent) {
        PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "request event=%{public}s", reqEvent.ToString().c_str());
        ret = true;
    };
    StoreObserver obs;
    obs.InitRequestHandler(handler);
    ASSERT_NE(obs.handler_, nullptr);

    RequestEvent request;
    request.recordId = 10;
    request.seqId = 20;
    request.version = 30;
    request.deviceId = "deviceId001";
    request.targetDeviceId = "targetDeviceId001";
    request.dataType = "RequestEventType001";

    obs.handler_(request);
    EXPECT_TRUE(ret);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "InitRequestHandlerTest001 end");
}

/**
 * @tc.name: RequestEventMarshalTest001
 * @tc.desc: RequestEventMarshalTest001
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(StoreObserverTest, RequestEventMarshalTest001, TestSize.Level2)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "RequestEventMarshalTest001 begin");
    RequestEvent request;
    DistributedData::Serializable::json node = nullptr;
    request.Marshal(node);
    EXPECT_NE(node, nullptr);
    cJSON_Delete(node);
    node = nullptr;
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "RequestEventMarshalTest001 end");
}

/**
 * @tc.name: RequestEventUnmarshalTest001
 * @tc.desc: RequestEventUnmarshalTest001
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(StoreObserverTest, RequestEventUnmarshalTest001, TestSize.Level2)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "RequestEventUnmarshalTest001 begin");
    RequestEvent request1;
    request1.recordId = 10;
    request1.seqId = 20;
    request1.version = 30;
    request1.deviceId = "deviceId001";
    request1.targetDeviceId = "targetDeviceId001";
    request1.dataType = "RequestEventType001";

    DistributedData::Serializable::json node = nullptr;
    request1.Marshal(node);
    ASSERT_NE(node, nullptr);

    request1.recordId = 11;
    request1.seqId = 22;
    request1.version = 33;
    request1.deviceId = "deviceId002";
    request1.targetDeviceId = "targetDeviceId002";
    request1.dataType = "RequestEventType002";

    RequestEvent request2;
    request2.Unmarshal(node);

    EXPECT_EQ(request2.recordId, 10);
    EXPECT_EQ(request2.seqId, 20);
    EXPECT_EQ(request2.version, 30);
    EXPECT_EQ(request2.deviceId, "deviceId001");
    EXPECT_EQ(request2.targetDeviceId, "targetDeviceId001");
    EXPECT_EQ(request2.dataType, "RequestEventType001");

    cJSON_Delete(node);
    node = nullptr;
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "RequestEventUnmarshalTest001 end");
}

/**
 * @tc.name: RequestEventToStringTest001
 * @tc.desc: RequestEventToStringTest001
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(StoreObserverTest, RequestEventToStringTest001, TestSize.Level2)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "RequestEventToStringTest001 begin");
    RequestEvent request;
    EXPECT_FALSE(request.ToString().empty());
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "RequestEventToStringTest001 end");
}

/**
 * @tc.name: GetResponseEventTest001
 * @tc.desc: GetResponseEventTest001
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(StoreObserverTest, GetResponseEventTest001, TestSize.Level2)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "GetResponseEventTest001 begin");
    constexpr int32_t INVALID_VALUE = -100;
    constexpr uint32_t SYNC_INTERVAL = 200; // ms
    StoreObserver obs(INVALID_VALUE, SYNC_INTERVAL);
    ResponseEvent response = obs.GetResponseEvent();
    EXPECT_EQ(response.result, INVALID_VALUE);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "GetResponseEventTest001 end");
}

/**
 * @tc.name: GetResponseEventTest002
 * @tc.desc: GetResponseEventTest002
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(StoreObserverTest, GetResponseEventTest002, TestSize.Level2)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "GetResponseEventTest002 begin");
    constexpr int32_t INVALID_VALUE = -200;
    constexpr uint32_t SYNC_INTERVAL = 300; // ms
    StoreObserver obs(INVALID_VALUE);
    obs.InitInterval(SYNC_INTERVAL);
    ResponseEvent response = obs.GetResponseEvent();
    EXPECT_EQ(response.result, INVALID_VALUE);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "GetResponseEventTest002 end");
}

/**
 * @tc.name: ResponseEventMarshalTest001
 * @tc.desc: ResponseEventMarshalTest001
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(StoreObserverTest, ResponseEventMarshalTest001, TestSize.Level2)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "ResponseEventMarshalTest001 begin");
    ResponseEvent response;
    DistributedData::Serializable::json node = nullptr;
    response.Marshal(node);
    EXPECT_NE(node, nullptr);
    cJSON_Delete(node);
    node = nullptr;
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "ResponseEventMarshalTest001 end");
}

/**
 * @tc.name: ResponseEventUnmarshalTest001
 * @tc.desc: ResponseEventUnmarshalTest001
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(StoreObserverTest, ResponseEventUnmarshalTest001, TestSize.Level2)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "ResponseEventUnmarshalTest001 begin");
    ResponseEvent response1;
    response1.result = 10;
    response1.recordId = 20;
    response1.seqId = 30;
    response1.version = 40;
    response1.dataType = "ResponseEventType001";
    
    DistributedData::Serializable::json node = nullptr;
    response1.Marshal(node);
    ASSERT_NE(node, nullptr);

    response1.result = 11;
    response1.recordId = 22;
    response1.seqId = 33;
    response1.version = 44;
    response1.dataType = "ResponseEventType002";

    ResponseEvent response2;
    response2.Unmarshal(node);

    EXPECT_EQ(response2.result, 10);
    EXPECT_EQ(response2.recordId, 20);
    EXPECT_EQ(response2.seqId, 30);
    EXPECT_EQ(response2.version, 40);
    EXPECT_EQ(response2.dataType, "ResponseEventType001");

    cJSON_Delete(node);
    node = nullptr;
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "ResponseEventUnmarshalTest001 end");
}

/**
 * @tc.name: ResponseEventToStringTest001
 * @tc.desc: ResponseEventToStringTest001
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(StoreObserverTest, ResponseEventToStringTest001, TestSize.Level2)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "ResponseEventToStringTest001 begin");
    ResponseEvent response;
    EXPECT_FALSE(response.ToString().empty());
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "ResponseEventToStringTest001 end");
}
}