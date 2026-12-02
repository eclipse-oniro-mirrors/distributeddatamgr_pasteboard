/*
 * Copyright (c) 2023-2026 Huawei Device Co., Ltd.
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
#include <cstdint>
#include <gtest/gtest.h>
#include <vector>

#include "clip/clip_plugin.h"
#include "clip_para.h"
#include "pasteboard_hilog.h"
#include "utils.h"

namespace OHOS::MiscServices {
using namespace testing::ext;
using namespace testing;
using namespace std::chrono;
using namespace std;
using Entry = DistributedKv::Entry;
static constexpr const char *SPLIT = "_";
constexpr size_t FRAME_NUMBER_MAX_LEN = 3;
class UtilsTest : public testing::Test {
public:
    static void SetUpTestCase();
    static void TearDownTestCase();
    void SetUp();
    void TearDown();
};

void UtilsTest::SetUpTestCase(void)
{
    PASTEBOARD_HILOGD(PASTEBOARD_MODULE_SERVICE, "SetUpTestCase");
}

void UtilsTest::TearDownTestCase(void)
{
    PASTEBOARD_HILOGD(PASTEBOARD_MODULE_SERVICE, "TearDownTestCase");
}

void UtilsTest::SetUp(void)
{
    PASTEBOARD_HILOGD(PASTEBOARD_MODULE_SERVICE, "SetUp");
}

void UtilsTest::TearDown(void)
{
    PASTEBOARD_HILOGD(PASTEBOARD_MODULE_SERVICE, "TearDown");
}

/**
 * @tc.name: GetDataKey001
 * @tc.desc: call GetDataKey(event, frame)
 * @tc.type: FUNC
 */
HWTEST_F(UtilsTest, GetDataKey001, TestSize.Level0)
{
    PASTEBOARD_HILOGD(PASTEBOARD_MODULE_SERVICE, "GetDataKey, start");
    ClipPlugin::GlobalEvent event;
    event.seqId = 10000;
    event.deviceId = "valid_deviceId_0x0001";
    event.account = "";
    event.status = ClipPlugin::EVT_NORMAL;
    uint32_t frame = duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count();
    std::string evtKey = Utils::GetDataKey(event, frame);
    ASSERT_FALSE(evtKey.empty());
    size_t count = 0;
    size_t pos = evtKey.find(SPLIT);
    ASSERT_TRUE(pos > 0);
    while (pos != string::npos) {
        count++;
        pos = evtKey.find(SPLIT, pos + 1);
    }
    EXPECT_EQ(count, 6);
    PASTEBOARD_HILOGD(PASTEBOARD_MODULE_SERVICE, "GetDataKey, end");
}

/**
 * @tc.name: GetDataPrefix001
 * @tc.desc: call GetDataPrefix(event)
 * @tc.type: FUNC
 */
HWTEST_F(UtilsTest, GetDataPrefix001, TestSize.Level0)
{
    PASTEBOARD_HILOGD(PASTEBOARD_MODULE_SERVICE, "GetDataPrefix, start");
    ClipPlugin::GlobalEvent event;
    event.seqId = 10000;
    event.deviceId = "valid_deviceId_0x0002";
    event.account = "";
    event.status = ClipPlugin::EVT_NORMAL;
    std::string evtKey = Utils::GetDataPrefix(event);
    ASSERT_FALSE(evtKey.empty());
    size_t count = 0;
    size_t pos = evtKey.find(SPLIT);
    ASSERT_TRUE(pos > 0);
    while (pos != string::npos) {
        count++;
        pos = evtKey.find(SPLIT, pos + 1);
    }
    EXPECT_EQ(count, 4);
    PASTEBOARD_HILOGD(PASTEBOARD_MODULE_SERVICE, "GetDataPrefix, end");
}

/**
 * @tc.name: GetEntryKeyTest001
 * @tc.desc: call GetEntryKey
 * @tc.type: FUNC
 */
