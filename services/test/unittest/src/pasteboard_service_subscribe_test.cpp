/*
 * Copyright (c) 2025-2026 Huawei Device Co., Ltd.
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
#include <thread>
#include <unistd.h>

#include "ipc_skeleton.h"
#include "common_event_manager.h"
#include "message_parcel_warp.h"
#include "pasteboard_error.h"
#include "pasteboard_hilog.h"
#include "pasteboard_observer_stub.h"
#include "pasteboard_service.h"
#include "pasteboard_time.h"
#include "paste_data_entry.h"

using namespace testing;
using namespace testing::ext;
using namespace OHOS;
using namespace OHOS::MiscServices;
using namespace std::chrono;
using namespace OHOS::Security::AccessToken;

namespace OHOS {
namespace {
const uint32_t MAX_RECOGNITION_LENGTH = 1000;
constexpr int64_t MIN_ASHMEM_DATA_SIZE = 32 * 1024;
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

class RemoteObjectCountTest : public RemoteObjectTest {
public:
    explicit RemoteObjectCountTest(std::u16string descriptor) : RemoteObjectTest(descriptor) { }
    ~RemoteObjectCountTest() { }
    bool AddDeathRecipient(const sptr<DeathRecipient> &recipient)
    {
        addCount_++;
        lastAdded_ = recipient;
        return true;
    }
    bool RemoveDeathRecipient(const sptr<DeathRecipient> &recipient)
    {
        removeCount_++;
        return true;
    }
    int32_t addCount_ = 0;
    int32_t removeCount_ = 0;
    sptr<DeathRecipient> lastAdded_;
};

class PasteboardServiceSubscribeTest : public testing::Test {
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

void PasteboardServiceSubscribeTest::SetUpTestCase(void) { }

void PasteboardServiceSubscribeTest::TearDownTestCase(void) { }

void PasteboardServiceSubscribeTest::SetUp(void) { }

void PasteboardServiceSubscribeTest::TearDown(void) { }

int32_t PasteboardServiceSubscribeTest::WritePasteData(PasteData &pasteData, std::vector<uint8_t> &buffer, int &fd,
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
 * @tc.name: SubscribeEntityObserverTest001
 * @tc.desc: test Func SubscribeEntityObserver
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardServiceSubscribeTest, SubscribeEntityObserverTest001, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SubscribeEntityObserverTest001 start");
    auto service = std::make_shared<PasteboardService>();
    EXPECT_NE(service, nullptr);

    EntityType entityType = EntityType::ADDRESS;
    uint32_t expectedDataLength = MAX_RECOGNITION_LENGTH;
    const sptr<IEntityRecognitionObserver> observer = sptr<MyTestEntityRecognitionObserver>::MakeSptr();

    int32_t result = service->SubscribeEntityObserver(entityType, expectedDataLength, observer);
    EXPECT_EQ(result, ERR_OK);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SubscribeEntityObserverTest001 end");
}

/**
 * @tc.name: SubscribeEntityObserverTest002
 * @tc.desc: test Func SubscribeEntityObserver
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardServiceSubscribeTest, SubscribeEntityObserverTest002, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SubscribeEntityObserverTest002 start");
    auto service = std::make_shared<PasteboardService>();
    EXPECT_NE(service, nullptr);

    EntityType entityType = EntityType::ADDRESS;
    uint32_t expectedDataLength = MAX_RECOGNITION_LENGTH;
    const sptr<IEntityRecognitionObserver> observer = sptr<MyTestEntityRecognitionObserver>::MakeSptr();

    int32_t result = service->SubscribeEntityObserver(entityType, expectedDataLength, observer);
    result = service->SubscribeEntityObserver(entityType, expectedDataLength, observer);
    EXPECT_EQ(result, ERR_OK);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SubscribeEntityObserverTest002 end");
}

/**
 * @tc.name: SubscribeEntityObserverTest003
 * @tc.desc: test Func SubscribeEntityObserver
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardServiceSubscribeTest, SubscribeEntityObserverTest003, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SubscribeEntityObserverTest003 start");
    auto service = std::make_shared<PasteboardService>();
    EXPECT_NE(service, nullptr);

    EntityType entityType = EntityType::ADDRESS;
    uint32_t expectedDataLength = MAX_RECOGNITION_LENGTH;
    const sptr<IEntityRecognitionObserver> observer = sptr<MyTestEntityRecognitionObserver>::MakeSptr();

    int32_t result = service->SubscribeEntityObserver(entityType, expectedDataLength, observer);
    result = service->SubscribeEntityObserver(entityType, 1, observer);
    EXPECT_EQ(result, ERR_OK);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SubscribeEntityObserverTest003 end");
}

/**
 * @tc.name: SubscribeEntityObserverTest004
 * @tc.desc: test Func SubscribeEntityObserver with over limit count
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardServiceSubscribeTest, SubscribeEntityObserverTest004, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SubscribeEntityObserverTest004 start");
    auto service = std::make_shared<PasteboardService>();
    EXPECT_NE(service, nullptr);

    EntityType entityType = EntityType::ADDRESS;
    const sptr<IEntityRecognitionObserver> observer = sptr<MyTestEntityRecognitionObserver>::MakeSptr();

    for (uint32_t i = 0; i < PasteboardService::MAX_ENTITY_OBSERVER_COUNT; i++) {
        int32_t result = service->SubscribeEntityObserver(entityType, i + 1, observer);
        EXPECT_EQ(result, ERR_OK);
    }
    int32_t result = service->SubscribeEntityObserver(entityType, PasteboardService::MAX_ENTITY_OBSERVER_COUNT + 1,
        observer);
    EXPECT_EQ(result, static_cast<int32_t>(PasteboardError::EXCEEDING_LIMIT_EXCEPTION));
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SubscribeEntityObserverTest004 end");
}

/**
 * @tc.name: SubscribeEntityObserverTest005
 * @tc.desc: test Func SubscribeEntityObserver with different entity types
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardServiceSubscribeTest, SubscribeEntityObserverTest005, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SubscribeEntityObserverTest005 start");
    auto service = std::make_shared<PasteboardService>();
    EXPECT_NE(service, nullptr);

    EntityType entityType1 = EntityType::ADDRESS;
    EntityType entityType2 = EntityType::ADDRESS;
    uint32_t expectedDataLength1 = MAX_RECOGNITION_LENGTH;
    uint32_t expectedDataLength2 = 1;
    const sptr<IEntityRecognitionObserver> observer = sptr<MyTestEntityRecognitionObserver>::MakeSptr();

    int32_t result1 = service->SubscribeEntityObserver(entityType1, expectedDataLength1, observer);
    EXPECT_EQ(result1, ERR_OK);
    int32_t result2 = service->SubscribeEntityObserver(entityType2, expectedDataLength2, observer);
    EXPECT_EQ(result2, ERR_OK);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SubscribeEntityObserverTest005 end");
}

/**
 * @tc.name: SubscribeEntityObserverTest006
 * @tc.desc: test Func SubscribeEntityObserver with invalid entityType (MAX)
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardServiceSubscribeTest, SubscribeEntityObserverTest006, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SubscribeEntityObserverTest006 start");
    auto service = std::make_shared<PasteboardService>();
    EXPECT_NE(service, nullptr);

    EntityType entityType = EntityType::MAX;
    uint32_t expectedDataLength = MAX_RECOGNITION_LENGTH;
    const sptr<IEntityRecognitionObserver> observer = sptr<MyTestEntityRecognitionObserver>::MakeSptr();

    int32_t result = service->SubscribeEntityObserver(entityType, expectedDataLength, observer);
    EXPECT_EQ(result, static_cast<int32_t>(PasteboardError::INVALID_PARAM_ERROR));
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SubscribeEntityObserverTest006 end");
}

/**
 * @tc.name: SubscribeEntityObserverTest007
 * @tc.desc: test Func SubscribeEntityObserver with nullptr observer
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardServiceSubscribeTest, SubscribeEntityObserverTest007, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SubscribeEntityObserverTest007 start");
    auto service = std::make_shared<PasteboardService>();
    EXPECT_NE(service, nullptr);

    EntityType entityType = EntityType::ADDRESS;
    uint32_t expectedDataLength = MAX_RECOGNITION_LENGTH;
    const sptr<IEntityRecognitionObserver> observer = nullptr;

    int32_t result = service->SubscribeEntityObserver(entityType, expectedDataLength, observer);
    EXPECT_EQ(result, static_cast<int32_t>(PasteboardError::INVALID_PARAM_ERROR));
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SubscribeEntityObserverTest007 end");
}

/**
 * @tc.name: SubscribeEntityObserverTest008
 * @tc.desc: test Func SubscribeEntityObserver with expectedDataLength exceeds MAX_RECOGNITION_LENGTH
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardServiceSubscribeTest, SubscribeEntityObserverTest008, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SubscribeEntityObserverTest008 start");
    auto service = std::make_shared<PasteboardService>();
    EXPECT_NE(service, nullptr);

    EntityType entityType = EntityType::ADDRESS;
    uint32_t expectedDataLength = MAX_RECOGNITION_LENGTH + 1;
    const sptr<IEntityRecognitionObserver> observer = sptr<MyTestEntityRecognitionObserver>::MakeSptr();

    int32_t result = service->SubscribeEntityObserver(entityType, expectedDataLength, observer);
    EXPECT_EQ(result, static_cast<int32_t>(PasteboardError::INVALID_PARAM_ERROR));
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SubscribeEntityObserverTest008 end");
}

/**
 * @tc.name: SubscribeEntityObserverTest009
 * @tc.desc: test Func SubscribeEntityObserver with expectedDataLength equals zero
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardServiceSubscribeTest, SubscribeEntityObserverTest009, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SubscribeEntityObserverTest009 start");
    auto service = std::make_shared<PasteboardService>();
    EXPECT_NE(service, nullptr);

    EntityType entityType = EntityType::ADDRESS;
    uint32_t expectedDataLength = 0;
    const sptr<IEntityRecognitionObserver> observer = sptr<MyTestEntityRecognitionObserver>::MakeSptr();

    int32_t result = service->SubscribeEntityObserver(entityType, expectedDataLength, observer);
    EXPECT_EQ(result, ERR_OK);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SubscribeEntityObserverTest009 end");
}

/**
 * @tc.name: SubscribeEntityObserverTest010
 * @tc.desc: test Func SubscribeEntityObserver update existing observer with same entityType and expectedDataLength
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardServiceSubscribeTest, SubscribeEntityObserverTest010, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SubscribeEntityObserverTest010 start");
    auto service = std::make_shared<PasteboardService>();
    EXPECT_NE(service, nullptr);

    EntityType entityType = EntityType::ADDRESS;
    uint32_t expectedDataLength = 100;
    const sptr<IEntityRecognitionObserver> observer1 = sptr<MyTestEntityRecognitionObserver>::MakeSptr();
    const sptr<IEntityRecognitionObserver> observer2 = sptr<MyTestEntityRecognitionObserver>::MakeSptr();

    int32_t result1 = service->SubscribeEntityObserver(entityType, expectedDataLength, observer1);
    EXPECT_EQ(result1, ERR_OK);
    int32_t result2 = service->SubscribeEntityObserver(entityType, expectedDataLength, observer2);
    EXPECT_EQ(result2, ERR_OK);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SubscribeEntityObserverTest010 end");
}

/**
 * @tc.name: SubscribeEntityObserverTest011
 * @tc.desc: test Func SubscribeEntityObserver at exact MAX_ENTITY_OBSERVER_COUNT limit
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardServiceSubscribeTest, SubscribeEntityObserverTest011, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SubscribeEntityObserverTest011 start");
    auto service = std::make_shared<PasteboardService>();
    EXPECT_NE(service, nullptr);

    EntityType entityType = EntityType::ADDRESS;
    const sptr<IEntityRecognitionObserver> observer = sptr<MyTestEntityRecognitionObserver>::MakeSptr();

    for (uint32_t i = 0; i < PasteboardService::MAX_ENTITY_OBSERVER_COUNT; i++) {
        int32_t result = service->SubscribeEntityObserver(entityType, i + 1, observer);
        EXPECT_EQ(result, ERR_OK);
    }
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SubscribeEntityObserverTest011 end");
}

/**
 * @tc.name: UnsubscribeEntityObserverTest001
 * @tc.desc: test Func UnsubscribeEntityObserver
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardServiceSubscribeTest, UnsubscribeEntityObserverTest001, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "UnsubscribeEntityObserverTest001 start");
    auto service = std::make_shared<PasteboardService>();
    EXPECT_NE(service, nullptr);

    EntityType entityType = EntityType::ADDRESS;
    uint32_t expectedDataLength = MAX_RECOGNITION_LENGTH;
    const sptr<IEntityRecognitionObserver> observer = sptr<MyTestEntityRecognitionObserver>::MakeSptr();

    int32_t result = service->UnsubscribeEntityObserver(entityType, expectedDataLength, observer);
    EXPECT_EQ(result, ERR_OK);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "UnsubscribeEntityObserverTest001 end");
}

/**
 * @tc.name: UnsubscribeEntityObserverTest002
 * @tc.desc: test Func UnsubscribeEntityObserver
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardServiceSubscribeTest, UnsubscribeEntityObserverTest002, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "UnsubscribeEntityObserverTest002 start");
    auto service = std::make_shared<PasteboardService>();
    EXPECT_NE(service, nullptr);

    EntityType entityType = EntityType::ADDRESS;
    uint32_t expectedDataLength = MAX_RECOGNITION_LENGTH;
    const sptr<IEntityRecognitionObserver> observer = sptr<MyTestEntityRecognitionObserver>::MakeSptr();

    int32_t result = service->SubscribeEntityObserver(entityType, expectedDataLength, observer);
    result = service->UnsubscribeEntityObserver(entityType, 1, observer);
    EXPECT_EQ(result, ERR_OK);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "UnsubscribeEntityObserverTest002 end");
}

/**
 * @tc.name: UnsubscribeEntityObserverTest003
 * @tc.desc: test Func UnsubscribeEntityObserver
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardServiceSubscribeTest, UnsubscribeEntityObserverTest003, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "UnsubscribeEntityObserverTest003 start");
    auto service = std::make_shared<PasteboardService>();
    EXPECT_NE(service, nullptr);

    EntityType entityType = EntityType::ADDRESS;
    uint32_t expectedDataLength = MAX_RECOGNITION_LENGTH;
    const sptr<IEntityRecognitionObserver> observer = sptr<MyTestEntityRecognitionObserver>::MakeSptr();

    int32_t result = service->SubscribeEntityObserver(entityType, expectedDataLength, observer);
    result = service->UnsubscribeEntityObserver(entityType, expectedDataLength, observer);
    EXPECT_EQ(result, ERR_OK);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "UnsubscribeEntityObserverTest003 end");
}

/**
 * @tc.name: UnsubscribeEntityObserverTest004
 * @tc.desc: test Func UnsubscribeEntityObserver
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardServiceSubscribeTest, UnsubscribeEntityObserverTest004, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "UnsubscribeEntityObserverTest004 start");
    auto service = std::make_shared<PasteboardService>();
    EXPECT_NE(service, nullptr);

    EntityType entityType = EntityType::ADDRESS;
    uint32_t expectedDataLength = MAX_RECOGNITION_LENGTH;
    const sptr<IEntityRecognitionObserver> observer = sptr<MyTestEntityRecognitionObserver>::MakeSptr();

    int32_t result = service->SubscribeEntityObserver(entityType, expectedDataLength, observer);
    result = service->SubscribeEntityObserver(entityType, 1, observer);
    result = service->UnsubscribeEntityObserver(entityType, expectedDataLength, observer);
    EXPECT_EQ(result, ERR_OK);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "UnsubscribeEntityObserverTest004 end");
}

/**
 * @tc.name: SubscribeObserverTest001
 * @tc.desc: test Func SubscribeObserver
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardServiceSubscribeTest, SubscribeObserverTest001, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SubscribeObserverTest001 start");
    auto tempPasteboard = std::make_shared<PasteboardService>();
    EXPECT_NE(tempPasteboard, nullptr);

    const sptr<IPasteboardChangedObserver> observer = nullptr;
    auto ret = tempPasteboard->SubscribeObserver(PasteboardObserverType::OBSERVER_LOCAL, observer);
    EXPECT_EQ(ret, static_cast<int32_t>(PasteboardError::ADD_OBSERVER_FAILED));
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SubscribeObserverTest001 end");
}

/**
 * @tc.name: SubscribeObserverTest002
 * @tc.desc: test Func SubscribeObserver
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardServiceSubscribeTest, SubscribeObserverTest002, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SubscribeObserverTest002 start");
    auto tempPasteboard = std::make_shared<PasteboardService>();
    EXPECT_NE(tempPasteboard, nullptr);

    const sptr<IPasteboardChangedObserver> observer = nullptr;
    auto ret = tempPasteboard->SubscribeObserver(PasteboardObserverType::OBSERVER_REMOTE, observer);
    EXPECT_EQ(ret, static_cast<int32_t>(PasteboardError::ADD_OBSERVER_FAILED));
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SubscribeObserverTest002 end");
}

/**
 * @tc.name: SubscribeObserverTest003
 * @tc.desc: test Func SubscribeObserver
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardServiceSubscribeTest, SubscribeObserverTest003, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SubscribeObserverTest003 start");
    auto tempPasteboard = std::make_shared<PasteboardService>();
    EXPECT_NE(tempPasteboard, nullptr);

    const sptr<IPasteboardChangedObserver> observer = nullptr;
    auto ret = tempPasteboard->SubscribeObserver(PasteboardObserverType::OBSERVER_EVENT, observer);
    EXPECT_EQ(ret, static_cast<int32_t>(PasteboardError::ADD_OBSERVER_FAILED));
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SubscribeObserverTest003 end");
}

/**
 * @tc.name: UnsubscribeAllEntityObserverTest001
 * @tc.desc: test Func UnsubscribeAllEntityObserver
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardServiceSubscribeTest, UnsubscribeAllEntityObserverTest001, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "UnsubscribeAllEntityObserverTest001 start");
    auto tempPasteboard = std::make_shared<PasteboardService>();
    EXPECT_NE(tempPasteboard, nullptr);

    tempPasteboard->UnsubscribeAllEntityObserver();
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "UnsubscribeAllEntityObserverTest001 end");
}

/**
 * @tc.name: SubscribeKeyboardEventTest001
 * @tc.desc: test Func SubscribeKeyboardEvent
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardServiceSubscribeTest, SubscribeKeyboardEventTest001, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SubscribeKeyboardEventTest001 start");
    auto tempPasteboard = std::make_shared<PasteboardService>();
    auto result = tempPasteboard->SubscribeKeyboardEvent();
    EXPECT_EQ(result, true);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SubscribeKeyboardEventTest001 end");
}

/**
 * @tc.name: SubscribeKeyboardEventTest002
 * @tc.desc: test Func SubscribeKeyboardEvent
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardServiceSubscribeTest, SubscribeKeyboardEventTest002, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SubscribeKeyboardEventTest002 start");
    auto tempPasteboard = std::make_shared<PasteboardService>();
    auto result = tempPasteboard->SubscribeKeyboardEvent();
    result = tempPasteboard->SubscribeKeyboardEvent();
    EXPECT_EQ(result, true);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SubscribeKeyboardEventTest002 end");
}

/**
 * @tc.name: PasteboardEventSubscriberTest001
 * @tc.desc: test Func PasteboardEventSubscriber
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardServiceSubscribeTest, PasteboardEventSubscriberTest001, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "PasteboardEventSubscriberTest001 start");
    auto tempPasteboard = std::make_shared<PasteboardService>();
    EXPECT_NE(tempPasteboard, nullptr);
    tempPasteboard->PasteboardEventSubscriber();
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "PasteboardEventSubscriberTest001 end");
}

/**
 * @tc.name: CommonEventSubscriberTest001
 * @tc.desc: test Func CommonEventSubscriber
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardServiceSubscribeTest, CommonEventSubscriberTest001, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "CommonEventSubscriberTest001 start");
    sptr<PasteboardService> tempPasteboard = new PasteboardService();
    EXPECT_NE(tempPasteboard, nullptr);
    tempPasteboard->CommonEventSubscriber();
    EXPECT_NE(tempPasteboard->commonEventSubscriber_, nullptr);
    EventFwk::CommonEventManager::UnSubscribeCommonEvent(tempPasteboard->commonEventSubscriber_);
    tempPasteboard->commonEventSubscriber_ = nullptr;
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "CommonEventSubscriberTest001 end");
}

/**
 * @tc.name: CommonEventSubscriberTest002
 * @tc.desc: test Func CommonEventSubscriber
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardServiceSubscribeTest, CommonEventSubscriberTest002, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "CommonEventSubscriberTest002 start");
    sptr<PasteboardService> tempPasteboard = new PasteboardService();
    EXPECT_NE(tempPasteboard, nullptr);

    tempPasteboard->CommonEventSubscriber();
    tempPasteboard->CommonEventSubscriber();
    EXPECT_NE(tempPasteboard->commonEventSubscriber_, nullptr);
    EventFwk::CommonEventManager::UnSubscribeCommonEvent(tempPasteboard->commonEventSubscriber_);
    tempPasteboard->commonEventSubscriber_ = nullptr;
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "CommonEventSubscriberTest002 end");
}

/**
 * @tc.name: AccountStateSubscriberTest001
 * @tc.desc: test Func AccountStateSubscriber
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardServiceSubscribeTest, AccountStateSubscriberTest001, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "AccountStateSubscriberTest001 start");
    sptr<PasteboardService> tempPasteboard = new PasteboardService();
    EXPECT_NE(tempPasteboard, nullptr);

    std::set<AccountSA::OsAccountState> states = {AccountSA::OsAccountState::STOPPING};
    AccountSA::OsAccountSubscribeInfo subscribeInfo(states, true);
    tempPasteboard->accountStateSubscriber_ = std::make_shared<PasteBoardAccountStateSubscriber>(subscribeInfo,
        tempPasteboard);
    tempPasteboard->AccountStateSubscriber();
    EXPECT_NE(tempPasteboard->accountStateSubscriber_, nullptr);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "AccountStateSubscriberTest001 end");
}

/**
 * @tc.name: AddObserverTest001
 * @tc.desc: test Func AddObserver
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardServiceSubscribeTest, AddObserverTest001, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "AddObserverTest001 start");
    auto tempPasteboard = std::make_shared<PasteboardService>();
    EXPECT_NE(tempPasteboard, nullptr);

    PasteboardService::ObserverMap observerMap;
    int32_t user = 1234;

    tempPasteboard->AddObserver(user, nullptr, observerMap);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "AddObserverTest001 end");
}

/**
 * @tc.name: AddObserverTest002
 * @tc.desc: test Func AddObserver
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardServiceSubscribeTest, AddObserverTest002, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "AddObserverTest002 start");
    auto tempPasteboard = std::make_shared<PasteboardService>();
    EXPECT_NE(tempPasteboard, nullptr);

    sptr<IPasteboardChangedObserver> observer;
    PasteboardService::ObserverMap observerMap;
    int32_t user = 1234;

    tempPasteboard->AddObserver(user, observer, observerMap);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "AddObserverTest002 end");
}

/**
 * @tc.name: GetObserversSizeTest001
 * @tc.desc: test Func GetObserversSize
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardServiceSubscribeTest, GetObserversSizeTest001, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "GetObserversSizeTest001 start");
    auto tempPasteboard = std::make_shared<PasteboardService>();
    EXPECT_NE(tempPasteboard, nullptr);

    int32_t userId = 1;
    pid_t pid = 1;
    PasteboardService::ObserverMap observerMap;
    tempPasteboard->GetObserversSize(userId, pid, observerMap);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "GetObserversSizeTest001 end");
}

/**
 * @tc.name: GetObserversSizeTest002
 * @tc.desc: test Func GetObserversSize
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardServiceSubscribeTest, GetObserversSizeTest002, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "GetObserversSizeTest002 start");
    auto tempPasteboard = std::make_shared<PasteboardService>();
    EXPECT_NE(tempPasteboard, nullptr);

    int32_t userId = 1;
    pid_t pid = 1;
    PasteboardService::ObserverMap observerMap;
    auto result = tempPasteboard->GetObserversSize(userId, pid, observerMap);
    EXPECT_EQ(result, 0);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "GetObserversSizeTest002 end");
}

/**
 * @tc.name: GetAllObserversSizeTest001
 * @tc.desc: test Func GetAllObserversSize
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardServiceSubscribeTest, GetAllObserversSizeTest001, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "GetAllObserversSizeTest001 start");
    auto userId = 123;
    auto tokenId = 123;
    auto tempPasteboard = std::make_shared<PasteboardService>();
    EXPECT_NE(tempPasteboard, nullptr);

    tempPasteboard->GetAllObserversSize(userId, tokenId);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "GetAllObserversSizeTest001 end");
}

/**
 * @tc.name: RemoveSingleObserverTest001
 * @tc.desc: test Func RemoveSingleObserver
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardServiceSubscribeTest, RemoveSingleObserverTest001, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "RemoveSingleObserverTest001 start");
    auto tempPasteboard = std::make_shared<PasteboardService>();
    EXPECT_NE(tempPasteboard, nullptr);

    PasteboardService::ObserverMap observerMap;
    int32_t user = 1234;

    tempPasteboard->RemoveSingleObserver(user, nullptr, observerMap);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "RemoveSingleObserverTest001 end");
}

/**
 * @tc.name: RemoveAllObserverTest001
 * @tc.desc: test Func RemoveAllObserver
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardServiceSubscribeTest, RemoveAllObserverTest001, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "RemoveAllObserverTest001 start");
    auto tempPasteboard = std::make_shared<PasteboardService>();
    EXPECT_NE(tempPasteboard, nullptr);

    int32_t userId = 1;
    PasteboardService::ObserverMap observerMap;
    tempPasteboard->RemoveAllObserver(userId, observerMap);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "RemoveAllObserverTest001 end");
}

/**
 * @tc.name: RemoveObserverByPidTest001
 * @tc.desc: test Func RemoveObserverByPid
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardServiceSubscribeTest, RemoveObserverByPidTest001, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "RemoveObserverByPidTest001 start");
    auto tempPasteboard = std::make_shared<PasteboardService>();
    EXPECT_NE(tempPasteboard, nullptr);

    int32_t userId = 1;
    pid_t pid = 1;
    PasteboardService::ObserverMap observerMap;
    tempPasteboard->RemoveObserverByPid(userId, pid, observerMap);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "RemoveObserverByPidTest001 end");
}

/**
 * @tc.name: RemoveObserverByPidTest002
 * @tc.desc: test Func RemoveObserverByPid
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardServiceSubscribeTest, RemoveObserverByPidTest002, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "RemoveObserverByPidTest002 start");
    auto tempPasteboard = std::make_shared<PasteboardService>();
    EXPECT_NE(tempPasteboard, nullptr);

    int32_t userId = 1;
    pid_t pid = 1;
    struct classcomp {};
    std::pair<int32_t, pid_t> callObserverKey = std::make_pair(userId, pid);
    PasteboardService::ObserverMap observerMap;
    observerMap.insert(std::make_pair(callObserverKey, nullptr));
    tempPasteboard->RemoveObserverByPid(userId, pid, observerMap);
    EXPECT_EQ(observerMap.size(), 0);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "RemoveObserverByPidTest002 end");
}

/**
 * @tc.name: RegisterClientDeathObserverTest001
 * @tc.desc: test Func RegisterClientDeathObserver
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardServiceSubscribeTest, RegisterClientDeathObserverTest001, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "RegisterClientDeathObserverTest001 start");
    auto tempPasteboard = std::make_shared<PasteboardService>();
    EXPECT_NE(tempPasteboard, nullptr);

    PasteboardService service;
    pid_t pid = 1;
    sptr<IRemoteObject> observer = sptr<RemoteObjectTest>::MakeSptr(u"test");
    auto result = tempPasteboard->RegisterClientDeathObserver(observer);
    EXPECT_EQ(result, ERR_OK);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "RegisterClientDeathObserverTest001 end");
}

/**
 * @tc.name: RegisterClientDeathObserverTest002
 * @tc.desc: test Func RegisterClientDeathObserver
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardServiceSubscribeTest, RegisterClientDeathObserverTest002, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "RegisterClientDeathObserverTest002 start");
    auto tempPasteboard = std::make_shared<PasteboardService>();
    EXPECT_NE(tempPasteboard, nullptr);

    constexpr int32_t LOOP = 1000;
    sptr<RemoteObjectCountTest> observer = sptr<RemoteObjectCountTest>::MakeSptr(u"test");
    for (int32_t i = 0; i < LOOP; i++) {
        EXPECT_EQ(tempPasteboard->RegisterClientDeathObserver(observer), ERR_OK);
    }
    EXPECT_EQ(observer->addCount_, 1);
    EXPECT_EQ(observer->removeCount_, 0);
    EXPECT_EQ(tempPasteboard->clients_.Size(), 1);
    auto [found, value] = tempPasteboard->clients_.Find(IPCSkeleton::GetCallingPid());
    EXPECT_TRUE(found);
    EXPECT_EQ(value.first.GetRefPtr(), static_cast<IRemoteObject *>(observer.GetRefPtr()));
    EXPECT_EQ(value.second.GetRefPtr(),
        static_cast<IRemoteObject::DeathRecipient *>(observer->lastAdded_.GetRefPtr()));
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "RegisterClientDeathObserverTest002 end");
}

/**
 * @tc.name: RegisterClientDeathObserverTest003
 * @tc.desc: test Func RegisterClientDeathObserver
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardServiceSubscribeTest, RegisterClientDeathObserverTest003, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "RegisterClientDeathObserverTest003 start");
    auto tempPasteboard = std::make_shared<PasteboardService>();
    EXPECT_NE(tempPasteboard, nullptr);

    sptr<RemoteObjectCountTest> oldObserver = sptr<RemoteObjectCountTest>::MakeSptr(u"test");
    sptr<RemoteObjectCountTest> newObserver = sptr<RemoteObjectCountTest>::MakeSptr(u"test");
    EXPECT_EQ(tempPasteboard->RegisterClientDeathObserver(oldObserver), ERR_OK);
    EXPECT_EQ(oldObserver->addCount_, 1);
    EXPECT_EQ(oldObserver->removeCount_, 0);

    EXPECT_EQ(tempPasteboard->RegisterClientDeathObserver(newObserver), ERR_OK);
    EXPECT_EQ(oldObserver->removeCount_, 0);
    EXPECT_EQ(newObserver->addCount_, 0);
    EXPECT_EQ(tempPasteboard->clients_.Size(), 1);
    auto [found, value] = tempPasteboard->clients_.Find(IPCSkeleton::GetCallingPid());
    EXPECT_TRUE(found);
    EXPECT_EQ(value.first.GetRefPtr(), static_cast<IRemoteObject *>(oldObserver.GetRefPtr()));
    EXPECT_EQ(value.second.GetRefPtr(),
        static_cast<IRemoteObject::DeathRecipient *>(oldObserver->lastAdded_.GetRefPtr()));
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "RegisterClientDeathObserverTest003 end");
}

/**
 * @tc.name: RegisterClientDeathObserverTest004
 * @tc.desc: test Func RegisterClientDeathObserver after AppExit cleanup
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardServiceSubscribeTest, RegisterClientDeathObserverTest004, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "RegisterClientDeathObserverTest004 start");
    auto tempPasteboard = std::make_shared<PasteboardService>();
    EXPECT_NE(tempPasteboard, nullptr);

    constexpr int32_t TEST_USER_ID = 100;
    sptr<RemoteObjectCountTest> observer = sptr<RemoteObjectCountTest>::MakeSptr(u"test");
    EXPECT_EQ(tempPasteboard->RegisterClientDeathObserver(observer), ERR_OK);
    EXPECT_EQ(observer->addCount_, 1);
    EXPECT_EQ(observer->removeCount_, 0);
    EXPECT_EQ(tempPasteboard->clients_.Size(), 1);

    EXPECT_EQ(tempPasteboard->AppExit(IPCSkeleton::GetCallingPid(), TEST_USER_ID), ERR_OK);
    EXPECT_EQ(observer->removeCount_, 1);
    EXPECT_EQ(tempPasteboard->clients_.Size(), 0);

    EXPECT_EQ(tempPasteboard->RegisterClientDeathObserver(observer), ERR_OK);
    EXPECT_EQ(observer->addCount_, 2);
    EXPECT_EQ(observer->removeCount_, 1);
    EXPECT_EQ(tempPasteboard->clients_.Size(), 1);
    auto [found, value] = tempPasteboard->clients_.Find(IPCSkeleton::GetCallingPid());
    EXPECT_TRUE(found);
    EXPECT_EQ(value.first.GetRefPtr(), static_cast<IRemoteObject *>(observer.GetRefPtr()));
    EXPECT_EQ(value.second.GetRefPtr(),
        static_cast<IRemoteObject::DeathRecipient *>(observer->lastAdded_.GetRefPtr()));

    EXPECT_EQ(tempPasteboard->RegisterClientDeathObserver(observer), ERR_OK);
    EXPECT_EQ(observer->addCount_, 2);
    EXPECT_EQ(tempPasteboard->clients_.Size(), 1);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "RegisterClientDeathObserverTest004 end");
}

} // namespace MiscServices
} // namespace OHOS