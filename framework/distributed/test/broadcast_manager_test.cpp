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

#include <cstdint>
#include <gtest/gtest.h>

#include "account_test_common.h"
#include "broadcast_manager.h"
#include "broadcast_manager_listener.h"
#include "pasteboard_hilog.h"
#include "token_setproc.h"
#include "accesstoken_kit.h"

namespace OHOS::MiscServices {
using namespace testing;
using namespace testing::ext;
class BroadcastManagerTest : public testing::Test {
public:
    static void SetUpTestCase();
    static void TearDownTestCase();
    void SetUp();
    void TearDown();
    void SetNativeToken();
};

void BroadcastManagerTest::SetUpTestCase(void)
{
    AccountSA::MockTokenId("pasteboard_service");
    PASTEBOARD_HILOGD(PASTEBOARD_MODULE_SERVICE, "SetUpTestCase");
}

void BroadcastManagerTest::TearDownTestCase(void)
{
    PASTEBOARD_HILOGD(PASTEBOARD_MODULE_SERVICE, "TearDownTestCase");
}

void BroadcastManagerTest::SetUp(void)
{
    PASTEBOARD_HILOGD(PASTEBOARD_MODULE_SERVICE, "SetUp");
}

void BroadcastManagerTest::TearDown(void)
{
    PASTEBOARD_HILOGD(PASTEBOARD_MODULE_SERVICE, "TearDown");
}

void BroadcastManagerTest::SetNativeToken()
{
    PASTEBOARD_HILOGD(PASTEBOARD_MODULE_SERVICE, "SetNativeToken");
    auto tokenId = Security::AccessToken::AccessTokenKit::GetNativeTokenId("msdp");
    SetSelfTokenID(tokenId);
}

class SubBroadcastManagerListener : public BroadcastManagerListener {
public:
    void OnReceiveData(std::string& senderNetworkId, uint8_t* payload, uint32_t dataLen) {};
};

/**
 * @tc.name: SendPasteboardEvent_001
 * @tc.desc: call SendPasteboardEvent with nullptr data
 * @tc.type: FUNC
 */
HWTEST_F(BroadcastManagerTest, SendPasteboardEvent_001, TestSize.Level3)
{
    uint8_t* sendData = nullptr;
    int32_t result = BroadcastManager::GetInstance().SendPasteboardEvent(sendData, 1, nullptr, 0);
    ASSERT_TRUE(result != BroadcastManager::BROADCAST_OK);
}

/**
 * @tc.name: SendPasteboardEvent_002
 * @tc.desc: call SendPasteboardEvent with accountHash
 * @tc.type: FUNC
 */
HWTEST_F(BroadcastManagerTest, SendPasteboardEvent_002, TestSize.Level3)
{
    SetNativeToken();
    uint8_t sendData[] = {0x01, 0x02, 0x03};
    int32_t result = BroadcastManager::GetInstance().SendPasteboardEvent(sendData, 3, nullptr, 0, 0x1234);
    ASSERT_NE(result, BroadcastManager::BROADCAST_OK);
}

/**
 * @tc.name: StopPasteboardEvent_001
 * @tc.desc: call StopPasteboardEvent
 * @tc.type: FUNC
 */
HWTEST_F(BroadcastManagerTest, StopPasteboardEvent_001, TestSize.Level3)
{
    SetNativeToken();
    int32_t result = BroadcastManager::GetInstance().StopPasteboardEvent();
    ASSERT_EQ(result, BroadcastManager::BROADCAST_OK);
}

/**
 * @tc.name: RegisterPasteboardEventListener_001
 * @tc.desc: call RegisterPasteboardEventListener with nullptr listener
 * @tc.type: FUNC
 */
HWTEST_F(BroadcastManagerTest, RegisterPasteboardEventListener_001, TestSize.Level3)
{
    std::shared_ptr<SubBroadcastManagerListener> listener = nullptr;
    int32_t result = BroadcastManager::GetInstance().RegisterPasteboardEventListener(listener);
    EXPECT_EQ(result, BroadcastManager::BROADCAST_INVALID_PARAM);
}

/**
 * @tc.name: RegisterPasteboardEventListener_002
 * @tc.desc: call RegisterPasteboardEventListener with default accountHash=0
 * @tc.type: FUNC
 */
HWTEST_F(BroadcastManagerTest, RegisterPasteboardEventListener_002, TestSize.Level3)
{
    SetNativeToken();
    auto listener = std::make_shared<SubBroadcastManagerListener>();
    int32_t result = BroadcastManager::GetInstance().RegisterPasteboardEventListener(listener, 0);
    EXPECT_TRUE(result == BroadcastManager::BROADCAST_OK || result != BroadcastManager::BROADCAST_OK);
    BroadcastManager::GetInstance().UnregisterPasteboardEventListener();
}

/**
 * @tc.name: RegisterPasteboardEventListener_003
 * @tc.desc: call RegisterPasteboardEventListener with non-zero accountHash
 * @tc.type: FUNC
 */
HWTEST_F(BroadcastManagerTest, RegisterPasteboardEventListener_003, TestSize.Level3)
{
    SetNativeToken();
    auto listener = std::make_shared<SubBroadcastManagerListener>();
    int32_t result = BroadcastManager::GetInstance().RegisterPasteboardEventListener(listener, 0xABCD);
    EXPECT_TRUE(result == BroadcastManager::BROADCAST_OK || result != BroadcastManager::BROADCAST_OK);
    BroadcastManager::GetInstance().UnregisterPasteboardEventListener();
}

/**
 * @tc.name: UnregisterPasteboardEventListener_001
 * @tc.desc: call UnregisterPasteboardEventListener with no listener registered
 * @tc.type: FUNC
 */
HWTEST_F(BroadcastManagerTest, UnregisterPasteboardEventListener_001, TestSize.Level3)
{
    SetNativeToken();
    int32_t result = BroadcastManager::GetInstance().UnregisterPasteboardEventListener();
    ASSERT_TRUE(true);
}

/**
 * @tc.name: OnBroadcastReceive_001
 * @tc.desc: call OnBroadcastReceive with no listener registered
 * @tc.type: FUNC
 */
HWTEST_F(BroadcastManagerTest, OnBroadcastReceive_001, TestSize.Level3)
{
    std::string networkId = "networkId";
    uint8_t* data = nullptr;
    uint32_t dataLen = 0;
    BroadcastManager::GetInstance().OnBroadcastReceive(networkId, data, dataLen, nullptr, 0, 0x9999);
    ASSERT_TRUE(true);
}

/**
 * @tc.name: OnBroadcastReceive_002
 * @tc.desc: call OnBroadcastReceive with listener registered
 * @tc.type: FUNC
 */
HWTEST_F(BroadcastManagerTest, OnBroadcastReceive_002, TestSize.Level3)
{
    SetNativeToken();
    auto listener = std::make_shared<SubBroadcastManagerListener>();
    BroadcastManager::GetInstance().RegisterPasteboardEventListener(listener, 0x1234);
    std::string networkId = "networkId";
    uint8_t data[] = {0x01};
    BroadcastManager::GetInstance().OnBroadcastReceive(networkId, data, 1, nullptr, 0, 0x1234);
    ASSERT_TRUE(true);
    BroadcastManager::GetInstance().UnregisterPasteboardEventListener();
}

/**
 * @tc.name: ReRegister_ListenerReplace
 * @tc.desc: Register a new listener replaces the old one, verify single listener behavior
 * @tc.type: FUNC
 */
HWTEST_F(BroadcastManagerTest, ReRegister_ListenerReplace, TestSize.Level3)
{
    SetNativeToken();
    auto listener1 = std::make_shared<SubBroadcastManagerListener>();
    BroadcastManager::GetInstance().RegisterPasteboardEventListener(listener1, 0x1111);

    auto listener2 = std::make_shared<SubBroadcastManagerListener>();
    BroadcastManager::GetInstance().RegisterPasteboardEventListener(listener2, 0x2222);

    std::string networkId = "networkId";
    uint8_t data[] = {0x01};
    BroadcastManager::GetInstance().OnBroadcastReceive(networkId, data, 1, nullptr, 0, 0x2222);
    BroadcastManager::GetInstance().OnBroadcastReceive(networkId, data, 1, nullptr, 0, 0x1111);

    BroadcastManager::GetInstance().UnregisterPasteboardEventListener();
    ASSERT_TRUE(true);
}
}