HWTEST_F(UtilsTest, GetEntryKeyTest001, TestSize.Level0)
{
    PASTEBOARD_HILOGD(PASTEBOARD_MODULE_SERVICE, "GetEntryKeyTest001 begin");
    ClipPlugin::GlobalEvent event;
    event.seqId = 10;
    event.deviceId = "deviceId000";
    event.frameNum = 1;
    uint32_t recordId = 20;
    std::string utdId = "UTD_ID_000";
    uint32_t frame = 0;
    std::string result = Utils::GetEntryKey(event, recordId, utdId, frame);
    EXPECT_FALSE(result.empty());
    PASTEBOARD_HILOGD(PASTEBOARD_MODULE_SERVICE, "GetEntryKeyTest001 end, result=%{public}s", result.c_str());
}

/**
 * @tc.name: GetEntryPrefixTest001
 * @tc.desc: call GetEntryPrefix
 * @tc.type: FUNC
 */
HWTEST_F(UtilsTest, GetEntryPrefixTest001, TestSize.Level0)
{
    PASTEBOARD_HILOGD(PASTEBOARD_MODULE_SERVICE, "GetEntryPrefixTest001 begin");
    ClipPlugin::GlobalEvent event;
    event.seqId = 11;
    event.deviceId = "deviceId001";
    uint32_t recordId = 22;
    std::string utdId = "UTD_ID_001";
    std::string result = Utils::GetEntryPrefix(event, recordId, utdId);
    EXPECT_FALSE(result.empty());
    PASTEBOARD_HILOGD(PASTEBOARD_MODULE_SERVICE, "GetEntryPrefixTest001 end, result=%{public}s", result.c_str());
}

/**
 * @tc.name: GetAllDataPrefix001
 * @tc.desc: call GetAllDataPrefix(event)
 * @tc.type: FUNC
 */
HWTEST_F(UtilsTest, GetAllDataPrefix001, TestSize.Level0)
{
    PASTEBOARD_HILOGD(PASTEBOARD_MODULE_SERVICE, "GetAllDataPrefix, start");
    ClipPlugin::GlobalEvent event;
    event.deviceId = "valid_deviceId_0x0003";
    event.account = "";
    event.status = ClipPlugin::EVT_NORMAL;
    std::string evtKey = Utils::GetAllDataPrefix(event);
    ASSERT_FALSE(evtKey.empty());
    size_t count = 0;
    size_t pos = evtKey.find(SPLIT);
    ASSERT_TRUE(pos > 0);
    while (pos != string::npos) {
        count++;
        pos = evtKey.find(SPLIT, pos + 1);
    }
    EXPECT_EQ(count, 3);
    PASTEBOARD_HILOGD(PASTEBOARD_MODULE_SERVICE, "GetAllDataPrefix, end");
}

/**
 * @tc.name: SendInfoBrief001
 * @tc.desc: SendInfoBrief encode and decode
 * @tc.type: FUNC
 */
HWTEST_F(UtilsTest, SendInfoBrief001, TestSize.Level0)
{
    PASTEBOARD_HILOGD(PASTEBOARD_MODULE_SERVICE, "SendInfoBrief001, start");
    ClipPara::SendInfoBrief sendInfoBrief;
    sendInfoBrief.seqId = 65535;
    sendInfoBrief.dataDescription = 100;

    std::vector<uint8_t> rawData(ClipPara::MessageLen::LENGTH_DEFAULT);
    Utils::Encode(sendInfoBrief, &rawData[0]);
    ClipPara::SendInfoBrief sendInfoBrief1;
    Utils::Decode(sendInfoBrief1, &rawData[0], ClipPara::MessageLen::LENGTH_DEFAULT);
    EXPECT_EQ(sendInfoBrief1.seqId, sendInfoBrief.seqId);
    EXPECT_EQ(sendInfoBrief1.dataDescription, sendInfoBrief.dataDescription);

    PASTEBOARD_HILOGD(PASTEBOARD_MODULE_SERVICE, "SendInfoBrief001, end");
}

/**
 * @tc.name: GetFrameNumFromDataKey001
 * @tc.desc: SendInfoBrief encode and decode
 * @tc.type: FUNC
 */
