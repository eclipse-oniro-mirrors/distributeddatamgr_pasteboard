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
 * @tc.name: NeedSyncTopEvent001
 * @tc.desc: NeedSyncTopEvent
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(DistributedClipPreSyncTest, NeedSyncTopEvent001, TestSize.Level0)
{
    ClipPlugin::GlobalEvent event;
    DistributedClip::GetInstance().SaveTopEvent(event);
    bool result = DistributedClip::GetInstance().NeedSyncTopEvent();
    EXPECT_FALSE(result);
    auto currTime =
        static_cast<uint64_t>(duration_cast<milliseconds>((system_clock::now()).time_since_epoch()).count());
    event.expiration = currTime + DistributedClip::EXPIRATION_INTERVAL;
    DistributedClip::GetInstance().SaveTopEvent(event);
    result = DistributedClip::GetInstance().NeedSyncTopEvent();
    EXPECT_FALSE(result);
    event.deviceId = DMAdapter::GetInstance().GetLocalNetworkId();
    DistributedClip::GetInstance().SaveTopEvent(event);
    result = DistributedClip::GetInstance().NeedSyncTopEvent();
    EXPECT_FALSE(result);
    event.deviceId = "test";
    DistributedClip::GetInstance().SaveTopEvent(event);
    result = DistributedClip::GetInstance().NeedSyncTopEvent();
    EXPECT_TRUE(result);
    ClipPara::GetInstance().SetPullEvent(true);
    result = DistributedClip::GetInstance().NeedSyncTopEvent();
    EXPECT_FALSE(result);
    ClipPlugin::PreSyncCallback callback;
    DistributedClip::GetInstance().RegisterPreSyncCallback(callback);
    ClipPlugin::PreSyncMonitorCallback monitorCallback;
    DistributedClip::GetInstance().RegisterPreSyncMonitorCallback(monitorCallback);
    DistributedClip::GetInstance().SendPreSyncEvent(0);
}

