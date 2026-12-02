/*
 * Copyright (c) 2024-2026 Huawei Device Co., Ltd.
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
#include <algorithm>
#include <thread>
#include <unistd.h>

#include "fd_san.h"
#include "ipc_skeleton.h"
#include "message_parcel_warp.h"
#include "paste_data.h"
#include "paste_data_entry.h"
#include "paste_data_record.h"
#include "pasteboard_error.h"
#include "pasteboard_hilog.h"
#include "pasteboard_observer_stub.h"
#include "pasteboard_service.h"
#include "pasteboard_fuse_manager.h"
#include "pasteboard_virtual_entry.h"
#include "pasteboard_time.h"
#include "unified_meta.h"

using namespace testing;
using namespace testing::ext;
using namespace OHOS;
using namespace OHOS::MiscServices;
using namespace std::chrono;
using namespace OHOS::Security::AccessToken;

namespace OHOS {
namespace {
const int32_t INT32_NEGATIVE_NUMBER = -1;
const uint32_t LOOP_COUNT = 333;
constexpr int64_t MIN_ASHMEM_DATA_SIZE = 32 * 1024;
const int32_t ACCOUNT_IDS_RANDOM = 1121;
const std::string TEST_ENTITY_TEXT =
    "清晨，从杭州市中心出发，沿着湖滨路缓缓前行。湖滨路是杭州市中心通往西湖的主要街道之一，两旁绿树成荫，湖光山色尽收眼"
    "底。你可以选择步行或骑行，感受微风拂面的惬意。湖滨路的尽头是南山路，这里有一片开阔的广场，是欣赏西湖全景的绝佳位置"
    "。进入南山路后，继续前行，雷峰塔的轮廓会逐渐映入眼帘。雷峰塔是西湖的标志性建筑之一，矗立在南屏山下，与西湖相映成趣"
    "。你可以在这里稍作停留，欣赏塔的雄伟与湖水的柔美。南山路两旁有许多咖啡馆和餐厅，是补充能量的好去处。离开雷峰塔，沿"
    "着南山路继续前行，你会看到一条蜿蜒的堤岸——杨公堤。杨公堤是西湖十景之一，堤岸两旁种满了柳树和桃树，春夏之交，柳绿桃"
    "红，美不胜收。你可以选择沿着堤岸漫步，感受湖水的宁静与柳树的轻柔。杨公堤的尽头是湖心亭，这里是西湖的中心地带，也是"
    "观赏西湖全景的最佳位置之一。从湖心亭出发，沿着湖畔步行至北山街。北山街是西湖北部的一条主要街道，两旁有许多历史建筑"
    "和文化遗址。继续前行，你会看到保俶塔矗立在宝石流霞景区。保俶塔是西湖的另一座标志性建筑，与雷峰塔遥相呼应，形成“一"
    "南一北”的独特景观。离开保俶塔，沿着北山街继续前行，你会到达断桥。断桥是西湖十景之一，冬季可欣赏断桥残雪的美景。断"
    "桥的两旁种满了柳树，湖水清澈见底，是拍照留念的好地方。断桥的尽头是平湖秋月，这里是观赏西湖夜景的绝佳地点，夜晚灯光"
    "亮起时，湖面倒映着月光，美轮美奂。游览结束后，沿着湖畔返回杭州市中心。沿途可以再次欣赏西湖的湖光山色，感受大自然的"
    "和谐与宁静。如果你时间充裕，可以选择在湖畔的咖啡馆稍作休息，回味这一天的旅程。这条路线涵盖了西湖的主要经典景点，从"
    "湖滨路到南山路，再到杨公堤、北山街，最后回到杭州市中心，整个行程大约需要一天时间。沿着这条路线，你可以领略西湖的自"
    "然风光和文化底蕴，感受人间天堂的独特魅力。";
const std::string TEST_ENTITY_TEXT_CN_50 =
    "清晨,从杭州市中心出发，沿着湖滨路缓缓前行。湖滨路是杭州市中心通往西湖的主要街道之一，两旁绿树成荫。";
const std::string TEST_ENTITY_TEXT_CN_10 =
    "清晨,从杭州市中心出";
const std::string TEST_ENTITY_TEXT_CN_5 =
    "清晨,从杭";
const int64_t DEFAULT_MAX_RAW_DATA_SIZE = 128 * 1024 * 1024;
} // namespace

class MyTestEntityRecognitionObserver : public IEntityRecognitionObserver {
    void OnRecognitionEvent(EntityType entityType, std::string &entity)
    {
        return;
    }
    sptr<IRemoteObject> AsObject()
    {
        return nullptr;
    }
};

class MyTestPasteboardChangedObserver : public PasteboardObserverStub {
    void OnPasteboardChanged()
    {
        return;
    }
    void OnPasteboardEvent(const PasteboardChangedEvent &event)
    {
        return;
    }
};

class PasteboardEntryGetterImpl : public IPasteboardEntryGetter {
public:
    PasteboardEntryGetterImpl() {};
    ~PasteboardEntryGetterImpl() {};
    int32_t GetRecordValueByType(uint32_t recordId, PasteDataEntry &value)
    {
        return 0;
    };
    sptr<IRemoteObject> AsObject()
    {
        return nullptr;
    };
};

class PasteboardDelayGetterImpl : public IPasteboardDelayGetter {
public:
    PasteboardDelayGetterImpl() {};
    ~PasteboardDelayGetterImpl() {};
    void GetPasteData(const std::string &type, PasteData &data) {};
    void GetUnifiedData(const std::string &type, UDMF::UnifiedData &data) {};
    sptr<IRemoteObject> AsObject()
    {
        return nullptr;
    };
};

class RemoteObjectTest : public IRemoteObject {
public:
    explicit RemoteObjectTest(std::u16string descriptor) : IRemoteObject(descriptor) { }
    ~RemoteObjectTest() { }

    int32_t GetObjectRefCount()
    {
        return 0;
    }
    int SendRequest(uint32_t code, MessageParcel &data, MessageParcel &reply, MessageOption &option)
    {
        return 0;
    }
    bool AddDeathRecipient(const sptr<DeathRecipient> &recipient)
    {
        return true;
    }
    bool RemoveDeathRecipient(const sptr<DeathRecipient> &recipient)
    {
        return true;
    }
    int Dump(int fd, const std::vector<std::u16string> &args)
    {
        return 0;
    }
};

class PasteboardServiceSetDataTest : public testing::Test {
public:
    static void SetUpTestCase(void);
    static void TearDownTestCase(void);
    void SetUp();
    void TearDown();
    int32_t WritePasteData(PasteData &pasteData, std::vector<uint8_t> &buffer, int &fd,
        int64_t &tlvSize, MessageParcelWarp &messageData, MessageParcel &parcelPata);
    using TestEvent = ClipPlugin::GlobalEvent;
    using TaskContext = PasteboardService::RemoteDataTaskManager::TaskContext;
};

void PasteboardServiceSetDataTest::SetUpTestCase(void) { }

void PasteboardServiceSetDataTest::TearDownTestCase(void) { }

void PasteboardServiceSetDataTest::SetUp(void) { }

void PasteboardServiceSetDataTest::TearDown(void) { }

int32_t PasteboardServiceSetDataTest::WritePasteData(PasteData &pasteData, std::vector<uint8_t> &buffer, int &fd,
    int64_t &tlvSize, MessageParcelWarp &messageData, MessageParcel &parcelPata)
{
    std::vector<uint8_t> pasteDataTlv(0);
    bool result = pasteData.Encode(pasteDataTlv);
    if (!result) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_CLIENT, "paste data encode failed.");
        return static_cast<int32_t>(PasteboardError::SERIALIZATION_ERROR);
    }
    tlvSize = static_cast<int64_t>(pasteDataTlv.size());
    if (tlvSize > MIN_ASHMEM_DATA_SIZE) {
        if (!messageData.WriteRawData(parcelPata, pasteDataTlv.data(), pasteDataTlv.size())) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_CLIENT, "Failed to WriteRawData");
            return static_cast<int32_t>(PasteboardError::SERIALIZATION_ERROR);
        }
        fd = messageData.GetWriteDataFd();
        pasteDataTlv.clear();
    } else {
        fd = messageData.CreateTmpFd();
        if (fd < 0) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_CLIENT, "Failed to create tmp fd");
            return static_cast<int32_t>(PasteboardError::SERIALIZATION_ERROR);
        }
    }
    buffer = std::move(pasteDataTlv);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "set: fd:%{public}d, size:%{public}" PRId64, fd, tlvSize);
    return static_cast<int32_t>(PasteboardError::E_OK);
}

namespace MiscServices {
/**
 * @tc.name: SetPasteDataTest001
 * @tc.desc: test Func SetPasteData
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardServiceSetDataTest, SetPasteDataTest001, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SetPasteDataTest001 start");
    int fd = -1;
    int64_t rawDataSize = 0;
    std::vector<uint8_t> buffer = { 'h', 'e', 'l', 'l', 'o' };
    sptr<PasteboardDelayGetterImpl> delayGetter = sptr<PasteboardDelayGetterImpl>::MakeSptr();
    EXPECT_NE(delayGetter, nullptr);
    sptr<PasteboardEntryGetterImpl> entryGetter = sptr<PasteboardEntryGetterImpl>::MakeSptr();
    EXPECT_NE(entryGetter, nullptr);

    auto tempPasteboard = std::make_shared<PasteboardService>();
    EXPECT_NE(tempPasteboard, nullptr);
    int32_t result = tempPasteboard->SetPasteData(ERROR_USERID, dup(fd), rawDataSize, buffer, delayGetter,
        entryGetter);
    EXPECT_EQ(result, static_cast<int32_t>(PasteboardError::INVALID_PARAM_ERROR));
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SetPasteDataTest001 end");
}

/**
 * @tc.name: SetPasteDataTest002
 * @tc.desc: test Func SetPasteData
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardServiceSetDataTest, SetPasteDataTest002, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SetPasteDataTest002 start");
    int fd = -1;
    int64_t rawDataSize = DEFAULT_MAX_RAW_DATA_SIZE + 1;
    std::vector<uint8_t> buffer = { 'h', 'e', 'l', 'l', 'o' };
    sptr<PasteboardDelayGetterImpl> delayGetter = sptr<PasteboardDelayGetterImpl>::MakeSptr();
    EXPECT_NE(delayGetter, nullptr);
    sptr<PasteboardEntryGetterImpl> entryGetter = sptr<PasteboardEntryGetterImpl>::MakeSptr();
    EXPECT_NE(entryGetter, nullptr);

    auto tempPasteboard = std::make_shared<PasteboardService>();
    EXPECT_NE(tempPasteboard, nullptr);
    int32_t result = tempPasteboard->SetPasteData(ERROR_USERID, dup(fd), rawDataSize, buffer, delayGetter,
        entryGetter);
    EXPECT_EQ(result, static_cast<int32_t>(PasteboardError::INVALID_PARAM_ERROR));
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SetPasteDataTest002 end");
}

/**
 * @tc.name: SetPasteDataTest003
 * @tc.desc: test Func SetPasteData
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardServiceSetDataTest, SetPasteDataTest003, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SetPasteDataTest003 start");
    int fd = -1;
    int64_t rawDataSize = DEFAULT_MAX_RAW_DATA_SIZE;
    std::vector<uint8_t> buffer = { 'h', 'e', 'l', 'l', 'o' };
    sptr<PasteboardDelayGetterImpl> delayGetter = sptr<PasteboardDelayGetterImpl>::MakeSptr();
    EXPECT_NE(delayGetter, nullptr);
    sptr<PasteboardEntryGetterImpl> entryGetter = sptr<PasteboardEntryGetterImpl>::MakeSptr();
    EXPECT_NE(entryGetter, nullptr);

    auto tempPasteboard = std::make_shared<PasteboardService>();
    EXPECT_NE(tempPasteboard, nullptr);
    int32_t result = tempPasteboard->SetPasteData(ERROR_USERID, dup(fd), rawDataSize, buffer, delayGetter,
        entryGetter);
    EXPECT_EQ(result, static_cast<int32_t>(PasteboardError::INVALID_DATA_ERROR));
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SetPasteDataTest003 end");
}

/**
 * @tc.name: SetPasteDataTest004
 * @tc.desc: test Func SetPasteData
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardServiceSetDataTest, SetPasteDataTest004, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SetPasteDataTest004 start");
    int fd = -1;
    int64_t rawDataSize = 1;
    std::vector<uint8_t> buffer = { 'h', 'e', 'l', 'l', 'o' };
    sptr<PasteboardDelayGetterImpl> delayGetter = sptr<PasteboardDelayGetterImpl>::MakeSptr();
    EXPECT_NE(delayGetter, nullptr);
    sptr<PasteboardEntryGetterImpl> entryGetter = sptr<PasteboardEntryGetterImpl>::MakeSptr();
    EXPECT_NE(entryGetter, nullptr);

    auto tempPasteboard = std::make_shared<PasteboardService>();
    EXPECT_NE(tempPasteboard, nullptr);
    int32_t result = tempPasteboard->SetPasteData(ERROR_USERID, dup(fd), rawDataSize, buffer, delayGetter,
        entryGetter);
    EXPECT_EQ(result, static_cast<int32_t>(PasteboardError::NO_DATA_ERROR));
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SetPasteDataTest004 end");
}

/**
 * @tc.name: SetPasteDataTest005
 * @tc.desc: test Func SetPasteData
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardServiceSetDataTest, SetPasteDataTest005, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SetPasteDataTest005 start");
    auto tempPasteboard = std::make_shared<PasteboardService>();
    int32_t syncTime = 0;
    int fd = -1;
    int64_t rawDataSize = 0;
    std::vector<uint8_t> recvTLV;
    auto ret = tempPasteboard->SetPasteData(ERROR_USERID, dup(fd), rawDataSize, recvTLV, nullptr, nullptr);
    EXPECT_EQ(static_cast<int32_t>(PasteboardError::INVALID_PARAM_ERROR), ret);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SetPasteDataTest005 end");
}

/**
 * @tc.name: SetPasteDataDelayDataTest001
 * @tc.desc: test Func SetPasteDataDelayData, return INVALID_PARAM_ERROR.
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardServiceSetDataTest, SetPasteDataDelayDataTest001, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SetPasteDataDelayDataTest001 start");
    int fd = -1;
    int64_t rawDataSize = 0;
    std::vector<uint8_t> buffer = { 'h', 'e', 'l', 'l', 'o' };
    sptr<IPasteboardDelayGetter> delayGetter = nullptr;
    auto tempPasteboard = std::make_shared<PasteboardService>();
    EXPECT_NE(tempPasteboard, nullptr);

    int32_t result = tempPasteboard->SetPasteDataDelayData(ERROR_USERID, dup(fd), rawDataSize, buffer, delayGetter);
    EXPECT_EQ(result, static_cast<int32_t>(PasteboardError::INVALID_PARAM_ERROR));
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SetPasteDataDelayDataTest001 end");
}

/**
 * @tc.name: SetPasteDataDelayDataTest002
 * @tc.desc: test Func SetPasteDataDelayData, return INVALID_PARAM_ERROR.
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardServiceSetDataTest, SetPasteDataDelayDataTest002, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SetPasteDataDelayDataTest002 start");
    int fd = -1;
    int64_t rawDataSize = INT64_MAX;
    std::vector<uint8_t> buffer = { 'h', 'e', 'l', 'l', 'o' };
    sptr<IPasteboardDelayGetter> delayGetter = nullptr;
    auto tempPasteboard = std::make_shared<PasteboardService>();
    EXPECT_NE(tempPasteboard, nullptr);

    int32_t result = tempPasteboard->SetPasteDataDelayData(ERROR_USERID, dup(fd), rawDataSize, buffer, delayGetter);
    EXPECT_EQ(result, static_cast<int32_t>(PasteboardError::INVALID_PARAM_ERROR));
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SetPasteDataDelayDataTest002 end");
}

/**
 * @tc.name: SetPasteDataDelayDataTest003
 * @tc.desc: test Func SetPasteDataDelayData, fd is error, map failed, return INVALID_PARAM_ERROR.
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardServiceSetDataTest, SetPasteDataDelayDataTest003, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SetPasteDataDelayDataTest003 start");
    int fd = -1;
    int64_t rawDataSize = USHRT_MAX;
    std::vector<uint8_t> buffer = { 'h', 'e', 'l', 'l', 'o' };
    sptr<IPasteboardDelayGetter> delayGetter = nullptr;
    auto tempPasteboard = std::make_shared<PasteboardService>();
    EXPECT_NE(tempPasteboard, nullptr);

    int32_t result = tempPasteboard->SetPasteDataDelayData(ERROR_USERID, dup(fd), rawDataSize, buffer, delayGetter);
    EXPECT_EQ(result, static_cast<int32_t>(PasteboardError::INVALID_PARAM_ERROR));
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SetPasteDataDelayDataTest003 end");
}

/**
 * @tc.name: SetPasteDataDelayDataTest004
 * @tc.desc: test Func SetPasteDataDelayData, fd is right, but buffer is empty, return NO_DATA_ERROR.
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardServiceSetDataTest, SetPasteDataDelayDataTest004, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SetPasteDataDelayDataTest004 start");
    int fd = 0XF;
    int64_t rawDataSize = USHRT_MAX;
    std::vector<uint8_t> buffer;
    sptr<IPasteboardDelayGetter> delayGetter = nullptr;
    auto tempPasteboard = std::make_shared<PasteboardService>();
    EXPECT_NE(tempPasteboard, nullptr);

    int32_t result = tempPasteboard->SetPasteDataDelayData(ERROR_USERID, dup(fd), rawDataSize, buffer, delayGetter);
    EXPECT_EQ(result, static_cast<int32_t>(PasteboardError::INVALID_DATA_ERROR));
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SetPasteDataDelayDataTest004 end");
}

/**
 * @tc.name: SetPasteDataDelayDataTest005
 * @tc.desc: test Func SetPasteDataDelayData, NOT goto map and buffer is empty, return INVALID_PARAM_ERROR.
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardServiceSetDataTest, SetPasteDataDelayDataTest005, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SetPasteDataDelayDataTest005 start");
    int fd = -1;
    int64_t rawDataSize = UINT8_MAX;
    std::vector<uint8_t> buffer;
    sptr<IPasteboardDelayGetter> delayGetter = nullptr;
    auto tempPasteboard = std::make_shared<PasteboardService>();
    EXPECT_NE(tempPasteboard, nullptr);

    int32_t result = tempPasteboard->SetPasteDataDelayData(ERROR_USERID, dup(fd), rawDataSize, buffer, delayGetter);
    EXPECT_EQ(result, static_cast<int32_t>(PasteboardError::INVALID_PARAM_ERROR));
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SetPasteDataDelayDataTest005 end");
}

/**
 * @tc.name: SetPasteDataDelayDataTest006
 * @tc.desc: test Func SetPasteDataDelayData, NOT goto map and buffer is NOT empty, return ERR_OK.
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardServiceSetDataTest, SetPasteDataDelayDataTest006, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SetPasteDataDelayDataTest006 start");
    int fd = -1;
    int64_t rawDataSize = UINT8_MAX;
    std::vector<uint8_t> buffer { 'h', 'e', 'l', 'l', 'o' };
    sptr<IPasteboardDelayGetter> delayGetter = nullptr;
    auto tempPasteboard = std::make_shared<PasteboardService>();
    EXPECT_NE(tempPasteboard, nullptr);

    int32_t result = tempPasteboard->SetPasteDataDelayData(ERROR_USERID, dup(fd), rawDataSize, buffer, delayGetter);
    EXPECT_NE(result, ERR_OK);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SetPasteDataDelayDataTest006 end");
}

/**
 * @tc.name: SetPasteDataEntryDataTest001
 * @tc.desc: test Func SetPasteDataEntryData, NOT goto map and buffer is NOT empty.
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardServiceSetDataTest, SetPasteDataEntryDataTest001, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SetPasteDataEntryDataTest001 start");
    int fd = -1;
    int64_t rawDataSize = UINT8_MAX;
    std::vector<uint8_t> buffer { 'h', 'e', 'l', 'l', 'o' };
    sptr<IPasteboardEntryGetter> entryGetter = nullptr;
    auto tempPasteboard = std::make_shared<PasteboardService>();
    EXPECT_NE(tempPasteboard, nullptr);

    int32_t result = tempPasteboard->SetPasteDataEntryData(ERROR_USERID, dup(fd), rawDataSize, buffer, entryGetter);
    EXPECT_NE(result, ERR_OK);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SetPasteDataEntryDataTest001 end");
}

/**
 * @tc.name: SetPasteDataOnlyTest001
 * @tc.desc: test Func SetPasteDataOnly, it will be return INVALID_PARAM_ERROR.
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardServiceSetDataTest, SetPasteDataOnlyTest001, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SetPasteDataOnlyTest001 start");
    auto mpw = std::make_shared<MessageParcelWarp>();
    EXPECT_NE(mpw, nullptr);

    auto service = std::make_shared<PasteboardService>();
    EXPECT_NE(service, nullptr);

    int64_t rawDataSize = 0;
    std::vector<uint8_t> buffer;
    int fd = mpw->CreateTmpFd();
    fdsan_exchange_owner_tag(fd, 0, PASTEBOARD_FD_TAG);
    int32_t result = service->SetPasteDataOnly(ERROR_USERID, dup(fd), rawDataSize, buffer);
    EXPECT_EQ(result, static_cast<int32_t>(PasteboardError::INVALID_PARAM_ERROR));
    mpw->writeRawDataFd_ = -1;
    fdsan_close_with_tag(fd, PASTEBOARD_FD_TAG);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SetPasteDataOnlyTest001 end");
}

/**
 * @tc.name: SetPasteDataInfoTest001
 * @tc.desc: test Func SetPasteDataInfo
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardServiceSetDataTest, SetPasteDataInfoTest001, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SetPasteDataInfoTest001 start");
    std::string bundleName = "com.pasteboard.test";
    int32_t appIndex = 1;
    PasteData pasteData;
    AppInfo appInfo;
    appInfo.bundleName = bundleName;
    appInfo.appIndex = appIndex;
    auto tempPasteboard = std::make_shared<PasteboardService>();
    EXPECT_NE(tempPasteboard, nullptr);

    tempPasteboard->SetPasteDataInfo(pasteData, appInfo);
    std::pair<std::string, int32_t> originAuthority;
    originAuthority.first = bundleName;
    originAuthority.second = appIndex;
    EXPECT_EQ(pasteData.GetBundleName(), bundleName);
    EXPECT_EQ(pasteData.GetAppIndex(), appIndex);
    EXPECT_EQ(pasteData.GetOriginAuthority(), originAuthority);
    EXPECT_EQ(pasteData.GetDataId(), 1);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SetPasteDataInfoTest001 end");
}

/**
 * @tc.name: SetPasteDataDotTest001
 * @tc.desc: test Func SetPasteDataDot
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardServiceSetDataTest, SetPasteDataDotTest001, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SetPasteDataDotTest001 start");
    PasteData pasteData;
    int32_t userId = 0;
    auto tempPasteboard = std::make_shared<PasteboardService>();
    EXPECT_NE(tempPasteboard, nullptr);

    tempPasteboard->SetPasteDataDot(pasteData, userId);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SetPasteDataDotTest001 end");
}

/**
 * @tc.name: SetDistributedDataTest001
 * @tc.desc: test Func SetDistributedData
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardServiceSetDataTest, SetDistributedDataTest001, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SetDistributedDataTest001 start");
    int32_t user = ACCOUNT_IDS_RANDOM;
    PasteData pasteData;
    auto tempPasteboard = std::make_shared<PasteboardService>();
    EXPECT_NE(tempPasteboard, nullptr);

    tempPasteboard->SetDistributedData(user, pasteData);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SetDistributedDataTest001 end");
}

/**
 * @tc.name: SetCurrentDataTest001
 * @tc.desc: test Func SetCurrentData
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardServiceSetDataTest, SetCurrentDataTest001, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SetCurrentDataTest001 start");
    PasteData pasteData;
    ClipPlugin::GlobalEvent event {};
    auto tempPasteboard = std::make_shared<PasteboardService>();
    EXPECT_NE(tempPasteboard, nullptr);

    tempPasteboard->SetCurrentData();
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SetCurrentDataTest001 end");
}

/**
 * @tc.name: SetCurrentDistributedDataTest001
 * @tc.desc: test Func SetCurrentDistributedData
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardServiceSetDataTest, SetCurrentDistributedDataTest001, TestSize.Level1)
{
    PasteData pasteData;
    ClipPlugin::GlobalEvent event{};
    auto tempPasteboard = std::make_shared<PasteboardService>();
    EXPECT_NE(tempPasteboard, nullptr);
    tempPasteboard->SetCurrentDistributedData(pasteData, event);
}

/**
 * @tc.name: SetAppShareOptionsTest001
 * @tc.desc: test Func SetAppShareOptions
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardServiceSetDataTest, SetAppShareOptionsTest001, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SetAppShareOptionsTest001 start");
    auto tempPasteboard = std::make_shared<PasteboardService>();
    EXPECT_NE(tempPasteboard, nullptr);

    int32_t shareOptions = 0;
    tempPasteboard->SetAppShareOptions(shareOptions);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SetAppShareOptionsTest001 end");
}

/**
 * @tc.name: SetAppShareOptionsTest002
 * @tc.desc: test Func SetAppShareOptions
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardServiceSetDataTest, SetAppShareOptionsTest002, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SetAppShareOptionsTest002 start");
    auto tempPasteboard = std::make_shared<PasteboardService>();
    int32_t shareOptions = 3;
    auto ret = tempPasteboard->SetAppShareOptions(shareOptions);
    EXPECT_EQ(static_cast<int32_t>(PasteboardError::INVALID_PARAM_ERROR), ret);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SetAppShareOptionsTest002 end");
}

/**
 * @tc.name: SetAppShareOptionsTest003
 * @tc.desc: test Func SetAppShareOptions
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardServiceSetDataTest, SetAppShareOptionsTest003, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SetAppShareOptionsTest003 start");
    auto tempPasteboard = std::make_shared<PasteboardService>();
    EXPECT_NE(tempPasteboard, nullptr);

    int32_t shareOptions = 2;
    auto ret = tempPasteboard->SetAppShareOptions(shareOptions);
    EXPECT_EQ(static_cast<int32_t>(PasteboardError::INVALID_PARAM_ERROR), ret);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SetAppShareOptionsTest003 end");
}

/**
 * @tc.name: SetAppShareOptionsTest004
 * @tc.desc: test Func SetAppShareOptions
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardServiceSetDataTest, SetAppShareOptionsTest004, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SetAppShareOptionsTest004 start");
    auto tempPasteboard = std::make_shared<PasteboardService>();
    EXPECT_NE(tempPasteboard, nullptr);

    int32_t shareOptions = 1;
    auto ret = tempPasteboard->SetAppShareOptions(shareOptions);
    EXPECT_EQ(static_cast<int32_t>(PasteboardError::INVALID_PARAM_ERROR), ret);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SetAppShareOptionsTest004 end");
}

/**
 * @tc.name: SetPasteboardHistoryTest001
 * @tc.desc: test Func SetPasteboardHistory
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardServiceSetDataTest, SetPasteboardHistoryTest001, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SetPasteboardHistoryTest001 start");
    HistoryInfo info;
    info.time = "2023-01-01";
    info.bundleName = "com.example.app";
    info.state = "copied";
    info.remote = "false";
    info.userId = 0;
    auto tempPasteboard = std::make_shared<PasteboardService>();
    EXPECT_NE(tempPasteboard, nullptr);

    tempPasteboard->SetPasteboardHistory(info);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SetPasteboardHistoryTest001 end");
}

/**
 * @tc.name: SetInputMethodPidTest001
 * @tc.desc: test Func SetInputMethodPid
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardServiceSetDataTest, SetInputMethodPidTest001, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SetInputMethodPidTest001 start");
    auto tempPasteboard = std::make_shared<PasteboardService>();
    EXPECT_NE(tempPasteboard, nullptr);

    auto userId = tempPasteboard->GetAppInfo(IPCSkeleton::GetCallingTokenID()).userId;
    pid_t callPid = 1;
    tempPasteboard->SetInputMethodPid(userId, callPid);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SetInputMethodPidTest001 end");
}

/**
 * @tc.name: SetInputMethodPidTest002
 * @tc.desc: test Func SetInputMethodPid
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardServiceSetDataTest, SetInputMethodPidTest002, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SetInputMethodPidTest002 start");
    auto tempPasteboard = std::make_shared<PasteboardService>();
    EXPECT_NE(tempPasteboard, nullptr);

    auto userId = 1;
    pid_t callPid = 1;
    tempPasteboard->SetInputMethodPid(userId, callPid);
    auto it = tempPasteboard->imeMap_.Find(userId);
    auto hasPid = it.first;
    EXPECT_NE(hasPid, true);

    tempPasteboard->imeMap_.InsertOrAssign(userId, callPid);
    it = tempPasteboard->imeMap_.Find(userId);
    hasPid = it.first;
    EXPECT_EQ(hasPid, true);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SetInputMethodPidTest002 end");
}

/**
 * @tc.name: SetInputMethodPidTest003
 * @tc.desc: test Func SetInputMethodPid
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardServiceSetDataTest, SetInputMethodPidTest003, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SetInputMethodPidTest003 start");
    auto tempPasteboard = std::make_shared<PasteboardService>();
    EXPECT_NE(tempPasteboard, nullptr);

    auto userId = 1;
    pid_t callPid = 0;
    tempPasteboard->SetInputMethodPid(userId, callPid);
    auto it = tempPasteboard->imeMap_.Find(userId);
    auto hasPid = it.first;
    EXPECT_NE(hasPid, true);

    tempPasteboard->imeMap_.InsertOrAssign(userId, callPid);
    it = tempPasteboard->imeMap_.Find(userId);
    hasPid = it.first;
    EXPECT_EQ(hasPid, true);

    tempPasteboard->ClearInputMethodPidByPid(userId + 1, callPid);
    it = tempPasteboard->imeMap_.Find(userId);
    hasPid = it.first;
    EXPECT_EQ(hasPid, true);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SetInputMethodPidTest003 end");
}

/**
 * @tc.name: SetInputMethodPidTest004
 * @tc.desc: test Func SetInputMethodPid
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardServiceSetDataTest, SetInputMethodPidTest004, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SetInputMethodPidTest004 start");
    auto tempPasteboard = std::make_shared<PasteboardService>();
    EXPECT_NE(tempPasteboard, nullptr);

    auto userId = 1;
    pid_t callPid = 0;
    tempPasteboard->SetInputMethodPid(userId, callPid);
    auto it = tempPasteboard->imeMap_.Find(userId);
    auto hasPid = it.first;
    EXPECT_NE(hasPid, true);

    tempPasteboard->imeMap_.InsertOrAssign(userId, callPid);
    it = tempPasteboard->imeMap_.Find(userId);
    hasPid = it.first;
    EXPECT_EQ(hasPid, true);

    tempPasteboard->ClearInputMethodPidByPid(userId, callPid + 1);
    it = tempPasteboard->imeMap_.Find(userId);
    hasPid = it.first;
    EXPECT_EQ(hasPid, true);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SetInputMethodPidTest004 end");
}

/**
 * @tc.name: SetInputMethodPidTest005
 * @tc.desc: test Func SetInputMethodPid
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardServiceSetDataTest, SetInputMethodPidTest005, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SetInputMethodPidTest005 start");
    auto tempPasteboard = std::make_shared<PasteboardService>();
    EXPECT_NE(tempPasteboard, nullptr);

    auto userId = 1;
    pid_t callPid = 0;
    tempPasteboard->SetInputMethodPid(userId, callPid);
    auto it = tempPasteboard->imeMap_.Find(userId);
    auto hasPid = it.first;
    EXPECT_NE(hasPid, true);

    tempPasteboard->imeMap_.InsertOrAssign(userId, callPid);
    it = tempPasteboard->imeMap_.Find(userId);
    hasPid = it.first;
    EXPECT_EQ(hasPid, true);

    tempPasteboard->ClearInputMethodPidByPid(userId + 1, callPid + 1);
    it = tempPasteboard->imeMap_.Find(userId);
    hasPid = it.first;
    EXPECT_EQ(hasPid, true);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SetInputMethodPidTest005 end");
}

/**
 * @tc.name: SetInputMethodPidTest006
 * @tc.desc: test Func SetInputMethodPid
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardServiceSetDataTest, SetInputMethodPidTest006, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SetInputMethodPidTest006 start");
    auto tempPasteboard = std::make_shared<PasteboardService>();
    EXPECT_NE(tempPasteboard, nullptr);

    auto userId = 1;
    pid_t callPid = 0;
    tempPasteboard->SetInputMethodPid(userId, callPid);
    auto it = tempPasteboard->imeMap_.Find(userId);
    auto hasPid = it.first;
    EXPECT_NE(hasPid, true);

    tempPasteboard->imeMap_.InsertOrAssign(userId, callPid);
    it = tempPasteboard->imeMap_.Find(userId);
    hasPid = it.first;
    EXPECT_EQ(hasPid, true);

    tempPasteboard->ClearInputMethodPidByPid(userId, callPid);
    it = tempPasteboard->imeMap_.Find(userId);
    hasPid = it.first;
    EXPECT_NE(hasPid, true);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SetInputMethodPidTest006 end");
}

/**
 * @tc.name: SetLocalPasteFlag001
 * @tc.desc: test Func SetLocalPasteFlag
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardServiceSetDataTest, SetLocalPasteFlag001, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SetLocalPasteFlag001 start");
    std::shared_ptr<PasteboardService> tempPasteboard = std::make_shared<PasteboardService>();
    EXPECT_NE(tempPasteboard, nullptr);
    bool isCrossPaste = false;
    uint32_t tokenId = 0x123456;
    PasteData pasteData;
    tempPasteboard->SetLocalPasteFlag(isCrossPaste, tokenId, pasteData);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SetLocalPasteFlag001 end");
}

/**
 * @tc.name: SetCriticalTimerTest001
 * @tc.desc: test Func SetCriticalTimer
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardServiceSetDataTest, SetCriticalTimerTest001, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SetCriticalTimerTest001 start");
    constexpr int32_t userId = 111;
    auto tempPasteboard = std::make_shared<PasteboardService>();
    EXPECT_NE(tempPasteboard, nullptr);
    tempPasteboard->OnAddMemoryManager();
    tempPasteboard->SetCriticalTimer();
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SetCriticalTimerTest001 end");
}

/**
 * @tc.name: SetCriticalTimerTest002
 * @tc.desc: test Func SetCriticalTimer
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardServiceSetDataTest, SetCriticalTimerTest002, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SetCriticalTimerTest002 start");
    constexpr int32_t userId = 111;
    auto tempPasteboard = std::make_shared<PasteboardService>();
    EXPECT_NE(tempPasteboard, nullptr);
    tempPasteboard->ffrtTimer_ = nullptr;
    tempPasteboard->SetCriticalTimer();
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SetCriticalTimerTest002 end");
}

/**
 * @tc.name: SetCriticalTimerTest003
 * @tc.desc: test Func SetCriticalTimer
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardServiceSetDataTest, SetCriticalTimerTest003, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SetCriticalTimerTest003 start");
    constexpr int32_t userId = 111;
    auto tempPasteboard = std::make_shared<PasteboardService>();
    EXPECT_NE(tempPasteboard, nullptr);
    tempPasteboard->OnAddMemoryManager();
    tempPasteboard->isCritical_ = true;
    tempPasteboard->SetCriticalTimer();
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SetCriticalTimerTest003 end");
}

/**
 * @tc.name: SetCriticalTimerTest004
 * @tc.desc: test Func SetCriticalTimer
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardServiceSetDataTest, SetCriticalTimerTest004, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SetCriticalTimerTest004 start");
    constexpr int32_t userId = 111;
    auto tempPasteboard = std::make_shared<PasteboardService>();
    EXPECT_NE(tempPasteboard, nullptr);
    tempPasteboard->OnAddMemoryManager();
    tempPasteboard->isCritical_ = false;
    tempPasteboard->SetCriticalTimer();
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SetCriticalTimerTest004 end");
}

/**
 * @tc.name: SaveData001
 * @tc.desc: test Func SaveData
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardServiceSetDataTest, SaveData001, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SaveData001 start");
    std::shared_ptr<PasteboardService> tempPasteboard = std::make_shared<PasteboardService>();
    EXPECT_NE(tempPasteboard, nullptr);

    PasteData pasteData;
    sptr<PasteboardDelayGetterImpl> delayGetter = sptr<PasteboardDelayGetterImpl>::MakeSptr();
    EXPECT_NE(delayGetter, nullptr);

    sptr<PasteboardEntryGetterImpl> entryGetter = sptr<PasteboardEntryGetterImpl>::MakeSptr();
    EXPECT_NE(entryGetter, nullptr);

    int64_t dataSize = 0;
    AppInfo appInfo;
    appInfo.userId = 100;
    tempPasteboard->SaveData(appInfo, pasteData, dataSize, delayGetter, entryGetter);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SaveData001 end");
}

/**
 * @tc.name: SaveData002
 * @tc.desc: SaveData002
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardServiceSetDataTest, SaveData002, TestSize.Level1)
{
    std::shared_ptr<PasteboardService> tempPasteboard = std::make_shared<PasteboardService>();
    EXPECT_NE(tempPasteboard, nullptr);
    PasteData pasteData;
    sptr<PasteboardDelayGetterImpl> delayGetter = nullptr;
    sptr<PasteboardEntryGetterImpl> entryGetter = sptr<PasteboardEntryGetterImpl>::MakeSptr();
    ASSERT_NE(entryGetter, nullptr);
    int64_t dataSize = 0;
    AppInfo appInfo;
    appInfo.userId = 100;
    int32_t ret = tempPasteboard->SaveData(appInfo, pasteData, dataSize, delayGetter, entryGetter);
    EXPECT_EQ(ret, static_cast<int32_t>(PasteboardError::E_OK));
}

/**
 * @tc.name: SaveData003
 * @tc.desc: SaveData003
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardServiceSetDataTest, SaveData003, TestSize.Level1)
{
    std::shared_ptr<PasteboardService> tempPasteboard = std::make_shared<PasteboardService>();
    EXPECT_NE(tempPasteboard, nullptr);
    PasteData pasteData;
    sptr<PasteboardDelayGetterImpl> delayGetter = sptr<PasteboardDelayGetterImpl>::MakeSptr();
    ASSERT_NE(delayGetter, nullptr);
    sptr<PasteboardEntryGetterImpl> entryGetter = nullptr;
    int64_t dataSize = 0;
    AppInfo appInfo;
    appInfo.userId = 100;
    int32_t ret = tempPasteboard->SaveData(appInfo, pasteData, dataSize, delayGetter, entryGetter);
    EXPECT_EQ(ret, static_cast<int32_t>(PasteboardError::E_OK));
}

/**
 * @tc.name: SaveData004
 * @tc.desc: SaveData004
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardServiceSetDataTest, SaveData004, TestSize.Level1)
{
    std::shared_ptr<PasteboardService> tempPasteboard = std::make_shared<PasteboardService>();
    EXPECT_NE(tempPasteboard, nullptr);
    PasteData pasteData;
    sptr<PasteboardDelayGetterImpl> delayGetter = sptr<PasteboardDelayGetterImpl>::MakeSptr();
    ASSERT_NE(delayGetter, nullptr);
    sptr<PasteboardEntryGetterImpl> entryGetter = sptr<PasteboardEntryGetterImpl>::MakeSptr();
    ASSERT_NE(entryGetter, nullptr);
    int64_t dataSize = INT64_MAX;
    AppInfo appInfo;
    appInfo.userId = 100;
    int32_t ret = tempPasteboard->SaveData(appInfo, pasteData, dataSize, delayGetter, entryGetter);
    EXPECT_EQ(ret, static_cast<int32_t>(PasteboardError::E_OK));
}

/**
 * @tc.name: WriteRawDataTest001
 * @tc.desc: test Func WriteRawData
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardServiceSetDataTest, WriteRawDataTest001, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "WriteRawDataTest001 start");
    auto service = std::make_shared<PasteboardService>();
    char rawData[] = "testData";
    int32_t fd = INT32_NEGATIVE_NUMBER;
    bool result = service->WriteRawData(rawData, sizeof(rawData), fd);
    EXPECT_EQ(result, true);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "WriteRawDataTest001 end");
}

/**
 * @tc.name: WriteRawDataTest002
 * @tc.desc: test Func WriteRawData
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardServiceSetDataTest, WriteRawDataTest002, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "WriteRawDataTest002 start");
    auto tempPasteboard = std::make_shared<PasteboardService>();
    EXPECT_NE(tempPasteboard, nullptr);

    int serFd = 0;
    int64_t size = 10;

    bool result = tempPasteboard->WriteRawData(nullptr, size, serFd);
    EXPECT_FALSE(result);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "WriteRawDataTest002 end");
}

/**
 * @tc.name: WriteRawDataTest003
 * @tc.desc: test Func WriteRawData
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardServiceSetDataTest, WriteRawDataTest003, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "WriteRawDataTest003 start");
    auto tempPasteboard = std::make_shared<PasteboardService>();
    EXPECT_NE(tempPasteboard, nullptr);

    int serFd = 0;
    char data[10];

    bool result = tempPasteboard->WriteRawData(data, 0, serFd);
    EXPECT_FALSE(result);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "WriteRawDataTest003 end");
}

/**
 * @tc.name: WritePasteDataTest001
 * @tc.desc: test Func WritePasteDataTest
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardServiceSetDataTest, WritePasteDataTest001, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "WritePasteDataTest001 start");
    int fd = -1;
    int64_t rawDataSize = 0;
    std::vector<uint8_t> buffer;
    PasteData output;
    bool hasData = false;

    PasteData input;
    input.AddTextRecord("test");
    bool result = input.Encode(buffer);
    ASSERT_TRUE(result);

    rawDataSize = static_cast<int64_t>(buffer.size());
    MessageParcelWarp messageData;
    ASSERT_TRUE(rawDataSize <= MIN_ASHMEM_DATA_SIZE);

    fd = messageData.CreateTmpFd();
    ASSERT_TRUE(fd >= 0);

    auto tempPasteboard = std::make_shared<PasteboardService>();
    auto ret = tempPasteboard->WritePasteData(fd, rawDataSize, buffer, output, hasData);
    EXPECT_EQ(static_cast<int32_t>(PasteboardError::E_OK), ret);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "WritePasteDataTest001 end");
}

/**
 * @tc.name: WritePasteDataTest002
 * @tc.desc: test Func WritePasteDataTest
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardServiceSetDataTest, WritePasteDataTest002, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "WritePasteDataTest002 start");
    int fd = -1;
    int64_t rawDataSize = 0;
    std::vector<uint8_t> buffer;
    PasteData output;
    bool hasData = false;

    PasteData input;
    std::string text = "test";
    for (uint32_t i = 0; i < LOOP_COUNT; ++i) {
        text += TEST_ENTITY_TEXT;
    }
    input.AddTextRecord(text);
    bool result = input.Encode(buffer);
    ASSERT_TRUE(result);

    rawDataSize = static_cast<int64_t>(buffer.size());
    MessageParcelWarp messageData;
    MessageParcel parcelData;
    ASSERT_TRUE(rawDataSize > MIN_ASHMEM_DATA_SIZE);

    result = messageData.WriteRawData(parcelData, buffer.data(), buffer.size());
    ASSERT_TRUE(result);

    fd = messageData.GetWriteDataFd();
    buffer.clear();
    auto tempPasteboard = std::make_shared<PasteboardService>();
    auto ret = tempPasteboard->WritePasteData(fd, rawDataSize, buffer, output, hasData);
    EXPECT_EQ(static_cast<int32_t>(PasteboardError::E_OK), ret);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "WritePasteDataTest002 end");
}

/**
 * @tc.name: WritePasteDataTest003
 * @tc.desc: test Func WritePasteDataTest
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardServiceSetDataTest, WritePasteDataTest003, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "WritePasteDataTest003 start");
    int fd = -1;
    int64_t rawDataSize = 0;
    std::vector<uint8_t> buffer;
    PasteData output;
    bool hasData = false;

    PasteData input;
    std::string text = "test";
    for (uint32_t i = 0; i < LOOP_COUNT; ++i) {
        text += TEST_ENTITY_TEXT;
    }
    input.AddTextRecord(text);
    bool result = input.Encode(buffer);
    ASSERT_TRUE(result);

    rawDataSize = static_cast<int64_t>(buffer.size() + 1);
    MessageParcelWarp messageData;
    MessageParcel parcelData;
    ASSERT_TRUE(rawDataSize > MIN_ASHMEM_DATA_SIZE);

    result = messageData.WriteRawData(parcelData, buffer.data(), buffer.size());
    ASSERT_TRUE(result);

    fd = messageData.GetWriteDataFd();
    buffer.clear();
    auto tempPasteboard = std::make_shared<PasteboardService>();
    auto ret = tempPasteboard->WritePasteData(fd, rawDataSize, buffer, output, hasData);
    EXPECT_EQ(static_cast<int32_t>(PasteboardError::INVALID_DATA_SIZE), ret);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "WritePasteDataTest003 end");
}

/**
 * @tc.name: WritePasteDataTest004
 * @tc.desc: test Func WritePasteDataTest
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardServiceSetDataTest, WritePasteDataTest004, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "WritePasteDataTest004 start");
    int fd = -1;
    int64_t rawDataSize = 0;
    std::vector<uint8_t> buffer;
    PasteData output;
    bool hasData = false;

    PasteData input;
    std::string text = "test";
    for (uint32_t i = 0; i < LOOP_COUNT; ++i) {
        text += TEST_ENTITY_TEXT_CN_50;
    }
    input.AddTextRecord(text);
    bool result = input.Encode(buffer);
    ASSERT_TRUE(result);

    rawDataSize = static_cast<int64_t>(buffer.size());
    MessageParcelWarp messageData;
    MessageParcel parcelData;
    ASSERT_TRUE(rawDataSize > MIN_ASHMEM_DATA_SIZE);

    result = messageData.WriteRawData(parcelData, buffer.data(), buffer.size());
    ASSERT_TRUE(result);

    fd = messageData.GetWriteDataFd();
    buffer.clear();
    auto tempPasteboard = std::make_shared<PasteboardService>();
    auto ret = tempPasteboard->WritePasteData(fd, rawDataSize, buffer, output, hasData);
    EXPECT_EQ(static_cast<int32_t>(PasteboardError::E_OK), ret);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "WritePasteDataTest004 end");
}

/**
 * @tc.name: WritePasteDataTest005
 * @tc.desc: test Func WritePasteDataTest
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardServiceSetDataTest, WritePasteDataTest005, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "WritePasteDataTest005 start");
    int fd = -1;
    int64_t rawDataSize = 0;
    std::vector<uint8_t> buffer;
    PasteData output;
    bool hasData = false;

    PasteData input;
    std::string text = "test";
    for (uint32_t i = 0; i < LOOP_COUNT; ++i) {
        text += TEST_ENTITY_TEXT_CN_50;
    }
    input.AddTextRecord(text);
    bool result = input.Encode(buffer);
    ASSERT_TRUE(result);

    rawDataSize = static_cast<int64_t>(buffer.size() + 1);
    MessageParcelWarp messageData;
    MessageParcel parcelData;
    ASSERT_TRUE(rawDataSize > MIN_ASHMEM_DATA_SIZE);

    result = messageData.WriteRawData(parcelData, buffer.data(), buffer.size());
    ASSERT_TRUE(result);

    fd = messageData.GetWriteDataFd();
    buffer.clear();
    auto tempPasteboard = std::make_shared<PasteboardService>();
    auto ret = tempPasteboard->WritePasteData(fd, rawDataSize, buffer, output, hasData);
    EXPECT_EQ(static_cast<int32_t>(PasteboardError::INVALID_DATA_SIZE), ret);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "WritePasteDataTest005 end");
}

/**
 * @tc.name: WritePasteDataTest006
 * @tc.desc: test Func WritePasteDataTest
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardServiceSetDataTest, WritePasteDataTest006, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "WritePasteDataTest006 start");
    int fd = -1;
    int64_t rawDataSize = 0;
    std::vector<uint8_t> buffer;
    PasteData output;
    bool hasData = false;

    PasteData input;
    std::string text = "test";
    for (uint32_t i = 0; i < LOOP_COUNT; ++i) {
        text += TEST_ENTITY_TEXT_CN_10;
    }
    input.AddTextRecord(text);
    bool result = input.Encode(buffer);
    ASSERT_TRUE(result);

    rawDataSize = static_cast<int64_t>(buffer.size());
    MessageParcelWarp messageData;
    MessageParcel parcelData;
    ASSERT_TRUE(rawDataSize > MIN_ASHMEM_DATA_SIZE);

    result = messageData.WriteRawData(parcelData, buffer.data(), buffer.size());
    ASSERT_TRUE(result);

    fd = messageData.GetWriteDataFd();
    buffer.clear();
    auto tempPasteboard = std::make_shared<PasteboardService>();
    auto ret = tempPasteboard->WritePasteData(fd, rawDataSize, buffer, output, hasData);
    EXPECT_EQ(static_cast<int32_t>(PasteboardError::E_OK), ret);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "WritePasteDataTest006 end");
}

/**
 * @tc.name: WritePasteDataTest007
 * @tc.desc: test Func WritePasteDataTest
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardServiceSetDataTest, WritePasteDataTest007, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "WritePasteDataTest007 start");
    int fd = -1;
    int64_t rawDataSize = 0;
    std::vector<uint8_t> buffer;
    PasteData output;
    bool hasData = false;

    PasteData input;
    std::string text = "test";
    for (uint32_t i = 0; i < LOOP_COUNT; ++i) {
        text += TEST_ENTITY_TEXT_CN_10;
    }
    input.AddTextRecord(text);
    bool result = input.Encode(buffer);
    ASSERT_TRUE(result);

    rawDataSize = static_cast<int64_t>(buffer.size() + 1);
    MessageParcelWarp messageData;
    MessageParcel parcelData;
    ASSERT_TRUE(rawDataSize > MIN_ASHMEM_DATA_SIZE);

    result = messageData.WriteRawData(parcelData, buffer.data(), buffer.size());
    ASSERT_TRUE(result);

    fd = messageData.GetWriteDataFd();
    buffer.clear();
    auto tempPasteboard = std::make_shared<PasteboardService>();
    auto ret = tempPasteboard->WritePasteData(fd, rawDataSize, buffer, output, hasData);
    EXPECT_EQ(static_cast<int32_t>(PasteboardError::INVALID_DATA_SIZE), ret);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "WritePasteDataTest007 end");
}

/**
 * @tc.name: WritePasteDataTest008
 * @tc.desc: test Func WritePasteDataTest
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardServiceSetDataTest, WritePasteDataTest008, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "WritePasteDataTest008 start");
    int fd = -1;
    int64_t rawDataSize = 0;
    std::vector<uint8_t> buffer;
    PasteData output;
    bool hasData = false;

    PasteData input;
    std::string text = "test";
    for (uint32_t i = 0; i < LOOP_COUNT; ++i) {
        text += TEST_ENTITY_TEXT_CN_5;
    }
    input.AddTextRecord(text);
    bool result = input.Encode(buffer);
    ASSERT_TRUE(result);

    rawDataSize = static_cast<int64_t>(buffer.size());
    MessageParcelWarp messageData;
    MessageParcel parcelData;
    ASSERT_TRUE(rawDataSize > MIN_ASHMEM_DATA_SIZE);

    result = messageData.WriteRawData(parcelData, buffer.data(), buffer.size());
    ASSERT_TRUE(result);

    fd = messageData.GetWriteDataFd();
    buffer.clear();
    auto tempPasteboard = std::make_shared<PasteboardService>();
    auto ret = tempPasteboard->WritePasteData(fd, rawDataSize, buffer, output, hasData);
    EXPECT_EQ(static_cast<int32_t>(PasteboardError::E_OK), ret);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "WritePasteDataTest008 end");
}

/**
 * @tc.name: WritePasteDataTest009
 * @tc.desc: test Func WritePasteDataTest
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardServiceSetDataTest, WritePasteDataTest009, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "WritePasteDataTest009 start");
    int fd = -1;
    int64_t rawDataSize = 0;
    std::vector<uint8_t> buffer;
    PasteData output;
    bool hasData = false;

    PasteData input;
    std::string text = "test";
    for (uint32_t i = 0; i < LOOP_COUNT; ++i) {
        text += TEST_ENTITY_TEXT_CN_5;
    }
    input.AddTextRecord(text);
    bool result = input.Encode(buffer);
    ASSERT_TRUE(result);

    rawDataSize = static_cast<int64_t>(buffer.size() + 1);
    MessageParcelWarp messageData;
    MessageParcel parcelData;
    ASSERT_TRUE(rawDataSize > MIN_ASHMEM_DATA_SIZE);

    result = messageData.WriteRawData(parcelData, buffer.data(), buffer.size());
    ASSERT_TRUE(result);

    fd = messageData.GetWriteDataFd();
    buffer.clear();
    auto tempPasteboard = std::make_shared<PasteboardService>();
    auto ret = tempPasteboard->WritePasteData(fd, rawDataSize, buffer, output, hasData);
    EXPECT_EQ(static_cast<int32_t>(PasteboardError::INVALID_DATA_SIZE), ret);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "WritePasteDataTest009 end");
}

static std::shared_ptr<PasteDataRecord> BuildVirtualFileRecord(const std::string &fileId,
    const std::string &fileName, int32_t fileType)
{
    auto obj = std::make_shared<UDMF::Object>();
    obj->value_["id"] = fileId;
    obj->value_["name"] = fileName;
    obj->value_["type"] = fileType;
    constexpr const char *VIRTUAL_FILE_UTD = "general.virtual-file";
    auto record = std::make_shared<PasteDataRecord>();
    record->AddEntry(VIRTUAL_FILE_UTD, std::make_shared<PasteDataEntry>(VIRTUAL_FILE_UTD, obj));
    return record;
}

/**
 * @tc.name: HandleVirtualFile_LongFileId_Skipped
 * @tc.desc: A virtual file record whose fileId exceeds MAX_VIRTUAL_FILE_ID_BYTES is skipped.
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardServiceSetDataTest, HandleVirtualFile_LongFileId_Skipped, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "HandleVirtualFile_LongFileId_Skipped start");
    auto service = std::make_shared<PasteboardService>();
    ASSERT_NE(service, nullptr);
    PasteData pasteData;
    std::string longFileId(1025, 'a');
    pasteData.AddRecord(BuildVirtualFileRecord(longFileId, "valid.txt", 0));
    pasteData.AddRecord(BuildVirtualFileRecord("validId", "ok.txt", 0));
    AppInfo appInfo;
    appInfo.userId = 100;
    service->HandleVirtualFile(pasteData, nullptr, appInfo, 1000);
    auto records = pasteData.AllRecords();
    ASSERT_EQ(records.size(), 2u);
    EXPECT_EQ(records[0]->GetUri(), nullptr);
    ASSERT_NE(records[1]->GetUri(), nullptr);
    std::string uriStr = records[1]->GetUri()->ToString();
    EXPECT_EQ(uriStr.find("file:///data/service/el2/"), 0u);
    EXPECT_NE(uriStr.find("/clipboard_fuse/files/"), std::string::npos);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "HandleVirtualFile_LongFileId_Skipped end");
}

/**
 * @tc.name: HandleVirtualFile_LongFileName_Skipped
 * @tc.desc: A virtual file record whose fileName exceeds MAX_VIRTUAL_FILE_NAME_BYTES is skipped.
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardServiceSetDataTest, HandleVirtualFile_LongFileName_Skipped, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "HandleVirtualFile_LongFileName_Skipped start");
    auto service = std::make_shared<PasteboardService>();
    ASSERT_NE(service, nullptr);
    PasteData pasteData;
    std::string longFileName(256, 'b');
    pasteData.AddRecord(BuildVirtualFileRecord("id1", longFileName, 0));
    pasteData.AddRecord(BuildVirtualFileRecord("id2", "ok.txt", 0));
    AppInfo appInfo;
    appInfo.userId = 100;
    service->HandleVirtualFile(pasteData, nullptr, appInfo, 1000);
    auto records = pasteData.AllRecords();
    ASSERT_EQ(records.size(), 2u);
    EXPECT_EQ(records[0]->GetUri(), nullptr);
    ASSERT_NE(records[1]->GetUri(), nullptr);
    std::string uriStr = records[1]->GetUri()->ToString();
    EXPECT_EQ(uriStr.find("file:///data/service/el2/"), 0u);
    EXPECT_NE(uriStr.find("/clipboard_fuse/files/"), std::string::npos);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "HandleVirtualFile_LongFileName_Skipped end");
}

/**
 * @tc.name: HandleVirtualFile_PathSeparator_Rejected
 * @tc.desc: A virtual file record whose fileId or fileName contains a path separator is skipped.
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardServiceSetDataTest, HandleVirtualFile_PathSeparator_Rejected, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "HandleVirtualFile_PathSeparator_Rejected start");
    auto service = std::make_shared<PasteboardService>();
    ASSERT_NE(service, nullptr);
    PasteData pasteData;
    pasteData.AddRecord(BuildVirtualFileRecord("bad/id", "ok1.txt", 0));
    pasteData.AddRecord(BuildVirtualFileRecord("id2", "bad/name.txt", 0));
    pasteData.AddRecord(BuildVirtualFileRecord("id3", "ok3.txt", 0));
    AppInfo appInfo;
    appInfo.userId = 100;
    service->HandleVirtualFile(pasteData, nullptr, appInfo, 1000);
    auto records = pasteData.AllRecords();
    ASSERT_EQ(records.size(), 3u);
    EXPECT_EQ(records[0]->GetUri(), nullptr);
    EXPECT_EQ(records[1]->GetUri(), nullptr);
    ASSERT_NE(records[2]->GetUri(), nullptr);
    std::string uriStr = records[2]->GetUri()->ToString();
    EXPECT_EQ(uriStr.find("file:///data/service/el2/"), 0u);
    EXPECT_NE(uriStr.find("/clipboard_fuse/files/"), std::string::npos);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "HandleVirtualFile_PathSeparator_Rejected end");
}

/**
 * @tc.name: HandleVirtualFile_TooManyFiles_Capped
 * @tc.desc: Only the first MAX_VIRTUAL_FILE_COUNT virtual file records are processed.
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardServiceSetDataTest, HandleVirtualFile_TooManyFiles_Capped, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "HandleVirtualFile_TooManyFiles_Capped start");
    auto service = std::make_shared<PasteboardService>();
    ASSERT_NE(service, nullptr);
    PasteData pasteData;
    constexpr size_t EXPECTED_PROCESSED = 4096;
    for (size_t i = 0; i <= EXPECTED_PROCESSED; ++i) {
        pasteData.AddRecord(
            BuildVirtualFileRecord("id" + std::to_string(i), "f" + std::to_string(i) + ".txt", 0));
    }
    AppInfo appInfo;
    appInfo.userId = 100;
    service->HandleVirtualFile(pasteData, nullptr, appInfo, 1000);
    auto records = pasteData.AllRecords();
    ASSERT_EQ(records.size(), EXPECTED_PROCESSED + 1);
    size_t withUri = 0;
    bool formatChecked = false;
    for (const auto &record : records) {
        if (record && record->GetUri() != nullptr) {
            withUri++;
            if (!formatChecked) {
                std::string uriStr = record->GetUri()->ToString();
                EXPECT_EQ(uriStr.find("file:///data/service/el2/"), 0u);
                EXPECT_NE(uriStr.find("/clipboard_fuse/files/"), std::string::npos);
                formatChecked = true;
            }
        }
    }
    EXPECT_EQ(withUri, EXPECTED_PROCESSED);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "HandleVirtualFile_TooManyFiles_Capped end");
}

/**
 * @tc.name: HandleVirtualFile_UriFormat_001
 * @tc.desc: Generated URI should use file:// scheme with FUSE path and numeric dataId/recordId.
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardServiceSetDataTest, HandleVirtualFile_UriFormat_001, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "HandleVirtualFile_UriFormat_001 start");
    auto service = std::make_shared<PasteboardService>();
    ASSERT_NE(service, nullptr);
    PasteData pasteData;
    pasteData.AddRecord(BuildVirtualFileRecord("fileIdA", "alpha.txt", 0));
    pasteData.AddRecord(BuildVirtualFileRecord("fileIdB", "beta.txt", 0));
    AppInfo appInfo;
    appInfo.userId = 100;
    service->HandleVirtualFile(pasteData, nullptr, appInfo, 1000);
    auto records = pasteData.AllRecords();
    ASSERT_EQ(records.size(), 2u);
    ASSERT_NE(records[0]->GetUri(), nullptr);
    ASSERT_NE(records[1]->GetUri(), nullptr);
    std::string firstUri = records[0]->GetUri()->ToString();
    std::string secondUri = records[1]->GetUri()->ToString();
    // URI should use file:// scheme with the FUSE mount path
    constexpr const char *URI_PREFIX = "file:///data/service/el2/clipboard_fuse/files/";
    EXPECT_EQ(firstUri.find(URI_PREFIX), 0u);
    EXPECT_EQ(secondUri.find(URI_PREFIX), 0u);
    // Extract suffix after the base path: <dataId>/<recordId>/<fileName>
    std::string firstSuffix = firstUri.substr(std::string(URI_PREFIX).size());
    std::string secondSuffix = secondUri.substr(std::string(URI_PREFIX).size());
    // Both records share the same dataId (from the same PasteData)
    size_t firstSlash = firstSuffix.find('/');
    size_t secondSlash = secondSuffix.find('/');
    ASSERT_NE(firstSlash, std::string::npos);
    ASSERT_NE(secondSlash, std::string::npos);
    std::string firstDataId = firstSuffix.substr(0, firstSlash);
    std::string secondDataId = secondSuffix.substr(0, secondSlash);
    EXPECT_EQ(firstDataId, secondDataId);
    // Suffix has format <dataId>/<recordId>/<fileName> — two slashes total
    EXPECT_EQ(std::count(firstSuffix.begin(), firstSuffix.end(), '/'), 2);
    EXPECT_EQ(std::count(secondSuffix.begin(), secondSuffix.end(), '/'), 2);
    // File names should be preserved at the end
    EXPECT_EQ(firstSuffix.substr(firstSuffix.rfind('/') + 1), "alpha.txt");
    EXPECT_EQ(secondSuffix.substr(secondSuffix.rfind('/') + 1), "beta.txt");
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "HandleVirtualFile_UriFormat_001 end");
}

/**
 * @tc.name: SetPasteDataByUserTest001
 * @tc.desc: SetPasteData rejects invalid userId (0) via SA path
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardServiceSetDataTest, SetPasteDataByUserTest001, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SetPasteDataByUserTest001 start");
    auto tempPasteboard = std::make_shared<PasteboardService>();
    EXPECT_NE(tempPasteboard, nullptr);
    std::vector<uint8_t> buffer = { 'h', 'e', 'l', 'l', 'o' };
    int32_t result = tempPasteboard->SetPasteData(0, -1, 0, buffer, nullptr, nullptr);
    EXPECT_EQ(result, static_cast<int32_t>(PasteboardError::INVALID_USERID_ERROR));
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SetPasteDataByUserTest001 end");
}

/**
 * @tc.name: SetPasteDataByUserTest002
 * @tc.desc: SetPasteData rejects invalid userId (negative) via SA path
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardServiceSetDataTest, SetPasteDataByUserTest002, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SetPasteDataByUserTest002 start");
    auto tempPasteboard = std::make_shared<PasteboardService>();
    EXPECT_NE(tempPasteboard, nullptr);
    std::vector<uint8_t> buffer = { 'h', 'e', 'l', 'l', 'o' };
    int32_t result = tempPasteboard->SetPasteData(-1, -1, 0, buffer, nullptr, nullptr);
    EXPECT_EQ(result, static_cast<int32_t>(PasteboardError::INVALID_USERID_ERROR));
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SetPasteDataByUserTest002 end");
}

/**
 * @tc.name: SetPasteDataOnlyByUserTest001
 * @tc.desc: SetPasteDataOnly rejects invalid userId via SA path
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardServiceSetDataTest, SetPasteDataOnlyByUserTest001, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SetPasteDataOnlyByUserTest001 start");
    auto tempPasteboard = std::make_shared<PasteboardService>();
    EXPECT_NE(tempPasteboard, nullptr);
    std::vector<uint8_t> buffer = { 'h', 'e', 'l', 'l', 'o' };
    int32_t result = tempPasteboard->SetPasteDataOnly(0, -1, 0, buffer);
    EXPECT_EQ(result, static_cast<int32_t>(PasteboardError::INVALID_USERID_ERROR));
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SetPasteDataOnlyByUserTest001 end");
}

/**
 * @tc.name: SetPasteDataDelayDataByUserTest001
 * @tc.desc: SetPasteDataDelayData rejects invalid userId via SA path
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardServiceSetDataTest, SetPasteDataDelayDataByUserTest001, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SetPasteDataDelayDataByUserTest001 start");
    auto tempPasteboard = std::make_shared<PasteboardService>();
    EXPECT_NE(tempPasteboard, nullptr);
    std::vector<uint8_t> buffer = { 'h', 'e', 'l', 'l', 'o' };
    int32_t result = tempPasteboard->SetPasteDataDelayData(0, -1, 0, buffer, nullptr);
    EXPECT_EQ(result, static_cast<int32_t>(PasteboardError::INVALID_USERID_ERROR));
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SetPasteDataDelayDataByUserTest001 end");
}

/**
 * @tc.name: SetPasteDataEntryDataByUserTest001
 * @tc.desc: SetPasteDataEntryData rejects invalid userId via SA path
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardServiceSetDataTest, SetPasteDataEntryDataByUserTest001, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SetPasteDataEntryDataByUserTest001 start");
    auto tempPasteboard = std::make_shared<PasteboardService>();
    EXPECT_NE(tempPasteboard, nullptr);
    std::vector<uint8_t> buffer = { 'h', 'e', 'l', 'l', 'o' };
    int32_t result = tempPasteboard->SetPasteDataEntryData(0, -1, 0, buffer, nullptr);
    EXPECT_EQ(result, static_cast<int32_t>(PasteboardError::INVALID_USERID_ERROR));
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SetPasteDataEntryDataByUserTest001 end");
}

// ===== Virtual-File Helper Function Branch Tests =====

static std::shared_ptr<UDMF::Object> BuildVirtualFileObject(const std::string &fileId,
    const std::string &fileName, int64_t fileSize = 0, int64_t modifyTime = 0)
{
    auto obj = std::make_shared<UDMF::Object>();
    obj->value_["id"] = fileId;
    obj->value_["name"] = fileName;
    obj->value_["size"] = fileSize;
    obj->value_["modifyTime"] = modifyTime;
    return obj;
}

/**
 * @tc.name: GenerateVirtualUri_001
 * @tc.desc: GenerateVirtualUri should produce file:// scheme with dataId/recordId/fileName path
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardServiceSetDataTest, GenerateVirtualUri_001, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "GenerateVirtualUri_001 start");
    auto service = std::make_shared<PasteboardService>();
    ASSERT_NE(service, nullptr);
    std::string uri = service->GenerateVirtualUri(1, 10, "test.txt");
    EXPECT_EQ(uri.find("file://"), 0u);
    EXPECT_NE(uri.find("/1/"), std::string::npos);
    EXPECT_NE(uri.find("/10/"), std::string::npos);
    EXPECT_NE(uri.find("test.txt"), std::string::npos);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "GenerateVirtualUri_001 end");
}

/**
 * @tc.name: BuildFuseNodeTree_NullEntry_001
 * @tc.desc: BuildFuseNodeTree should return nullptr when entry is null
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardServiceSetDataTest, BuildFuseNodeTree_NullEntry_001, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "BuildFuseNodeTree_NullEntry_001 start");
    auto service = std::make_shared<PasteboardService>();
    ASSERT_NE(service, nullptr);
    AppInfo appInfo;
    appInfo.userId = 100;
    auto info = service->BuildFuseNodeTree(nullptr, nullptr, appInfo, 1, 10);
    EXPECT_EQ(info, nullptr);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "BuildFuseNodeTree_NullEntry_001 end");
}

/**
 * @tc.name: BuildFuseNodeTree_EmptyIdName_001
 * @tc.desc: BuildFuseNodeTree should return nullptr when both fileId and fileName are empty
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardServiceSetDataTest, BuildFuseNodeTree_EmptyIdName_001, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "BuildFuseNodeTree_EmptyIdName_001 start");
    auto service = std::make_shared<PasteboardService>();
    ASSERT_NE(service, nullptr);
    auto obj = BuildVirtualFileObject("", "");
    auto entry = std::make_shared<PasteDataEntry>("general.virtual-file", obj);
    AppInfo appInfo;
    appInfo.userId = 100;
    auto info = service->BuildFuseNodeTree(entry, nullptr, appInfo, 1, 10);
    EXPECT_EQ(info, nullptr);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "BuildFuseNodeTree_EmptyIdName_001 end");
}

/**
 * @tc.name: BuildFuseNodeTree_PathSeparator_001
 * @tc.desc: BuildFuseNodeTree should return nullptr when fileId or fileName contains path separator
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardServiceSetDataTest, BuildFuseNodeTree_PathSeparator_001, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "BuildFuseNodeTree_PathSeparator_001 start");
    auto service = std::make_shared<PasteboardService>();
    ASSERT_NE(service, nullptr);
    AppInfo appInfo;
    appInfo.userId = 100;
    // fileId with slash
    auto obj1 = BuildVirtualFileObject("bad/id", "ok.txt");
    auto entry1 = std::make_shared<PasteDataEntry>("general.virtual-file", obj1);
    EXPECT_EQ(service->BuildFuseNodeTree(entry1, nullptr, appInfo, 1, 10), nullptr);
    // fileName with backslash
    auto obj2 = BuildVirtualFileObject("okId", "bad\\name");
    auto entry2 = std::make_shared<PasteDataEntry>("general.virtual-file", obj2);
    EXPECT_EQ(service->BuildFuseNodeTree(entry2, nullptr, appInfo, 1, 10), nullptr);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "BuildFuseNodeTree_PathSeparator_001 end");
}

/**
 * @tc.name: BuildFuseNodeTree_LengthOverflow_001
 * @tc.desc: BuildFuseNodeTree should return nullptr when fileId or fileName exceeds length limit
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardServiceSetDataTest, BuildFuseNodeTree_LengthOverflow_001, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "BuildFuseNodeTree_LengthOverflow_001 start");
    auto service = std::make_shared<PasteboardService>();
    ASSERT_NE(service, nullptr);
    AppInfo appInfo;
    appInfo.userId = 100;
    // fileId too long (>1024)
    auto obj1 = BuildVirtualFileObject(std::string(1025, 'x'), "ok.txt");
    auto entry1 = std::make_shared<PasteDataEntry>("general.virtual-file", obj1);
    EXPECT_EQ(service->BuildFuseNodeTree(entry1, nullptr, appInfo, 1, 10), nullptr);
    // fileName too long (>255)
    auto obj2 = BuildVirtualFileObject("okId", std::string(256, 'y'));
    auto entry2 = std::make_shared<PasteDataEntry>("general.virtual-file", obj2);
    EXPECT_EQ(service->BuildFuseNodeTree(entry2, nullptr, appInfo, 1, 10), nullptr);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "BuildFuseNodeTree_LengthOverflow_001 end");
}

/**
 * @tc.name: BuildFuseNodeTree_Success_001
 * @tc.desc: BuildFuseNodeTree should return valid FileInfo when entry has valid fileId and fileName
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardServiceSetDataTest, BuildFuseNodeTree_Success_001, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "BuildFuseNodeTree_Success_001 start");
    auto service = std::make_shared<PasteboardService>();
    ASSERT_NE(service, nullptr);
    auto obj = BuildVirtualFileObject("fileIdA", "alpha.txt", 2048, 5000);
    auto entry = std::make_shared<PasteDataEntry>("general.virtual-file", obj);
    AppInfo appInfo;
    appInfo.userId = 100;
    auto info = service->BuildFuseNodeTree(entry, nullptr, appInfo, 1, 10);
    ASSERT_NE(info, nullptr);
    EXPECT_EQ(info->recordId, 10u);
    EXPECT_EQ(info->id, "fileIdA");
    EXPECT_EQ(info->name, "alpha.txt");
    EXPECT_EQ(info->size, 2048);
    EXPECT_EQ(info->modifyTime, 5000);
    EXPECT_TRUE(info->IsFile());
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "BuildFuseNodeTree_Success_001 end");
}

/**
 * @tc.name: HandleVirtualFile_EmptyPasteData_001
 * @tc.desc: HandleVirtualFile should not register a provider when pasteData has no records
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardServiceSetDataTest, HandleVirtualFile_EmptyPasteData_001, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "HandleVirtualFile_EmptyPasteData_001 start");
    auto service = std::make_shared<PasteboardService>();
    ASSERT_NE(service, nullptr);
    PasteData pasteData;
    AppInfo appInfo;
    appInfo.userId = 100;
    service->HandleVirtualFile(pasteData, nullptr, appInfo, 1000);
    EXPECT_FALSE(service->fuse_->HasProvider(appInfo.userId));
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "HandleVirtualFile_EmptyPasteData_001 end");
}

/**
 * @tc.name: HandleVirtualFile_NullFuseGetter_001
 * @tc.desc: HandleVirtualFile with virtual files but null fuseGetter should generate URIs but not register provider
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardServiceSetDataTest, HandleVirtualFile_NullFuseGetter_001, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "HandleVirtualFile_NullFuseGetter_001 start");
    auto service = std::make_shared<PasteboardService>();
    ASSERT_NE(service, nullptr);
    PasteData pasteData;
    pasteData.AddRecord(BuildVirtualFileRecord("fileIdX", "x.txt", 0));
    AppInfo appInfo;
    appInfo.userId = 100;
    service->HandleVirtualFile(pasteData, nullptr, appInfo, 1000);
    auto records = pasteData.AllRecords();
    ASSERT_EQ(records.size(), 1u);
    ASSERT_NE(records[0]->GetUri(), nullptr);
    EXPECT_FALSE(service->fuse_->HasProvider(appInfo.userId));
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "HandleVirtualFile_NullFuseGetter_001 end");
}

/**
 * @tc.name: HandleVirtualFile_OnlyIdEmpty_001
 * @tc.desc: entry with empty fileName but non-empty fileId should still be processed (only both-empty is rejected)
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardServiceSetDataTest, HandleVirtualFile_OnlyIdEmpty_001, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "HandleVirtualFile_OnlyIdEmpty_001 start");
    auto service = std::make_shared<PasteboardService>();
    ASSERT_NE(service, nullptr);
    PasteData pasteData;
    // fileName empty but fileId non-empty → should be processed
    pasteData.AddRecord(BuildVirtualFileRecord("onlyId", "", 0));
    AppInfo appInfo;
    appInfo.userId = 100;
    service->HandleVirtualFile(pasteData, nullptr, appInfo, 1000);
    auto records = pasteData.AllRecords();
    ASSERT_EQ(records.size(), 1u);
    ASSERT_NE(records[0]->GetUri(), nullptr);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "HandleVirtualFile_OnlyIdEmpty_001 end");
}
} // namespace MiscServices
} // namespace OHOS