HWTEST_F(UtilsTest, GetFrameNumFromDataKey001, TestSize.Level0)
{
    PASTEBOARD_HILOGD(PASTEBOARD_MODULE_SERVICE, "GetFrameNumFromDataKey001, start");
    ClipPlugin::GlobalEvent event;
    event.seqId = 10000;
    event.deviceId = "testDeviceId";
    event.account = "";
    event.status = ClipPlugin::EVT_NORMAL;
    event.frameNum = 10;
    std::string dataKey = Utils::GetDataKey(event, 0);
    ASSERT_FALSE(dataKey.empty());
    auto frameNum = Utils::GetFrameNumFromDataKey(dataKey);
    ASSERT_EQ(frameNum, event.frameNum);
    PASTEBOARD_HILOGD(PASTEBOARD_MODULE_SERVICE, "GetFrameNumFromDataKey001, end");
}

/**
 * @tc.name  : Unmarshal001
 * @tc.number: Unmar shal
 * @tc.desc  : Test when no entries are provided, Unmarshal should return empty data
 */
HWTEST_F(UtilsTest, Unmarshal, TestSize.Level0)
{
    std::vector<Entry> entries;

    std::vector<uint8_t> result = Utils::Unmarshal(entries);

    ASSERT_TRUE(result.empty());
}

/**
 * @tc.name  : GetFrameNumFromDataKey001
 * @tc.number: GetFrameNumFromDataKey001
 * @tc.desc  : GetFrameNumFromDataKey There's data
 */
HWTEST_F(UtilsTest, UtilsTest_GetFrameNumFromDataKey001_Test, TestSize.Level0)
{
    Utils utils;
    std::string key = "key_1_3";
    int expected = 0;
    int actual = utils.GetFrameNumFromDataKey(key);
    EXPECT_EQ(expected, actual);
}

/**
 * @tc.name  : GetFrameNumFromDataKey002
 * @tc.number: GetFrameNumFromDataKey002
 * @tc.desc  : Test when no entries are provided, UtilsTest_GetFrameNumFromDataKey should return empty data
 */
HWTEST_F(UtilsTest, UtilsTest_GetFrameNumFromDataKey002_Test, TestSize.Level0)
{
    Utils utils;
    std::string key = "";
    int expected = 0;
    int actual = utils.GetFrameNumFromDataKey(key);
    EXPECT_EQ(expected, actual);
}

/**
 * @tc.name  : SortEntries001
 * @tc.number: SortEntries001
 * @tc.desc  : Test when no entries are provided, SortEntries should return empty data
 */
HWTEST_F(UtilsTest, SortEntriesTest001, TestSize.Level0)
{
    Utils utils;
    std::vector<Entry> entries;
    utils.SortEntries(entries);
    ASSERT_TRUE(entries.empty());
}

/**
 * @tc.name  : uint8_t_WriteTest
 * @tc.number: uint8_t WriteTest
 * @tc.desc  : Test scenario where offset + sizeof(value) > size
 */
HWTEST_F(UtilsTest, uint8_t_WriteTest, TestSize.Level0)
{
    uint8_t buf[8] = {0};
    size_t size = 7;
    size_t offset = 7;
    uint8_t value = 3;

    EXPECT_FALSE(Utils::Write(buf, size, offset, value));
}

/**
 * @tc.name  : uint16_t WriteTest
 * @tc.number: uint16_t WriteTest
 * @tc.desc  : Test scenario where offset + sizeof(value) > size
 */
HWTEST_F(UtilsTest, uint16_t_WriteTest, TestSize.Level0)
{
    uint8_t buf[8] = {0};
    size_t size = 7;
    size_t offset = 7;
    uint16_t value = 2;

    EXPECT_FALSE(Utils::Write(buf, size, offset, value));
}

/**
 * @tc.name  : uint8_t Write ReadTest
 * @tc.number: uint8_t Write ReadTest
 * @tc.desc  : Test scenario where offset + sizeof(value) > size
 */
HWTEST_F(UtilsTest, uint8_t_Write_ReadTest, TestSize.Level0)
{
    uint8_t buf[8] = {0};
    size_t size = 7;
    size_t offset = 7;
    uint8_t value = 3;

    Utils utils;
    EXPECT_FALSE(utils.Read(buf, size, offset, value));
}

/**
 * @tc.name  : uint16_t Write ReadTest
 * @tc.number: uint16_t Write ReadTest
 * @tc.desc  : Test scenario where offset + sizeof(value) > size
 */