/**
 * @tc.name: NeedSyncTopEvent002
 * @tc.desc: NeedSyncTopEvent
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(DistributedClipPreSyncTest, NeedSyncTopEvent002, TestSize.Level0)
{
    auto currTime =
        static_cast<uint64_t>(duration_cast<milliseconds>((system_clock::now()).time_since_epoch()).count());
    ClipPlugin::GlobalEvent event;
    event.isDelay = false;
    event.deviceId = "test";
    event.expiration = currTime + DistributedClip::EXPIRATION_INTERVAL;
    ClipPara::GetInstance().SetPullEvent(false);
    DistributedClip::GetInstance().SaveTopEvent(event);
    auto result = DistributedClip::GetInstance().NeedSyncTopEvent();
    EXPECT_TRUE(result);
}

/**
 * @tc.name: NeedSyncTopEvent003
 * @tc.desc: NeedSyncTopEvent
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(DistributedClipPreSyncTest, NeedSyncTopEvent003, TestSize.Level0)
{
    auto currTime =
        static_cast<uint64_t>(duration_cast<milliseconds>((system_clock::now()).time_since_epoch()).count());
    ClipPlugin::GlobalEvent event;
    event.isDelay = true;
    DistributedClip::GetInstance().SaveTopEvent(event);
    auto result = DistributedClip::GetInstance().NeedSyncTopEvent();
    EXPECT_FALSE(result);
}


/**
 * @tc.name: PreSyncTopEvent001
 * @tc.desc: PreSyncTopEvent
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(DistributedClipPreSyncTest, PreSyncTopEvent001, TestSize.Level0)
{
    ClipPlugin::GlobalEvent event;
    DistributedClip::GetInstance().SaveTopEvent(event);
    DistributedClip::GetInstance().PreSyncTopEvent(0);
    auto currTime =
        static_cast<uint64_t>(duration_cast<milliseconds>((system_clock::now()).time_since_epoch()).count());
    event.expiration = currTime + DistributedClip::EXPIRATION_INTERVAL;
    DistributedClip::GetInstance().SaveTopEvent(event);
    DistributedClip::GetInstance().PreSyncTopEvent(0);
    event.deviceId = "test";
    event.expiration = currTime - 100;
    DistributedClip::GetInstance().SaveTopEvent(event);
    DistributedClip::GetInstance().PreSyncTopEvent(0);
    event.expiration = currTime + DistributedClip::EXPIRATION_INTERVAL;
    event.deviceId = DMAdapter::GetInstance().GetLocalNetworkId();
    DistributedClip::GetInstance().SaveTopEvent(event);
    DistributedClip::GetInstance().PreSyncTopEvent(0);
    event.deviceId = "test";
    event.user = 1;
    DistributedClip::GetInstance().SaveTopEvent(event);
    DistributedClip::GetInstance().PreSyncTopEvent(0);
    event.user = 0;
    ClipPara::GetInstance().SetPullEvent(true);
    DistributedClip::GetInstance().SaveTopEvent(event);
    DistributedClip::GetInstance().PreSyncTopEvent(0);
    ClipPara::GetInstance().SetPullEvent(false);
    DistributedClip::GetInstance().PreSyncTopEvent(0);
    std::shared_ptr<PreSyncInfo> preSyncInfo =
        DistributedClip::GetInstance().GetPreSyncInProgressByUser(event.user, true);
    EXPECT_NE(preSyncInfo, nullptr);
    int32_t seqId = 123;
}

/**
 * @tc.name: CheckPreSyncInfoAndDoPreSync001
 * @tc.desc: CheckPreSyncInfoAndDoPreSync
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(DistributedClipPreSyncTest, CheckPreSyncInfoAndDoPreSync001, TestSize.Level0)
{
    ClipPlugin::GlobalEvent event;
    event.deviceId = "test";
    auto currTime =
        static_cast<uint64_t>(duration_cast<milliseconds>((system_clock::now()).time_since_epoch()).count());
    event.expiration = currTime + DistributedClip::EXPIRATION_INTERVAL;
    event.user = 0;
    event.seqId = 3;
    std::shared_ptr<PreSyncInfo> preSyncInfo =
        DistributedClip::GetInstance().GetPreSyncInProgressByUser(event.user);
    EXPECT_NE(preSyncInfo, nullptr);
    bool isNeedP2p = false;
    preSyncInfo->isPasting = true;
    DistributedClip::GetInstance().CheckPreSyncInfoAndDoPreSync(0, event, isNeedP2p);
    preSyncInfo->isPasting = false;
    event.dataType = {MIMETYPE_TEXT_PLAIN, MIMETYPE_TEXT_URI, "UNKNOWN"};
    DistributedClip::GetInstance().CheckPreSyncInfoAndDoPreSync(0, event, isNeedP2p);
    preSyncInfo->userId = 0;
    EXPECT_NE(preSyncInfo->preSyncRunning, nullptr);
    std::shared_ptr<PreSyncCounter> counter = std::make_shared<PreSyncCounter>();
    EXPECT_NE(counter, nullptr);
    counter->counter = 3;
    preSyncInfo->preSyncRunning->preSyncCounterMap.insert(std::make_pair(event.deviceId, counter));
    DistributedClip::GetInstance().CheckPreSyncInfoAndDoPreSync(0, event, isNeedP2p);
    preSyncInfo->preSyncRunning->preSyncCounterMap.clear();
    preSyncInfo->preSyncRunning->isSyncing = true;
    preSyncInfo->preSyncRunning->deviceId = event.deviceId;
    preSyncInfo->preSyncRunning->seqId = event.seqId;
    DistributedClip::GetInstance().CheckPreSyncInfoAndDoPreSync(0, event, isNeedP2p);
}

/**
 * @tc.name: DoPreSyncPull001
 * @tc.desc: DoPreSyncPull
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(DistributedClipPreSyncTest, DoPreSyncPull001, TestSize.Level0)
{
    ClipPlugin::GlobalEvent event;
    event.deviceId = "test";
    auto currTime =
        static_cast<uint64_t>(duration_cast<milliseconds>((system_clock::now()).time_since_epoch()).count());
    event.expiration = currTime + DistributedClip::EXPIRATION_INTERVAL;
    event.deviceId = DMAdapter::GetInstance().GetLocalNetworkId();
    event.user = 0;
    int32_t result = DistributedClip::GetInstance().DoPreSyncPull(nullptr, event);
    ASSERT_NE(result, ERR_OK);
    std::shared_ptr<PreSyncRunning> preSyncRunning = std::make_shared<PreSyncRunning>();
    EXPECT_NE(preSyncRunning, nullptr);
    result = DistributedClip::GetInstance().DoPreSyncPull(preSyncRunning, event);
    ASSERT_NE(result, 0);
}

/**
 * @tc.name: ProcessPreSyncFinish001
 * @tc.desc: ProcessPreSyncFinish
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(DistributedClipPreSyncTest, ProcessPreSyncFinish001, TestSize.Level0)
{
    std::string deviceId = "testDeviceId";
    std::shared_ptr<PreSyncFinishInfo> finishInfo = std::make_shared<PreSyncFinishInfo>(1, 0, deviceId);
    DistributedClip::GetInstance().PreSyncFinish(finishInfo);
    std::shared_ptr<PreSyncInfo> preSyncInfo = DistributedClip::GetInstance().GetPreSyncInProgressByUser(0, false);
    ASSERT_NE(preSyncInfo, nullptr);
    preSyncInfo->userId = 0;
    DistributedClip::GetInstance().ProcessPreSyncFinish(finishInfo);
    preSyncInfo->preSyncRunning = std::make_shared<PreSyncRunning>();
    ASSERT_NE(preSyncInfo->preSyncRunning, nullptr);
    preSyncInfo->preSyncRunning->deviceId = "testDeviceId";
    preSyncInfo->preSyncRunning->seqId = 1;
    DistributedClip::GetInstance().ProcessPreSyncFinish(finishInfo);
    preSyncInfo->preSyncRunning->isSyncing = true;
    preSyncInfo->userId = 0;
    ClipPlugin::GlobalEvent event;
    event.deviceId = "testDeviceId";
    event.seqId = 1;
    event.user = 0;
    DistributedClip::GetInstance().SaveTopEvent(event);
    DistributedClip::GetInstance().ProcessPreSyncFinish(finishInfo);
    EXPECT_FALSE(preSyncInfo->preSyncRunning->isSyncing);
    preSyncInfo->preSyncRunning->isSyncing = true;
    event.user = 1;
    DistributedClip::GetInstance().SaveTopEvent(event);
    DistributedClip::GetInstance().ProcessPreSyncFinish(finishInfo);
    EXPECT_FALSE(preSyncInfo->preSyncRunning->isSyncing);
    event.seqId = 2;
    event.user = 0;
    DistributedClip::GetInstance().SaveTopEvent(event);
    DistributedClip::GetInstance().ProcessPreSyncFinish(finishInfo);
    EXPECT_FALSE(preSyncInfo->preSyncRunning->isSyncing);
    event.seqId = 1;
    event.deviceId = "testDeviceId123";
    DistributedClip::GetInstance().SaveTopEvent(event);
    DistributedClip::GetInstance().ProcessPreSyncFinish(finishInfo);
    EXPECT_FALSE(preSyncInfo->preSyncRunning->isSyncing);
    event.deviceId = "testDeviceId";
    DistributedClip::GetInstance().SaveTopEvent(event);
    preSyncInfo->preSyncRunning->isSyncing = true;
    finishInfo->seqId = 2;
    DistributedClip::GetInstance().ProcessPreSyncFinish(finishInfo);
    EXPECT_TRUE(preSyncInfo->preSyncRunning->isSyncing);
    preSyncInfo->preSyncRunning->isSyncing = true;
    finishInfo->seqId = 1;
    finishInfo->deviceId = "testDeviceId123";
    DistributedClip::GetInstance().ProcessPreSyncFinish(finishInfo);
    EXPECT_TRUE(preSyncInfo->preSyncRunning->isSyncing);
}

/**
 * @tc.name: ClearPreSyncResource001
 * @tc.desc: ClearPreSyncResource
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(DistributedClipPreSyncTest, ClearPreSyncResource001, TestSize.Level0)
{
    uint64_t currTime =
        static_cast<uint64_t>(duration_cast<seconds>((system_clock::now()).time_since_epoch()).count());
    int32_t userId = 5;
    DistributedClip::GetInstance().preSyncMap_.insert(std::make_pair(userId, nullptr));
    std::string networkId = "testDeviceId";
    std::shared_ptr<PreSyncInfo> preSyncInfo = DistributedClip::GetInstance().GetPreSyncInProgressByUser(0, false);
    ASSERT_NE(preSyncInfo, nullptr);
    preSyncInfo->userId = 0;
    DistributedClip::GetInstance().ClearPreSyncResource();

    preSyncInfo->preSyncRunning = std::make_shared<PreSyncRunning>();
    ASSERT_NE(preSyncInfo->preSyncRunning, nullptr);
    preSyncInfo->preSyncRunning->deviceId = networkId;
    preSyncInfo->preSyncRunning->seqId = 1;
    preSyncInfo->preSyncRunning->isSyncing = false;
    preSyncInfo->preSyncRunning->lastCopySeconds = currTime + 10;
    std::shared_ptr<PreSyncCounter> preSyncCounter = std::make_shared<PreSyncCounter>();
    ASSERT_NE(preSyncCounter, nullptr);
    preSyncCounter->lastCopySeconds = currTime + 10;
    preSyncCounter->counter = 1;
    preSyncInfo->preSyncRunning->preSyncCounterMap.insert(std::make_pair(networkId, preSyncCounter));
    std::string strNullPointer = "nullpointer";
    preSyncInfo->preSyncRunning->preSyncCounterMap.insert(std::make_pair(strNullPointer, nullptr));
    DistributedClip::GetInstance().ClearPreSyncResource();
    preSyncCounter->lastCopySeconds = 0;
    DistributedClip::GetInstance().ClearPreSyncResource();
    ASSERT_EQ(preSyncInfo->preSyncRunning->preSyncCounterMap.size(), 0);

    preSyncInfo->preSyncRunning->lastCopySeconds = 0;
    DistributedClip::GetInstance().ClearPreSyncResource();
    preSyncInfo = DistributedClip::GetInstance().GetPreSyncInProgressByUser(0, true);
    ASSERT_EQ(preSyncInfo->preSyncRunning, nullptr);
}

/**
 * @tc.name: ClearPreSyncCounterTest001
 * @tc.desc: ClearPreSyncCounter
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(DistributedClipPreSyncTest, ClearPreSyncCounterTest001, TestSize.Level0)
{
    std::string networkId = "testDeviceId";
    DistributedClip::GetInstance().ClearPreSyncCounter(networkId, 0);
    std::shared_ptr<PreSyncInfo> preSyncInfo = DistributedClip::GetInstance().GetPreSyncInProgressByUser(0, false);
    ASSERT_NE(preSyncInfo, nullptr);
    preSyncInfo->userId = 0;
    DistributedClip::GetInstance().ClearPreSyncCounter(networkId, 0);
    preSyncInfo->preSyncRunning = std::make_shared<PreSyncRunning>();
    ASSERT_NE(preSyncInfo->preSyncRunning, nullptr);
    preSyncInfo->preSyncRunning->deviceId = networkId;
    preSyncInfo->preSyncRunning->seqId = 1;
    preSyncInfo->preSyncRunning->isSyncing = false;
    preSyncInfo->preSyncRunning->lastCopySeconds = 0;
    DistributedClip::GetInstance().ClearPreSyncCounter(networkId, 0);
    std::shared_ptr<PreSyncCounter> preSyncCounter = std::make_shared<PreSyncCounter>();
    ASSERT_NE(preSyncCounter, nullptr);
    preSyncCounter->lastCopySeconds = 0;
    preSyncCounter->counter = 1;
    preSyncInfo->preSyncRunning->preSyncCounterMap.insert(std::make_pair(networkId, preSyncCounter));
    DistributedClip::GetInstance().ClearPreSyncCounter(networkId, 0);
    ASSERT_EQ(preSyncCounter->counter, 0);
}

/**
 * @tc.name: UpdateLastBroadcastTimeForPreSyncTest001
 * @tc.desc: UpdateLastBroadcastTimeForPreSync
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(DistributedClipPreSyncTest, UpdateLastBroadcastTimeForPreSyncTest001, TestSize.Level0)
{
    std::string networkId = "testDeviceId";
    DistributedClip::GetInstance().UpdateLastBroadcastTimeForPreSync(0, networkId);
    DistributedClip::GetInstance().AddPreSyncMonitor(0, networkId);
    std::shared_ptr<PreSyncInfo> preSyncInfo = DistributedClip::GetInstance().GetPreSyncInProgressByUser(0, false);
    ASSERT_NE(preSyncInfo, nullptr);
    preSyncInfo->userId = 0;
    DistributedClip::GetInstance().UpdateLastBroadcastTimeForPreSync(0, networkId);
    preSyncInfo->preSyncRunning = std::make_shared<PreSyncRunning>();
    ASSERT_NE(preSyncInfo->preSyncRunning, nullptr);
    preSyncInfo->preSyncRunning->deviceId = networkId;
    preSyncInfo->preSyncRunning->seqId = 1;
    preSyncInfo->preSyncRunning->isSyncing = false;
    preSyncInfo->preSyncRunning->lastCopySeconds = 0;
    DistributedClip::GetInstance().UpdateLastBroadcastTimeForPreSync(0, networkId);
    ASSERT_NE(preSyncInfo->preSyncRunning->lastCopySeconds, 0);
    std::shared_ptr<PreSyncCounter> preSyncCounter = std::make_shared<PreSyncCounter>();
    ASSERT_NE(preSyncCounter, nullptr);
    preSyncCounter->lastCopySeconds = 0;
    preSyncCounter->counter = 1;
    preSyncInfo->preSyncRunning->preSyncCounterMap.insert(std::make_pair(networkId, preSyncCounter));
    DistributedClip::GetInstance().UpdateLastBroadcastTimeForPreSync(0, networkId);
    ASSERT_NE(preSyncCounter->lastCopySeconds, 0);
    std::string strNullPointer = "nullpointer";
    preSyncInfo->preSyncRunning->preSyncCounterMap.insert(std::make_pair(strNullPointer, nullptr));
    DistributedClip::GetInstance().UpdateLastBroadcastTimeForPreSync(0, strNullPointer);
}

/**
 * @tc.name: IsPreSyncCountGreaterThresholdTest001
 * @tc.desc: IsPreSyncCountGreaterThreshold
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(DistributedClipPreSyncTest, IsPreSyncCountGreaterThresholdTest001, TestSize.Level0)
{
    std::string networkId = "testDeviceId";
    bool result = DistributedClip::GetInstance().IsPreSyncCountGreaterThreshold(nullptr, networkId);
    EXPECT_FALSE(result);
    std::shared_ptr<PreSyncRunning> preSyncRunning = std::make_shared<PreSyncRunning>();
    ASSERT_NE(preSyncRunning, nullptr);
    preSyncRunning->deviceId = networkId;
    preSyncRunning->seqId = 1;
    preSyncRunning->isSyncing = false;
    preSyncRunning->lastCopySeconds = 0;
    result = DistributedClip::GetInstance().IsPreSyncCountGreaterThreshold(preSyncRunning, networkId);
    EXPECT_FALSE(result);
    std::string strNullPointer = "nullpointer";
    preSyncRunning->preSyncCounterMap.insert(std::make_pair(strNullPointer, nullptr));
    result = DistributedClip::GetInstance().IsPreSyncCountGreaterThreshold(preSyncRunning, strNullPointer);
    EXPECT_FALSE(result);
    std::shared_ptr<PreSyncCounter> preSyncCounter = std::make_shared<PreSyncCounter>();
    ASSERT_NE(preSyncCounter, nullptr);
    preSyncCounter->lastCopySeconds = 0;
    preSyncCounter->counter = 1;
    preSyncRunning->preSyncCounterMap.insert(std::make_pair(networkId, preSyncCounter));
    result = DistributedClip::GetInstance().IsPreSyncCountGreaterThreshold(preSyncRunning, networkId);
    EXPECT_FALSE(result);
    preSyncCounter->counter = 3;
    result = DistributedClip::GetInstance().IsPreSyncCountGreaterThreshold(preSyncRunning, networkId);
    EXPECT_TRUE(result);
}

/**
 * @tc.name: AddPreSyncCounterTest001
 * @tc.desc: AddPreSyncCounter
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(DistributedClipPreSyncTest, AddPreSyncCounterTest001, TestSize.Level0)
{
    std::string networkId = "testDeviceId";
    DistributedClip::GetInstance().AddPreSyncCounter(nullptr);
    std::shared_ptr<PreSyncRunning> preSyncRunning = std::make_shared<PreSyncRunning>();
    ASSERT_NE(preSyncRunning, nullptr);
    preSyncRunning->deviceId = networkId;
    preSyncRunning->seqId = 1;
    preSyncRunning->isSyncing = false;
    preSyncRunning->lastCopySeconds = 0;
    std::shared_ptr<PreSyncCounter> counter = nullptr;
    preSyncRunning->preSyncCounterMap.insert(std::make_pair(preSyncRunning->deviceId, counter));
    DistributedClip::GetInstance().AddPreSyncCounter(preSyncRunning);
    auto preSyncCounterIter = preSyncRunning->preSyncCounterMap.find(preSyncRunning->deviceId);
    ASSERT_NE(preSyncCounterIter, preSyncRunning->preSyncCounterMap.end());
    ASSERT_NE(preSyncCounterIter->second, nullptr);
    ASSERT_EQ(preSyncCounterIter->second->counter, 1);
    DistributedClip::GetInstance().AddPreSyncCounter(preSyncRunning);
    ASSERT_EQ(preSyncCounterIter->second->counter, 2);
}

/**
 * @tc.name: CheckAndWaitPreSyncFinishTest001
 * @tc.desc: CheckAndWaitPreSyncFinish
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(DistributedClipPreSyncTest, CheckAndWaitPreSyncFinishTest001, TestSize.Level0)
{
    ClipPlugin::GlobalEvent event;
    event.deviceId = "testDeviceId";
    event.user = 5;
    event.seqId = 1;
    std::shared_ptr<PreSyncInfo> preSyncInfo = DistributedClip::GetInstance().CheckAndWaitPreSyncFinish(event);
    ASSERT_NE(preSyncInfo, nullptr);
    std::shared_ptr<PreSyncRunning> preSyncRunning = std::make_shared<PreSyncRunning>();
    ASSERT_NE(preSyncRunning, nullptr);
    preSyncRunning->deviceId = event.deviceId;
    preSyncRunning->seqId = 2;
    preSyncRunning->isSyncing = true;
    preSyncRunning->lastCopySeconds = 0;
    preSyncInfo->preSyncRunning = preSyncRunning;
    preSyncInfo = DistributedClip::GetInstance().CheckAndWaitPreSyncFinish(event);
    ASSERT_NE(preSyncInfo, nullptr);
    preSyncRunning->seqId = 1;
    preSyncRunning->deviceId = "testDeviceId123";
    preSyncInfo = DistributedClip::GetInstance().CheckAndWaitPreSyncFinish(event);
    ASSERT_NE(preSyncInfo, nullptr);
    preSyncRunning->deviceId = event.deviceId;
    preSyncInfo = DistributedClip::GetInstance().CheckAndWaitPreSyncFinish(event);
    ASSERT_NE(preSyncInfo, nullptr);
    DistributedClip::GetInstance().SaveTopEvent(event);
    DistributedClip::GetInstance().SetTopEventPullFinish(event);
}
}
