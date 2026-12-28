/*
 * Copyright (c) 2026 Huawei Device Co., Ltd.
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
#include <gmock/gmock.h>
#include <unistd.h>

#include "accesstoken_kit.h"
#include "hap_token_info.h"
#include "ipc_skeleton.h"
#include "ipasteboard_entry_getter.h"
#include "pasteboard_dump_helper.h"
#include "pasteboard_error.h"
#include "pasteboard_hilog.h"
#include "pasteboard_service.h"

using namespace testing;
using namespace testing::ext;
using namespace OHOS;
using namespace OHOS::MiscServices;
using namespace OHOS::Security::AccessToken;

namespace OHOS {
namespace MiscServices {
namespace {
    const int32_t ACCOUNT_IDS_RANDOM = 1121;
    const int64_t MIN_ASHMEM_DATA_SIZE = 32 * 1024;
    const uint32_t CALLING_TOKEN_RANDOM = 333;
    const uint32_t DATA_ID_RANDOM = 123;
    const uint32_t RECORD_ID_RANDOM = 1;
    const std::string UTDID_PLAIN_TEXT = "general.plain-text";
}
} // namespace MiscServices

class PasteboardRecordValueInterface {
public:
    PasteboardRecordValueInterface(){};
    virtual ~PasteboardRecordValueInterface(){};

    virtual uint32_t GetCallingTokenID() = 0;
    virtual pid_t GetCallingPid() = 0;
    virtual ATokenTypeEnum GetTokenTypeFlag(AccessTokenID tokenId) = 0;
    virtual int GetHapTokenInfo(AccessTokenID tokenId, HapTokenInfo &hapTokenInfo) = 0;
    virtual std::shared_ptr<PasteDataEntry> GetEntry(const std::string &utdType) = 0;
    virtual bool HasContent(const std::string &utdId) const = 0;
};

class PasteboardRecordValueMock : public PasteboardRecordValueInterface {
public:
    PasteboardRecordValueMock();
    ~PasteboardRecordValueMock() override;

    MOCK_METHOD0(GetCallingTokenID, uint32_t());
    MOCK_METHOD0(GetCallingPid, pid_t());
    MOCK_METHOD1(GetTokenTypeFlag, ATokenTypeEnum(AccessTokenID tokenId));
    MOCK_METHOD2(GetHapTokenInfo, int(AccessTokenID tokenId, HapTokenInfo &hapTokenInfo));
    MOCK_METHOD1(GetEntry, std::shared_ptr<PasteDataEntry>(const std::string &utdType));
    MOCK_CONST_METHOD1(HasContent, bool(const std::string &utdId));
};

static void *g_recordValueInterface = nullptr;

PasteboardRecordValueMock::PasteboardRecordValueMock()
{
    g_recordValueInterface = reinterpret_cast<void *>(this);
}

PasteboardRecordValueMock::~PasteboardRecordValueMock()
{
    g_recordValueInterface = nullptr;
}

static PasteboardRecordValueInterface *GetRecordValueInterface()
{
    return reinterpret_cast<PasteboardRecordValueInterface *>(g_recordValueInterface);
}

uint32_t IPCSkeleton::GetCallingTokenID()
{
    PasteboardRecordValueInterface *seam = GetRecordValueInterface();
    return seam == nullptr ? 0 : seam->GetCallingTokenID();
}

pid_t IPCSkeleton::GetCallingPid()
{
    PasteboardRecordValueInterface *seam = GetRecordValueInterface();
    return seam == nullptr ? 0 : seam->GetCallingPid();
}

ATokenTypeEnum AccessTokenKit::GetTokenTypeFlag(AccessTokenID tokenId)
{
    PasteboardRecordValueInterface *seam = GetRecordValueInterface();
    return seam == nullptr ? ATokenTypeEnum::TOKEN_INVALID : seam->GetTokenTypeFlag(tokenId);
}

int AccessTokenKit::GetHapTokenInfo(AccessTokenID tokenId, HapTokenInfo &hapTokenInfo)
{
    PasteboardRecordValueInterface *seam = GetRecordValueInterface();
    return seam == nullptr ? -1 : seam->GetHapTokenInfo(tokenId, hapTokenInfo);
}

std::shared_ptr<PasteDataEntry> PasteDataRecord::GetEntry(const std::string &utdType)
{
    PasteboardRecordValueInterface *seam = GetRecordValueInterface();
    return seam == nullptr ? nullptr : seam->GetEntry(utdType);
}

bool PasteDataEntry::HasContent(const std::string &utdId) const
{
    PasteboardRecordValueInterface *seam = GetRecordValueInterface();
    return seam == nullptr ? false : seam->HasContent(utdId);
}

PasteboardDumpHelper &PasteboardDumpHelper::GetInstance()
{
    static PasteboardDumpHelper instance;
    return instance;
}

void PasteboardDumpHelper::RegisterCommand(std::shared_ptr<Command> &cmd)
{
    (void)cmd;
}

bool PasteboardDumpHelper::Dump(int fd, const std::vector<std::string> &args) const
{
    (void)fd;
    (void)args;
    return false;
}

namespace MiscServices {
class CountingEntryGetterImpl : public IPasteboardEntryGetter {
public:
    int32_t GetRecordValueByType(uint32_t recordId, PasteDataEntry &entry) override
    {
        callCount++;
        entry.rawDataSize_ = 100;
        return static_cast<int32_t>(PasteboardError::E_OK);
    }

    sptr<IRemoteObject> AsObject() override
    {
        return nullptr;
    }

    int32_t callCount = 0;
};

class PasteboardServiceRecordValueTest : public testing::Test {
public:
    static void SetUpTestCase(void);
    static void TearDownTestCase(void);
    void SetUp();
    void TearDown();
};

void PasteboardServiceRecordValueTest::SetUpTestCase(void) {}

void PasteboardServiceRecordValueTest::TearDownTestCase(void) {}

void PasteboardServiceRecordValueTest::SetUp(void) {}

void PasteboardServiceRecordValueTest::TearDown(void) {}

/**
 * @tc.name: GetRecordValueByTypeInnerTest001
 * @tc.desc: test GetRecordValueByTypeInner rejects caller without permission before
 *           reading the request raw data
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardServiceRecordValueTest, GetRecordValueByTypeInnerTest001, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "GetRecordValueByTypeInnerTest001 start");
    PasteboardService service;
    NiceMock<PasteboardRecordValueMock> mock;
    EXPECT_CALL(mock, GetCallingTokenID()).WillRepeatedly(Return(CALLING_TOKEN_RANDOM));
    EXPECT_CALL(mock, GetCallingPid()).WillRepeatedly(Return(getpid()));
    EXPECT_CALL(mock, GetTokenTypeFlag(testing::_)).WillRepeatedly(Return(ATokenTypeEnum::TOKEN_HAP));
    HapTokenInfo hapTokenInfo;
    EXPECT_CALL(mock, GetHapTokenInfo(testing::_, testing::_)).WillRepeatedly(Return(-1));

    AppInfo appInfo;
    appInfo.tokenId = CALLING_TOKEN_RANDOM;
    appInfo.userId = ACCOUNT_IDS_RANDOM;
    int64_t rawDataSize = MIN_ASHMEM_DATA_SIZE + 1;
    std::vector<uint8_t> buffer;
    int fd = -1;
    int32_t result = service.GetRecordValueByTypeInner(appInfo, DATA_ID_RANDOM, RECORD_ID_RANDOM,
        rawDataSize, buffer, fd);
    EXPECT_EQ(result, static_cast<int32_t>(PasteboardError::PERMISSION_VERIFICATION_ERROR));
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "GetRecordValueByTypeInnerTest001 end");
}

/**
 * @tc.name: GetRecordValueByTypeInnerTest002
 * @tc.desc: test GetRecordValueByTypeInner still serves the delay data caller without
 *           extra permission verification
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardServiceRecordValueTest, GetRecordValueByTypeInnerTest002, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "GetRecordValueByTypeInnerTest002 start");
    PasteboardService service;
    service.delayDataId_ = DATA_ID_RANDOM;
    service.delayTokenId_ = CALLING_TOKEN_RANDOM;
    NiceMock<PasteboardRecordValueMock> mock;
    EXPECT_CALL(mock, GetCallingTokenID()).WillRepeatedly(Return(CALLING_TOKEN_RANDOM));
    EXPECT_CALL(mock, GetCallingPid()).WillRepeatedly(Return(getpid()));

    AppInfo appInfo;
    appInfo.tokenId = CALLING_TOKEN_RANDOM;
    appInfo.userId = ACCOUNT_IDS_RANDOM;
    int64_t rawDataSize = 0;
    std::vector<uint8_t> buffer;
    int fd = -1;
    int32_t result = service.GetRecordValueByTypeInner(appInfo, DATA_ID_RANDOM, RECORD_ID_RANDOM,
        rawDataSize, buffer, fd);
    EXPECT_EQ(result, static_cast<int32_t>(PasteboardError::INVALID_PARAM_ERROR));
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "GetRecordValueByTypeInnerTest002 end");
}

/**
 * @tc.name: GetLocalEntryValueTest001
 * @tc.desc: test GetLocalEntryValue rejects the request without calling the entry getter
 *           when the cached data has reached the local capacity
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardServiceRecordValueTest, GetLocalEntryValueTest001, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "GetLocalEntryValueTest001 start");
    PasteboardService service;
    service.currentUserId_.store(ACCOUNT_IDS_RANDOM);
    auto data = std::make_shared<PasteData>();
    auto record = PasteDataRecord::NewPlainTextRecord("record");
    data->AddRecord(record);
    data->rawDataSize_ = service.maxLocalCapacity_.load();
    service.clips_.InsertOrAssign(ACCOUNT_IDS_RANDOM, data);

    auto entry = std::make_shared<PasteDataEntry>();
    entry->SetUtdId(UTDID_PLAIN_TEXT);
    NiceMock<PasteboardRecordValueMock> mock;
    EXPECT_CALL(mock, GetEntry(testing::_)).WillRepeatedly(Return(entry));
    EXPECT_CALL(mock, HasContent(testing::_)).WillRepeatedly(Return(false));

    sptr<CountingEntryGetterImpl> entryGetter = sptr<CountingEntryGetterImpl>::MakeSptr();
    service.entryGetters_.InsertOrAssign(ACCOUNT_IDS_RANDOM, std::make_pair(entryGetter, nullptr));

    PasteDataEntry value;
    value.SetUtdId(UTDID_PLAIN_TEXT);
    int32_t result = service.GetLocalEntryValue(ACCOUNT_IDS_RANDOM, *data, *record, value);
    EXPECT_EQ(result, static_cast<int32_t>(PasteboardError::INVALID_DATA_SIZE));
    EXPECT_EQ(entryGetter->callCount, 0);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "GetLocalEntryValueTest001 end");
}
} // namespace MiscServices
} // namespace OHOS