HWTEST_F(UtilsTest, uint16_t_Write_ReadTest, TestSize.Level0)
{
    uint8_t buf[8] = {0};
    size_t size = 7;
    size_t offset = 7;
    uint16_t value = 3;

    Utils utils;
    EXPECT_FALSE(utils.Read(buf, size, offset, value));
}

/**
 * @tc.name: IsDigitTest001
 * @tc.desc: Test IsDigit with non-digit string
 * @tc.type: FUNC
 */
HWTEST_F(UtilsTest, IsDigitTest001, TestSize.Level0)
{
    Utils utils;
    std::string s = "test";
    ASSERT_FALSE(utils.IsDigit(s));
}

/**
 * @tc.name: IsDigitTest002
 * @tc.desc: Test IsDigit with digit string
 * @tc.type: FUNC
 */
HWTEST_F(UtilsTest, IsDigitTest002, TestSize.Level0)
{
    Utils utils;
    std::string s = "1";
    ASSERT_TRUE(utils.IsDigit(s));
}

/**
 * @tc.name: GetFrameNumFromDataKeyTest001
 * @tc.desc: Test GetFrameNumFromDataKey with empty string
 * @tc.type: FUNC
 */
HWTEST_F(UtilsTest, GetFrameNumFromDataKeyTest001, TestSize.Level0)
{
    Utils utils;
    std::string key = "";
    EXPECT_EQ(Utils::GetFrameNumFromDataKey(key), 0);
}

/**
 * @tc.name: GetFrameNumFromDataKeyTest002
 * @tc.desc: Test GetFrameNumFromDataKey without SPLIT string
 * @tc.type: FUNC
 */
HWTEST_F(UtilsTest, GetFrameNumFromDataKeyTest002, TestSize.Level0)
{
    Utils utils;
    std::string key = "test";
    EXPECT_EQ(Utils::GetFrameNumFromDataKey(key), 0);
}

/**
 * @tc.name: GetFrameNumFromDataKeyTest003
 * @tc.desc: Test GetFrameNumFromDataKey without frame
 * @tc.type: FUNC
 */
HWTEST_F(UtilsTest, GetFrameNumFromDataKeyTest003, TestSize.Level0)
{
    Utils utils;
    std::string key =  "prefix_suffix";
    EXPECT_EQ(Utils::GetFrameNumFromDataKey(key), 0);
}

/**
 * @tc.name: GetFrameNumFromDataKeyTest004
 * @tc.desc: Test GetFrameNumFromDataKey with SPLIT and non-frame
 * @tc.type: FUNC
 */
HWTEST_F(UtilsTest, GetFrameNumFromDataKeyTest004, TestSize.Level0)
{
    Utils utils;
    std::string key =  "prefix__suffix";
    EXPECT_EQ(Utils::GetFrameNumFromDataKey(key), 0);
}

/**
 * @tc.name: GetFrameNumFromDataKeyTest005
 * @tc.desc: Test GetFrameNumFromDataKey with long frame
 * @tc.type: FUNC
 */
HWTEST_F(UtilsTest, GetFrameNumFromDataKeyTest005, TestSize.Level0)
{
    Utils utils;
    std::string longNumber(FRAME_NUMBER_MAX_LEN + 1, '1');
    std::string key =  std::string("prefix_") + longNumber;
    EXPECT_EQ(Utils::GetFrameNumFromDataKey(key), 0);
}

/**
 * @tc.name: GetFrameNumFromDataKeyTest006
 * @tc.desc: Test GetFrameNumFromDataKey with non-digit frame
 * @tc.type: FUNC
 */
HWTEST_F(UtilsTest, GetFrameNumFromDataKeyTest006, TestSize.Level0)
{
    Utils utils;
    std::string key =  "prefix_123a";
    EXPECT_EQ(Utils::GetFrameNumFromDataKey(key), 0);
}

/**
 * @tc.name: GetFrameNumFromDataKeyTest007
 * @tc.desc: Test GetFrameNumFromDataKey with non-digit frame
 * @tc.type: FUNC
 */
HWTEST_F(UtilsTest, GetFrameNumFromDataKeyTest007, TestSize.Level0)
{
    Utils utils;
    std::string key =  "prefix_prefix_suffix_123";
    EXPECT_EQ(Utils::GetFrameNumFromDataKey(key), 123);
}

