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
#include <chrono>
#include <gtest/gtest.h>
#include <gmock/gmock.h>
#include <map>
#include <shared_mutex>
#include "account_test_common.h"
#include "clip_para.h"
#include "common/constant.h"
#include "distributed_clip.h"
#include "os_account_manager.h"
#include "pasteboard_hilog.h"
#include "utils.h"

namespace OHOS::MiscServices {
using namespace testing::ext;
using namespace testing;
using namespace std;
using namespace std::chrono;
class DistributedClipPreSyncTest : public testing::Test {
public:
    static void SetUpTestCase();
    static void TearDownTestCase();
    void SetUp();
    void TearDown();
};

void DistributedClipPreSyncTest::SetUpTestCase(void)
{
    AccountSA::MockTokenId("pasteboard_service");
}

void DistributedClipPreSyncTest::TearDownTestCase(void)
{
}

void DistributedClipPreSyncTest::SetUp(void)
{
}

void DistributedClipPreSyncTest::TearDown(void)
{
}

int64_t Utils::GetBootTimeMs(void)
{
    return static_cast<int64_t>(duration_cast<milliseconds>((system_clock::now()).time_since_epoch()).count());
}

int64_t Utils::GetBootTimeSeconds(void)
{
    return static_cast<int64_t>(duration_cast<seconds>((system_clock::now()).time_since_epoch()).count());
}

std::vector<Utils::Entry> Utils::Marshal(const Event &event, const std::vector<uint8_t> &data)
{
    std::vector<Entry> entries(event.frameNum);
    return entries;
}

std::vector<Utils::Entry> Utils::Marshal(const Event &event, uint32_t recordId, const std::string &utdId,
    const std::vector<uint8_t> &data)
{
    std::vector<Entry> entries(event.frameNum);
    return entries;
}

int32_t Utils::GetCurrentAccountId()
{
    std::vector<int32_t> accountIds;
    auto ret = AccountSA::OsAccountManager::QueryActiveOsAccountIds(accountIds);
    if (ret != ERR_OK || accountIds.empty()) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "query active user failed errCode=%{public}d", ret);
        return ERROR_USERID;
    }
    return accountIds.front();
}

std::string Utils::GetAllDataPrefix(const Utils::Event &event)
{
    return "";
}

std::string Utils::GetDataPrefix(const Event &event)
{
    return "";
}

bool Utils::Encode(const SendInfoBrief &sendInfoBrief, uint8_t *buf)
{
    return false;
}

int Utils::GetFrameNumFromDataKey(const std::string &key)
{
    return 0;
}

std::vector<uint8_t> Utils::Unmarshal(std::vector<Entry> &entries)
{
    std::vector<uint8_t> rawData(0);
    return rawData;
}

std::string Utils::GetStoreEventKey(const std::string &deviceId, bool isRequest)
{
    return "";
}

bool Utils::Decode(SendInfoBrief &sendInfoBrief, const uint8_t *buf, uint32_t dataLen)
{
    return false;
}

std::string Utils::AnonymousDeviceId(std::string deviceId)
{
    return "";
}

std::string Utils::GetEntryPrefix(const Event &event, uint32_t recordId, const std::string &utdId)
{
    return "";
}

uint16_t Utils::GetAccountHashByUserId(int32_t userId)
{
    return 0;
}

constexpr uint8_t BITS_PER_BYTE = 8;
void Utils::FillUidHash(uint8_t *uidHash, uint16_t accountHash)
{
    if (uidHash == nullptr) {
        return;
    }
    uidHash[0] = accountHash & 0xFF;
    uidHash[1] = (accountHash >> BITS_PER_BYTE) & 0xFF;
}

uint16_t Utils::ExtractAccountHash(const uint8_t *uidHash)
{
    if (uidHash == nullptr) {
        return 0;
    }
    return static_cast<uint16_t>(uidHash[0]) | (static_cast<uint16_t>(uidHash[1]) << BITS_PER_BYTE);
}

std::atomic<uint32_t> Utils::index_ = 0;

/**
 * @tc.name: ProcessEventTest001
 * @tc.desc: ProcessEvent
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(DistributedClipPreSyncTest, ProcessEventTest001, TestSize.Level0)
{
    std::shared_ptr<PreSyncHandler> preSyncHandler = std::make_shared<PreSyncHandler>();
    auto event = AppExecFwk::InnerEvent::Get(PreSyncHandler::MSG_START_PRESYNC_EVENT);
    EXPECT_NE(event, nullptr);
    preSyncHandler->ProcessEvent(event);
    std::shared_ptr<PreSyncFinishInfo> preSyncInfo = nullptr;
    event = AppExecFwk::InnerEvent::Get(PreSyncHandler::MSG_FINISH_PRESYNC_EVENT, preSyncInfo);
    EXPECT_NE(event, nullptr);
    preSyncHandler->ProcessEvent(event);
    event = AppExecFwk::InnerEvent::Get(PreSyncHandler::MSG_RESOURCE_CLEAN_EVENT);
    EXPECT_NE(event, nullptr);
    preSyncHandler->ProcessEvent(event);
    DistributedClip clip;
    preSyncHandler->Init(&clip);
    event = AppExecFwk::InnerEvent::Get(PreSyncHandler::MSG_START_PRESYNC_EVENT);
    EXPECT_NE(event, nullptr);
    preSyncHandler->ProcessEvent(event);
    event = AppExecFwk::InnerEvent::Get(PreSyncHandler::MSG_FINISH_PRESYNC_EVENT, preSyncInfo);
    EXPECT_NE(event, nullptr);
    preSyncHandler->ProcessEvent(event);
    std::string deviceId = "TestDeviceId";
    preSyncInfo = std::make_shared<PreSyncFinishInfo>(0, 0, deviceId);
    EXPECT_NE(preSyncInfo, nullptr);
    event = AppExecFwk::InnerEvent::Get(PreSyncHandler::MSG_FINISH_PRESYNC_EVENT, preSyncInfo);
    EXPECT_NE(event, nullptr);
    preSyncHandler->ProcessEvent(event);
    event = AppExecFwk::InnerEvent::Get(PreSyncHandler::MSG_RESOURCE_CLEAN_EVENT);
    EXPECT_NE(event, nullptr);
    preSyncHandler->ProcessEvent(event);
    preSyncHandler->SendPreSyncTask(0);
}
}
