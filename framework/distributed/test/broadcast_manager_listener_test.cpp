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

#include <cstdint>
#include <gtest/gtest.h>

#include "broadcast_manager_listener.h"
#include "pasteboard_hilog.h"

namespace OHOS::MiscServices {
using namespace testing;
using namespace testing::ext;
using NotifyDataReceiveCallBack = std::function<void(const std::string &senderNetworkId, uint8_t *payload,
        uint32_t dataLen, uint8_t* exData, uint32_t exDataLen)>;
class BroadcastManagerListenerTest : public testing::Test {
public:
    static void SetUpTestCase();
    static void TearDownTestCase();
    void SetUp();
    void TearDown();
};

void BroadcastManagerListenerTest::SetUpTestCase(void)
{
    PASTEBOARD_HILOGD(PASTEBOARD_MODULE_SERVICE, "SetUpTestCase");
}

void BroadcastManagerListenerTest::TearDownTestCase(void)
{
    PASTEBOARD_HILOGD(PASTEBOARD_MODULE_SERVICE, "TearDownTestCase");
}

void BroadcastManagerListenerTest::SetUp(void)
{
    PASTEBOARD_HILOGD(PASTEBOARD_MODULE_SERVICE, "SetUp");
}

void BroadcastManagerListenerTest::TearDown(void)
{
    PASTEBOARD_HILOGD(PASTEBOARD_MODULE_SERVICE, "TearDown");
}

/**
 * @tc.name  : OnReceiveDataTest001
 * @tc.desc  : Test when notify_ is not null then notify_ is called
 * @tc.type: FUNC
 */
HWTEST_F(BroadcastManagerListenerTest, OnReceiveDataTest001, TestSize.Level3)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "OnReceiveDataTest001 start");
    BroadcastManagerListener listener;
    std::string senderNetworkId = "senderNetworkId";
    uint8_t payload[10] = {0};
    uint32_t dataLen = 10;
    NotifyDataReceiveCallBack callback =
        [this](const std::string &senderNetworkId, uint8_t *payload, uint32_t dataLen,
            uint8_t *extData, uint32_t extDataLen) {};
    listener.notify_ = callback;
    listener.OnReceiveData(senderNetworkId, payload, dataLen, nullptr, 0);
    EXPECT_TRUE(listener.notify_ != nullptr);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "OnReceiveDataTest001 end");
}

/**
 * @tc.name  : OnReceiveDataTest002
 * @tc.desc  : Test when notify_ is null then notify_ is not called
 * @tc.type: FUNC
 */
HWTEST_F(BroadcastManagerListenerTest, OnReceiveDataTest002, TestSize.Level3)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "OnReceiveDataTest002 start");
    BroadcastManagerListener listener;
    std::string senderNetworkId = "senderNetworkId";
    uint8_t payload[10] = {0};
    uint32_t dataLen = 10;
    listener.notify_ = nullptr;
    listener.OnReceiveData(senderNetworkId, payload, dataLen, nullptr, 0);
    EXPECT_TRUE(listener.notify_ == nullptr);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "OnReceiveDataTest002 end");
}

/**
 * @tc.name  : SetNotifyTest001
 * @tc.desc  : Test SetNotify method when callback is null
 * @tc.type: FUNC
 */
HWTEST_F(BroadcastManagerListenerTest, SetNotifyTest001, TestSize.Level3)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SetNotifyTest001 start");
    BroadcastManagerListener listener;
    auto result = listener.SetNotify(nullptr);
    EXPECT_FALSE(result);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SetNotifyTest001 end");
}

/**
 * @tc.name  : SetNotifyTest002
 * @tc.desc  : Test SetNotify method when callback is not null
 * @tc.type: FUNC
 */
HWTEST_F(BroadcastManagerListenerTest, SetNotifyTest002, TestSize.Level3)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SetNotifyTest002 start");
    BroadcastManagerListener listener;
    NotifyDataReceiveCallBack callback =
        [this](const std::string &senderNetworkId, uint8_t *payload, uint32_t dataLen,
        uint8_t *exData, uint32_t exDataLen) {};
    auto result = listener.SetNotify(callback);
    EXPECT_TRUE(result);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SetNotifyTest002 end");
}
}