/**
 * @tc.name: GetFrameNumFromDataKeyTest008
 * @tc.desc: Test GetFrameNumFromDataKey with long digit frame
 * @tc.type: FUNC
 */
HWTEST_F(UtilsTest, GetFrameNumFromDataKeyTest008, TestSize.Level0)
{
    Utils utils;
    std::string key =  "prefix_prefix_suffix_1234";
    EXPECT_EQ(Utils::GetFrameNumFromDataKey(key), 0);
}

/**
 * @tc.name: SplitTest001
 * @tc.desc: Test Split with empty string
 * @tc.type: FUNC
 */
HWTEST_F(UtilsTest, SplitTest001, TestSize.Level0)
{
    Utils utils;
    std::string source = "";
    std::vector<std::string> result = Utils::Split(source, "_");
    ASSERT_EQ(result.size(), 1);
    EXPECT_EQ(result[0], "");
}

/**
 * @tc.name: SplitTest002
 * @tc.desc: Test Split with empty string
 * @tc.type: FUNC
 */
HWTEST_F(UtilsTest, SplitTest002, TestSize.Level0)
{
    Utils utils;
    std::string source = "abc123";
    std::vector<std::string> result = Utils::Split(source, "_");
    ASSERT_EQ(result.size(), 1);
    EXPECT_EQ(result[0], "abc123");
}

/**
 * @tc.name: SplitTest003
 * @tc.desc: Test Split with empty string
 * @tc.type: FUNC
 */
HWTEST_F(UtilsTest, SplitTest003, TestSize.Level0)
{
    Utils utils;
    std::string source = "_a__bc___def_ghi___";
    std::vector<std::string> result = Utils::Split(source, "_");
    std::vector<std::string> expected{"a", "bc", "def", "ghi", ""};
    EXPECT_EQ(result, expected);
}

/**
 * @tc.name: SendInfoBrief_AccountHash_EncodeDecode
 * @tc.desc: Encode and Decode with accountHash field (LENGTH_DEFAULT=7)
 * @tc.type: FUNC
 */
HWTEST_F(UtilsTest, SendInfoBrief_AccountHash_EncodeDecode, TestSize.Level0)
{
    ClipPara::SendInfoBrief sendInfoBrief;
    sendInfoBrief.seqId = 12345;
    sendInfoBrief.dataDescription = 0x15;
    sendInfoBrief.dataSize = 10;
    sendInfoBrief.version = 1;
    sendInfoBrief.accountHash = 0xAABB;

    std::vector<uint8_t> rawData(ClipPara::MessageLen::LENGTH_DEFAULT);
    ASSERT_TRUE(Utils::Encode(sendInfoBrief, &rawData[0]));
    ASSERT_EQ(rawData.size(), ClipPara::MessageLen::LENGTH_DEFAULT);

    ClipPara::SendInfoBrief decoded;
    ASSERT_TRUE(Utils::Decode(decoded, &rawData[0], ClipPara::MessageLen::LENGTH_DEFAULT));
    EXPECT_EQ(decoded.seqId, sendInfoBrief.seqId);
    EXPECT_EQ(decoded.dataDescription, sendInfoBrief.dataDescription);
    EXPECT_EQ(decoded.dataSize, sendInfoBrief.dataSize);
    EXPECT_EQ(decoded.version, sendInfoBrief.version);
    EXPECT_EQ(decoded.accountHash, sendInfoBrief.accountHash);
}

/**
 * @tc.name: SendInfoBrief_BackwardCompat_LENGTH_FIVE
 * @tc.desc: Decode 5-byte package (old version without accountHash) — accountHash should default to 0
 * @tc.type: FUNC
 */
HWTEST_F(UtilsTest, SendInfoBrief_BackwardCompat_LENGTH_FIVE, TestSize.Level0)
{
    ClipPara::SendInfoBrief sendInfoBrief;
    sendInfoBrief.seqId = 999;
    sendInfoBrief.dataDescription = 0x03;
    sendInfoBrief.dataSize = 5;
    sendInfoBrief.version = 2;
    sendInfoBrief.accountHash = 0;

    std::vector<uint8_t> rawData(ClipPara::MessageLen::LENGTH_FIVE);
    ASSERT_TRUE(Utils::Encode(sendInfoBrief, &rawData[0]));

    ClipPara::SendInfoBrief decoded;
    ASSERT_TRUE(Utils::Decode(decoded, &rawData[0], ClipPara::MessageLen::LENGTH_FIVE));
    EXPECT_EQ(decoded.seqId, sendInfoBrief.seqId);
    EXPECT_EQ(decoded.dataDescription, sendInfoBrief.dataDescription);
    EXPECT_EQ(decoded.dataSize, sendInfoBrief.dataSize);
    EXPECT_EQ(decoded.version, sendInfoBrief.version);
    EXPECT_EQ(decoded.accountHash, 0);
}

/**
 * @tc.name: SendInfoBrief_BackwardCompat_LENGTH_FOUR
 * @tc.desc: Decode 4-byte package — version and accountHash should default
 * @tc.type: FUNC
 */
HWTEST_F(UtilsTest, SendInfoBrief_BackwardCompat_LENGTH_FOUR, TestSize.Level0)
{
    ClipPara::SendInfoBrief sendInfoBrief;
    sendInfoBrief.seqId = 42;
    sendInfoBrief.dataDescription = 0x01;
    sendInfoBrief.dataSize = 3;

    std::vector<uint8_t> rawData(ClipPara::MessageLen::LENGTH_FOUR);
    ASSERT_TRUE(Utils::Encode(sendInfoBrief, &rawData[0]));

    ClipPara::SendInfoBrief decoded;
    ASSERT_TRUE(Utils::Decode(decoded, &rawData[0], ClipPara::MessageLen::LENGTH_FOUR));
    EXPECT_EQ(decoded.seqId, sendInfoBrief.seqId);
    EXPECT_EQ(decoded.dataDescription, sendInfoBrief.dataDescription);
    EXPECT_EQ(decoded.dataSize, sendInfoBrief.dataSize);
    EXPECT_EQ(decoded.version, ClipPlugin::InfoType::DEFAULT);
    EXPECT_EQ(decoded.accountHash, 0);
}

/**
 * @tc.name: SendInfoBrief_BackwardCompat_LENGTH_THREE
 * @tc.desc: Decode 3-byte package — dataSize, version, accountHash should default
 * @tc.type: FUNC
 */
HWTEST_F(UtilsTest, SendInfoBrief_BackwardCompat_LENGTH_THREE, TestSize.Level0)
{
    ClipPara::SendInfoBrief sendInfoBrief;
    sendInfoBrief.seqId = 7;
    sendInfoBrief.dataDescription = 0x02;

    std::vector<uint8_t> rawData(ClipPara::MessageLen::LENGTH_THREE);
    ASSERT_TRUE(Utils::Encode(sendInfoBrief, &rawData[0]));

    ClipPara::SendInfoBrief decoded;
    ASSERT_TRUE(Utils::Decode(decoded, &rawData[0], ClipPara::MessageLen::LENGTH_THREE));
    EXPECT_EQ(decoded.seqId, sendInfoBrief.seqId);
    EXPECT_EQ(decoded.dataDescription, sendInfoBrief.dataDescription);
    EXPECT_EQ(decoded.dataSize, Utils::MIN_LOCAL_CAPACITY);
    EXPECT_EQ(decoded.version, ClipPlugin::InfoType::DEFAULT);
    EXPECT_EQ(decoded.accountHash, 0);
}

/**
 * @tc.name: SendInfoBrief_Decode_InvalidLen
 * @tc.desc: Decode with invalid dataLen should return false
 * @tc.type: FUNC
 */
HWTEST_F(UtilsTest, SendInfoBrief_Decode_InvalidLen, TestSize.Level0)
{
    ClipPara::SendInfoBrief sendInfoBrief;
    uint8_t buf[10] = {0};
    ASSERT_FALSE(Utils::Decode(sendInfoBrief, buf, 0));
    ASSERT_FALSE(Utils::Decode(sendInfoBrief, buf, 1));
    ASSERT_FALSE(Utils::Decode(sendInfoBrief, buf, 2));
    ASSERT_FALSE(Utils::Decode(sendInfoBrief, buf, 6));
}
}
