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
#include <atomic>
#include <cerrno>
#include <chrono>
#include <cstring>
#include <functional>
#include <memory>
#include <thread>
#include <utility>
#include <vector>

#include <poll.h>
#include <sys/eventfd.h>
#include <sys/socket.h>
#include <sys/uio.h>
#include <unistd.h>

#include "fuse_api_mock.h"
#include "fuse_mount_api_mock.h"
#include "ipasteboard_fuse_getter.h"
#include "iremote_object.h"
#include "pasteboard_error.h"
#include "pasteboard_fuse_manager.h"

using namespace testing;
using namespace testing::ext;
using namespace OHOS::MiscServices;

constexpr int32_t TEST_USER_ID = 100;
constexpr int32_t OTHER_USER_ID = 200;
constexpr int32_t TEST_PID = 1234;
constexpr int32_t UNAUTHORIZED_PID = 9999;
constexpr uint32_t TEST_DATA_ID = 1;
constexpr uint32_t TEST_RECORD_ID = 10;
const std::string TEST_FILE_ID = "file_001";
const std::string TEST_FILE_NAME = "test.txt";
constexpr int32_t PARK_INTERVAL_MS = 10;

class MockFuseGetter : public IPasteboardFuseGetter {
public:
    OHOS::sptr<OHOS::IRemoteObject> AsObject() override { return nullptr; }
    int32_t OnRead(uint32_t recordId, const std::string &id, int64_t offset, int32_t length,
        std::vector<uint8_t> &data) override
    {
        readCalls_.emplace_back(offset, length);
        ++readCallCount_;
        if (onReadHook_ != nullptr) {
            return onReadHook_(offset, length, data);
        }
        lastLength_ = length;
        if (readFailRemaining_ > 0) {
            --readFailRemaining_;
            return -1;
        }
        data = readData_;
        return readRet_;
    }
    int32_t OnStat(uint32_t recordId, const std::string &id, FuseFileStat &stat) override
    {
        if (statFailRemaining_ > 0) {
            --statFailRemaining_;
            return -1;
        }
        stat = stat_;
        return statRet_;
    }
    int32_t OnCancel(uint32_t recordId, const std::vector<std::string> &idList) override
    {
        ++cancelCount_;
        lastCancelRecordId_ = recordId;
        lastCancelIds_ = idList;
        cancelCalls_.emplace_back(recordId, idList);
        cancelCalled_ = true;
        return cancelRet_;
    }

    std::vector<uint8_t> readData_{1, 2, 3, 4, 5};
    int32_t readRet_ = 0;
    FuseFileStat stat_{};
    int32_t statRet_ = 0;
    int32_t cancelRet_ = 0;
    bool cancelCalled_ = false;
    // Transient-failure knobs: while positive, the next N calls fail with -1
    // before falling back to the regular return values.
    int32_t readFailRemaining_ = 0;
    int32_t statFailRemaining_ = 0;
    int32_t lastLength_ = 0;
    // Scripted-read hook: when set, OnRead dispatches to it (return value is the
    // provider return code; the hook fills data). Takes precedence over the knobs.
    std::function<int32_t(int64_t offset, int32_t length, std::vector<uint8_t> &data)> onReadHook_;
    // Every OnRead call as (offset, length), for fill-up loop assertions.
    std::vector<std::pair<int64_t, int32_t>> readCalls_;
    int32_t readCallCount_ = 0;
    // OnCancel forensics: total calls, last call's fields, and the full call log
    // as (recordId, idList) pairs, for notify-trigger assertions.
    int32_t cancelCount_ = 0;
    uint32_t lastCancelRecordId_ = 0;
    std::vector<std::string> lastCancelIds_;
    std::vector<std::pair<uint32_t, std::vector<std::string>>> cancelCalls_;
};

// Callback signature matches fuse_fill_dir_t; parameter names follow libfuse conventions.
// NOLINTNEXTLINE
static int TestFiller(void *buf, const char *name, const struct stat *stbuf, off_t off, enum fuse_fill_dir_flags flags)
{
    return 0;
}

// Filler that counts delivered entries so readdir tests can assert the entry list size.
// NOLINTNEXTLINE
static int g_testFillerCount = 0;
static int CountingFiller(void *buf, const char *name, const struct stat *stbuf, off_t off,
    enum fuse_fill_dir_flags flags)
{
    ++g_testFillerCount;
    return 0;
}

namespace {

class PasteboardFuseManagerTest : public testing::Test {
public:
    static void SetUpTestCase(void);
    static void TearDownTestCase(void);
    void SetUp(void);
    void TearDown(void);

protected:
    NiceMock<FuseMountApiMock> *mountMock_ = nullptr;
    NiceMock<FuseApiMock> *fuseMock_ = nullptr;
    PasteboardFuseManager *fuse_ = nullptr;
    PasteboardFuseManager::SessionContext sessionCtx_{};
    struct fuse_ctx reqCtx_{};

    void SetupAuthorizedContext(int32_t pid);
    void SetupUnauthorizedContext();
    void ExpectLiveSessionLoop(void **userdata, const std::shared_ptr<std::atomic<bool>> &releaseFlag);
    void SetupLowlevelRequest(pid_t pid, uid_t uid, bool authorized);
    void RegisterInode(uint64_t ino, const std::string &path);
};

void PasteboardFuseManagerTest::SetUpTestCase(void) {}
void PasteboardFuseManagerTest::TearDownTestCase(void) {}

void PasteboardFuseManagerTest::SetUp(void)
{
    mountMock_ = new NiceMock<FuseMountApiMock>();
    fuseMock_ = new NiceMock<FuseApiMock>();
    fuse_ = new PasteboardFuseManager();
    sessionCtx_ = { fuse_, TEST_USER_ID };
    g_testFillerCount = 0;
}

void PasteboardFuseManagerTest::TearDown(void)
{
    SetFuseEventfdFailCount(0);
    delete std::exchange(fuse_, nullptr);
    delete std::exchange(fuseMock_, nullptr);
    delete std::exchange(mountMock_, nullptr);
}

void PasteboardFuseManagerTest::SetupAuthorizedContext(int32_t pid)
{
    fuseMock_->mockContext_.pid = pid;
    fuseMock_->mockContext_.uid = static_cast<uid_t>(pid);
    fuseMock_->mockContext_.private_data = &sessionCtx_;
    fuse_->authorizedPastePids_[TEST_USER_ID][pid] = static_cast<uid_t>(pid);
    fuse_->authorizedPasteUids_[TEST_USER_ID].insert(static_cast<uid_t>(pid));
    EXPECT_CALL(*fuseMock_, fuse_get_context()).WillRepeatedly(Return(&fuseMock_->mockContext_));
}

void PasteboardFuseManagerTest::SetupUnauthorizedContext()
{
    fuseMock_->mockContext_.pid = UNAUTHORIZED_PID;
    fuseMock_->mockContext_.uid = static_cast<uid_t>(UNAUTHORIZED_PID);
    fuseMock_->mockContext_.private_data = &sessionCtx_;
    EXPECT_CALL(*fuseMock_, fuse_get_context()).WillRepeatedly(Return(&fuseMock_->mockContext_));
}

void PasteboardFuseManagerTest::ExpectLiveSessionLoop(
    void **userdata, const std::shared_ptr<std::atomic<bool>> &releaseFlag)
{
    EXPECT_CALL(*fuseMock_, fuse_session_new(_, _, _, _))
        .WillOnce(Invoke([userdata](struct fuse_args *, const struct fuse_lowlevel_ops *, size_t,
            void *sessionUserdata) {
            *userdata = sessionUserdata;
            return reinterpret_cast<struct fuse_session *>(0x11);
        }));
    EXPECT_CALL(*fuseMock_, fuse_loop_cfg_create())
        .WillOnce(Return(reinterpret_cast<struct fuse_loop_config *>(0x22)));
    EXPECT_CALL(*fuseMock_, fuse_session_loop_mt(_, _))
        .WillOnce(Invoke([this, userdata, releaseFlag](struct fuse_session *, struct fuse_loop_config *) {
            struct fuse_conn_info conn{};
            PasteboardFuseManager::InitHandler(*userdata, &conn);
            int wakeFd = -1;
            {
                std::lock_guard<std::mutex> lock(fuse_->mutex_);
                auto wakeIt = fuse_->fuseSessions_.find(TEST_USER_ID);
                if (wakeIt != fuse_->fuseSessions_.end()) {
                    wakeFd = wakeIt->second.wakeFd;
                }
            }
            while (!releaseFlag->load()) {
                if (wakeFd < 0) {
                    std::this_thread::sleep_for(std::chrono::milliseconds(PARK_INTERVAL_MS));
                    continue;
                }
                struct pollfd wakePoll = { wakeFd, POLLIN, 0 };
                int pollRet = poll(&wakePoll, 1, PARK_INTERVAL_MS);
                if (pollRet > 0 && (wakePoll.revents & POLLIN) != 0) {
                    uint64_t value = 0;
                    (void)read(wakeFd, &value, sizeof(value));
                    break;
                }
            }
            return 0;
        }));
}

void PasteboardFuseManagerTest::SetupLowlevelRequest(pid_t pid, uid_t uid, bool authorized)
{
    reqCtx_.pid = pid;
    reqCtx_.uid = uid;
    if (authorized) {
        fuse_->authorizedPasteUids_[TEST_USER_ID].insert(uid);
    }
    EXPECT_CALL(*fuseMock_, fuse_req_userdata(_)).WillRepeatedly(Return(&sessionCtx_));
    EXPECT_CALL(*fuseMock_, fuse_req_ctx(_)).WillRepeatedly(Return(&reqCtx_));
}

void PasteboardFuseManagerTest::RegisterInode(uint64_t ino, const std::string &path)
{
    auto &sess = fuse_->fuseSessions_[TEST_USER_ID];
    sess.inodePaths[ino] = path;
    sess.pathInodes[path] = ino;
    if (sess.nextInode <= ino) {
        sess.nextInode = ino + 1;
    }
}

// ===== Lifecycle Tests =====

/**
 * @tc.name: OnGetData_001
 * @tc.desc: should return error when fuse_session_new returns nullptr after mount success
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, OnGetData_001, TestSize.Level1)
{
    EXPECT_CALL(*mountMock_, MountUdmfClipFuse(TEST_USER_ID, _, _))
        .WillOnce(DoAll(SetArgReferee<2>(99), Return(0)));
    EXPECT_CALL(*fuseMock_, fuse_session_new(_, _, _, _)).WillOnce(Return(nullptr));
    int32_t ret = fuse_->OnGetData(TEST_USER_ID);
    EXPECT_NE(ret, 0);
}

/**
 * @tc.name: OnGetData_MountFailed_001
 * @tc.desc: should return error when MountUdmfClipFuse fails
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, OnGetData_MountFailed_001, TestSize.Level1)
{
    EXPECT_CALL(*mountMock_, MountUdmfClipFuse(TEST_USER_ID, _, _))
        .WillOnce(DoAll(SetArgReferee<2>(-1), Return(-1)));
    int32_t ret = fuse_->OnGetData(TEST_USER_ID);
    EXPECT_NE(ret, 0);
}

/**
 * @tc.name: OnRemoveData_001
 * @tc.desc: should remove provider and clean up resources when OnRemoveData is called
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, OnRemoveData_001, TestSize.Level1)
{
    fuse_->OnRemoveData(TEST_USER_ID);
    EXPECT_TRUE(fuse_->providers_.find(TEST_USER_ID) == fuse_->providers_.end());
}

/**
 * @tc.name: SetProvider_001
 * @tc.desc: should return false from HasProvider when provider is null
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, SetProvider_001, TestSize.Level1)
{
    fuse_->SetProvider(TEST_USER_ID, nullptr, TEST_DATA_ID, {}, TEST_PID);
    EXPECT_FALSE(fuse_->HasProvider(TEST_USER_ID));
}

/**
 * @tc.name: SetProvider_002
 * @tc.desc: should return true from HasProvider when provider is non-null
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, SetProvider_002, TestSize.Level1)
{
    auto *getter = new MockFuseGetter();
    fuse_->SetProvider(TEST_USER_ID, getter, TEST_DATA_ID, {}, TEST_PID);
    EXPECT_TRUE(fuse_->HasProvider(TEST_USER_ID));
}

/**
 * @tc.name: HasProvider_001
 * @tc.desc: should return false when no provider has been set
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, HasProvider_001, TestSize.Level1)
{
    EXPECT_FALSE(fuse_->HasProvider(TEST_USER_ID));
}

/**
 * @tc.name: HasProvider_002
 * @tc.desc: should return false when provider is set to null
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, HasProvider_002, TestSize.Level1)
{
    fuse_->SetProvider(TEST_USER_ID, nullptr, TEST_DATA_ID, {}, TEST_PID);
    EXPECT_FALSE(fuse_->HasProvider(TEST_USER_ID));
}

/**
 * @tc.name: OnProviderDied_001
 * @tc.desc: should remove provider, clear fdMap, and clean fileInfos when provider died
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, OnProviderDied_001, TestSize.Level1)
{
    auto *getter = new MockFuseGetter();
    std::vector<FuseNode> infos = {{TEST_FILE_ID, TEST_FILE_NAME, 0, 1024, 0, TEST_RECORD_ID, {}}};
    fuse_->SetProvider(TEST_USER_ID, getter, TEST_DATA_ID, infos, TEST_PID);
    fuse_->fdMap_[1001] = {static_cast<pid_t>(TEST_PID), TEST_USER_ID, TEST_FILE_ID, TEST_RECORD_ID, 0};
    fuse_->OnProviderDied(TEST_USER_ID);
    EXPECT_FALSE(fuse_->HasProvider(TEST_USER_ID));
    EXPECT_EQ(fuse_->fdMap_.count(1001), 0u);
}

/**
 * @tc.name: OnAppExit_PasteApp_001
 * @tc.desc: should remove authorized paste PID when paste app exits
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, OnAppExit_PasteApp_001, TestSize.Level1)
{
    fuse_->authorizedPastePids_[TEST_USER_ID][TEST_PID] = static_cast<uid_t>(TEST_PID);
    fuse_->OnAppExit(TEST_PID, TEST_USER_ID);
    EXPECT_EQ(fuse_->authorizedPastePids_[TEST_USER_ID].count(TEST_PID), 0u);
}

/**
 * @tc.name: OnAged_001
 * @tc.desc: should remove provider and clear fileInfos when data is aged
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, OnAged_001, TestSize.Level1)
{
    auto *getter = new MockFuseGetter();
    std::vector<FuseNode> infos = {{TEST_FILE_ID, TEST_FILE_NAME, 0, 1024, 0, TEST_RECORD_ID, {}}};
    fuse_->SetProvider(TEST_USER_ID, getter, TEST_DATA_ID, infos, TEST_PID);
    fuse_->OnAged(TEST_USER_ID);
    EXPECT_FALSE(fuse_->HasProvider(TEST_USER_ID));
    EXPECT_EQ(fuse_->rootNodes_.count(TEST_USER_ID), 0u);
}

/**
 * @tc.name: OnRemoveData_NotifiesCancel_001
 * @tc.desc: should notify the live provider with all file ids of the record on OnRemoveData
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, OnRemoveData_NotifiesCancel_001, TestSize.Level1)
{
    auto *getter = new MockFuseGetter();
    std::vector<FuseNode> infos = {
        {"file_001", "a.txt", 0, 1024, 0, TEST_RECORD_ID, {}},
        {"file_002", "b.txt", 0, 512, 0, TEST_RECORD_ID, {}},
    };
    fuse_->SetProvider(TEST_USER_ID, getter, TEST_DATA_ID, infos, TEST_PID);
    fuse_->OnRemoveData(TEST_USER_ID);
    EXPECT_EQ(getter->cancelCount_, 1);
    EXPECT_EQ(getter->lastCancelRecordId_, TEST_RECORD_ID);
    ASSERT_EQ(getter->lastCancelIds_.size(), 2u);
    EXPECT_EQ(getter->lastCancelIds_[0], "file_001");
    EXPECT_EQ(getter->lastCancelIds_[1], "file_002");
}

/**
 * @tc.name: OnAged_NotifiesCancel_001
 * @tc.desc: should notify the live provider with all file ids of the record on OnAged
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, OnAged_NotifiesCancel_001, TestSize.Level1)
{
    auto *getter = new MockFuseGetter();
    std::vector<FuseNode> infos = {
        {"file_001", "a.txt", 0, 1024, 0, TEST_RECORD_ID, {}},
    };
    fuse_->SetProvider(TEST_USER_ID, getter, TEST_DATA_ID, infos, TEST_PID);
    fuse_->OnAged(TEST_USER_ID);
    EXPECT_EQ(getter->cancelCount_, 1);
    EXPECT_EQ(getter->lastCancelRecordId_, TEST_RECORD_ID);
    ASSERT_EQ(getter->lastCancelIds_.size(), 1u);
    EXPECT_EQ(getter->lastCancelIds_[0], "file_001");
}

/**
 * @tc.name: OnAppExit_CopyApp_NotifiesCancel_001
 * @tc.desc: should notify the live provider when the copy app (copier pid) exits
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, OnAppExit_CopyApp_NotifiesCancel_001, TestSize.Level1)
{
    auto *getter = new MockFuseGetter();
    std::vector<FuseNode> infos = {
        {"file_001", "a.txt", 0, 1024, 0, TEST_RECORD_ID, {}},
    };
    fuse_->SetProvider(TEST_USER_ID, getter, TEST_DATA_ID, infos, TEST_PID);
    fuse_->OnAppExit(TEST_PID, TEST_USER_ID);
    EXPECT_EQ(getter->cancelCount_, 1);
    EXPECT_EQ(getter->lastCancelRecordId_, TEST_RECORD_ID);
}

/**
 * @tc.name: OnAppExit_PasteApp_DoesNotNotify_001
 * @tc.desc: should not notify the provider when a paste app (non-copier) exits
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, OnAppExit_PasteApp_DoesNotNotify_001, TestSize.Level1)
{
    auto *getter = new MockFuseGetter();
    std::vector<FuseNode> infos = {
        {"file_001", "a.txt", 0, 1024, 0, TEST_RECORD_ID, {}},
    };
    fuse_->SetProvider(TEST_USER_ID, getter, TEST_DATA_ID, infos, TEST_PID);
    fuse_->authorizedPastePids_[TEST_USER_ID][TEST_PID + 1] = static_cast<uid_t>(TEST_PID);
    fuse_->OnAppExit(TEST_PID + 1, TEST_USER_ID);
    EXPECT_EQ(getter->cancelCount_, 0);
}

/**
 * @tc.name: OnProviderDied_DoesNotNotify_001
 * @tc.desc: should not attempt OnCancel when the provider is already dead
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, OnProviderDied_DoesNotNotify_001, TestSize.Level1)
{
    auto *getter = new MockFuseGetter();
    std::vector<FuseNode> infos = {
        {"file_001", "a.txt", 0, 1024, 0, TEST_RECORD_ID, {}},
    };
    fuse_->SetProvider(TEST_USER_ID, getter, TEST_DATA_ID, infos, TEST_PID);
    fuse_->OnProviderDied(TEST_USER_ID);
    EXPECT_EQ(getter->cancelCount_, 0);
    EXPECT_FALSE(fuse_->HasProvider(TEST_USER_ID));
}

/**
 * @tc.name: OnRemoveData_CancelGrouping_001
 * @tc.desc: should call OnCancel once per record with that record's file ids only
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, OnRemoveData_CancelGrouping_001, TestSize.Level1)
{
    auto *getter = new MockFuseGetter();
    std::vector<FuseNode> infos = {
        {"file_001", "a.txt", 0, 1024, 0, TEST_RECORD_ID, {}},
        {"file_002", "b.txt", 0, 512, 0, TEST_RECORD_ID + 1, {}},
    };
    fuse_->SetProvider(TEST_USER_ID, getter, TEST_DATA_ID, infos, TEST_PID);
    fuse_->OnRemoveData(TEST_USER_ID);
    EXPECT_EQ(getter->cancelCount_, 2);
    ASSERT_EQ(getter->cancelCalls_.size(), 2u);
    EXPECT_EQ(getter->cancelCalls_[0].first, TEST_RECORD_ID);
    ASSERT_EQ(getter->cancelCalls_[0].second.size(), 1u);
    EXPECT_EQ(getter->cancelCalls_[0].second[0], "file_001");
    EXPECT_EQ(getter->cancelCalls_[1].first, TEST_RECORD_ID + 1);
    ASSERT_EQ(getter->cancelCalls_[1].second.size(), 1u);
    EXPECT_EQ(getter->cancelCalls_[1].second[0], "file_002");
}

/**
 * @tc.name: OnRemoveData_NoFiles_NoCall_001
 * @tc.desc: should not call OnCancel when the tree contains directories only
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, OnRemoveData_NoFiles_NoCall_001, TestSize.Level1)
{
    auto *getter = new MockFuseGetter();
    std::vector<FuseNode> infos = {
        {"", "root_dir", 1, -1, 0, TEST_RECORD_ID, {}},
    };
    fuse_->SetProvider(TEST_USER_ID, getter, TEST_DATA_ID, infos, TEST_PID);
    fuse_->OnRemoveData(TEST_USER_ID);
    EXPECT_EQ(getter->cancelCount_, 0);
}

/**
 * @tc.name: OnRemoveData_NullProvider_NoCrash_001
 * @tc.desc: should not crash when there is no provider on OnRemoveData
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, OnRemoveData_NullProvider_NoCrash_001, TestSize.Level1)
{
    fuse_->SetProvider(TEST_USER_ID, nullptr, TEST_DATA_ID, {}, TEST_PID);
    fuse_->OnRemoveData(TEST_USER_ID);
    EXPECT_FALSE(fuse_->HasProvider(TEST_USER_ID));
}

// ===== CheckAuthorization Tests (AC-04.1, AC-04.2) =====

/**
 * @tc.name: CheckAuthorization_Authorized_001
 * @tc.desc: should return true when PID is in authorized record (AC-04.1)
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, CheckAuthorization_Authorized_001, TestSize.Level1)
{
    SetupAuthorizedContext(TEST_PID);
    EXPECT_TRUE(fuse_->CheckAuthorization(TEST_USER_ID));
}

/**
 * @tc.name: CheckAuthorization_Unauthorized_001
 * @tc.desc: should return false when PID is not in authorized record (AC-04.2)
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, CheckAuthorization_Unauthorized_001, TestSize.Level1)
{
    SetupUnauthorizedContext();
    EXPECT_FALSE(fuse_->CheckAuthorization(TEST_USER_ID));
}

/**
 * @tc.name: CheckAuthorization_NoPidRecord_001
 * @tc.desc: should return false when no PID record exists for the given userId
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, CheckAuthorization_NoPidRecord_001, TestSize.Level1)
{
    SetupUnauthorizedContext();
    fuse_->authorizedPastePids_.clear();
    EXPECT_FALSE(fuse_->CheckAuthorization(TEST_USER_ID));
}

// ===== StatHandler Tests (AC-04.3, AC-04.2) =====

/**
 * @tc.name: StatHandler_Unauthorized_001
 * @tc.desc: should return -EACCES when unauthorized access (AC-04.2)
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, StatHandler_Unauthorized_001, TestSize.Level1)
{
    SetupUnauthorizedContext();
    struct stat stbuf;
    int ret = PasteboardFuseManager::StatHandler("/test", &stbuf, nullptr);
    EXPECT_EQ(ret, -EACCES);
}

/**
 * @tc.name: StatHandler_Root_001
 * @tc.desc: should return 0 and set S_IFDIR mode when stat root path "/" (AC-04.3)
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, StatHandler_Root_001, TestSize.Level1)
{
    SetupAuthorizedContext(TEST_PID);
    struct stat stbuf;
    int ret = PasteboardFuseManager::StatHandler("/", &stbuf, nullptr);
    EXPECT_EQ(ret, 0);
    EXPECT_TRUE(stbuf.st_mode & S_IFDIR);
}

/**
 * @tc.name: StatHandler_NotFound_001
 * @tc.desc: should return -ENOENT when file is not found
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, StatHandler_NotFound_001, TestSize.Level1)
{
    SetupAuthorizedContext(TEST_PID);
    struct stat stbuf;
    int ret = PasteboardFuseManager::StatHandler("/nonexistent", &stbuf, nullptr);
    EXPECT_EQ(ret, -ENOENT);
}

/**
 * @tc.name: StatHandler_File_001
 * @tc.desc: should return 0 and set S_IFREG mode with correct size when stat a file (AC-04.3)
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, StatHandler_File_001, TestSize.Level1)
{
    SetupAuthorizedContext(TEST_PID);
    std::vector<FuseNode> infos = {{TEST_FILE_ID, TEST_FILE_NAME, 0, 1024, 5000, TEST_RECORD_ID, {}}};
    fuse_->SetProvider(TEST_USER_ID, nullptr, TEST_DATA_ID, infos, TEST_PID);
    struct stat stbuf;
    std::string path = "/" + std::to_string(TEST_DATA_ID) + "/" + std::to_string(TEST_RECORD_ID) + "/" + TEST_FILE_NAME;
    int ret = PasteboardFuseManager::StatHandler(path.c_str(), &stbuf, nullptr);
    EXPECT_EQ(ret, 0);
    EXPECT_TRUE(stbuf.st_mode & S_IFREG);
    EXPECT_EQ(stbuf.st_size, 1024);
}

/**
 * @tc.name: StatHandler_MultiRootSameRecord_001
 * @tc.desc: should resolve every root node sharing a recordId instead of only the first one,
 *           and skip roots belonging to other records
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, StatHandler_MultiRootSameRecord_001, TestSize.Level1)
{
    SetupAuthorizedContext(TEST_PID);
    std::vector<FuseNode> infos = {
        {"file_a", "a.txt", 0, 100, 0, TEST_RECORD_ID, {}},
        {"file_b", "b.txt", 0, 200, 0, TEST_RECORD_ID, {}},
        {"file_c", "c.txt", 0, 300, 0, TEST_RECORD_ID + 1, {}}
    };
    fuse_->SetProvider(TEST_USER_ID, nullptr, TEST_DATA_ID, infos, TEST_PID);
    struct stat stbuf = {};
    std::string base = "/" + std::to_string(TEST_DATA_ID) + "/" + std::to_string(TEST_RECORD_ID);
    // The second sibling root must still be reachable: FindNodeByPath has to keep scanning
    // roots that share the recordId instead of giving up after the first mismatch.
    EXPECT_EQ(PasteboardFuseManager::StatHandler((base + "/a.txt").c_str(), &stbuf, nullptr), 0);
    EXPECT_EQ(stbuf.st_size, 100);
    EXPECT_EQ(PasteboardFuseManager::StatHandler((base + "/b.txt").c_str(), &stbuf, nullptr), 0);
    EXPECT_EQ(stbuf.st_size, 200);
    // Roots of other records stay invisible under this record directory.
    EXPECT_EQ(PasteboardFuseManager::StatHandler((base + "/c.txt").c_str(), &stbuf, nullptr), -ENOENT);
}

/**
 * @tc.name: StatHandler_Dir_001
 * @tc.desc: should return 0 and set S_IFDIR mode when stat a directory (AC-04.3)
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, StatHandler_Dir_001, TestSize.Level1)
{
    SetupAuthorizedContext(TEST_PID);
    std::vector<FuseNode> infos = {{"", "mydir", 1, -1, 0, TEST_RECORD_ID, {}}};
    fuse_->SetProvider(TEST_USER_ID, nullptr, TEST_DATA_ID, infos, TEST_PID);
    struct stat stbuf;
    std::string path = "/" + std::to_string(TEST_DATA_ID) + "/" + std::to_string(TEST_RECORD_ID) + "/mydir";
    int ret = PasteboardFuseManager::StatHandler(path.c_str(), &stbuf, nullptr);
    EXPECT_EQ(ret, 0);
    EXPECT_TRUE(stbuf.st_mode & S_IFDIR);
}

// ===== OpenHandler Tests (AC-04.4, AC-04.2) =====

/**
 * @tc.name: OpenHandler_Unauthorized_001
 * @tc.desc: should return -EACCES when unauthorized access (AC-04.2)
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, OpenHandler_Unauthorized_001, TestSize.Level1)
{
    SetupUnauthorizedContext();
    struct fuse_file_info fi{};
    int ret = PasteboardFuseManager::OpenHandler("/test", &fi);
    EXPECT_EQ(ret, -EACCES);
}

/**
 * @tc.name: OpenHandler_NotFound_001
 * @tc.desc: should return -ENOENT when file is not found
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, OpenHandler_NotFound_001, TestSize.Level1)
{
    SetupAuthorizedContext(TEST_PID);
    struct fuse_file_info fi{};
    int ret = PasteboardFuseManager::OpenHandler("/nonexistent", &fi);
    EXPECT_EQ(ret, -ENOENT);
}

/**
 * @tc.name: OpenHandler_Success_001
 * @tc.desc: should return 0 and set internal fd in fi->fh when open succeeds (AC-04.4)
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, OpenHandler_Success_001, TestSize.Level1)
{
    SetupAuthorizedContext(TEST_PID);
    std::vector<FuseNode> infos = {{TEST_FILE_ID, TEST_FILE_NAME, 0, 1024, 0, TEST_RECORD_ID, {}}};
    fuse_->SetProvider(TEST_USER_ID, nullptr, TEST_DATA_ID, infos, TEST_PID);
    struct fuse_file_info fi{};
    std::string path = "/" + std::to_string(TEST_DATA_ID) + "/" + std::to_string(TEST_RECORD_ID) + "/" + TEST_FILE_NAME;
    int ret = PasteboardFuseManager::OpenHandler(path.c_str(), &fi);
    EXPECT_EQ(ret, 0);
    EXPECT_NE(fi.fh, 0u);
}

// ===== ReadHandler Tests (AC-04.5, AC-04.2, EX-03, EX-05) =====

/**
 * @tc.name: ReadHandler_Unauthorized_001
 * @tc.desc: should return -EACCES when unauthorized access (AC-04.2)
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, ReadHandler_Unauthorized_001, TestSize.Level1)
{
    SetupUnauthorizedContext();
    struct fuse_file_info fi{};
    char buf[1024];
    int ret = PasteboardFuseManager::ReadHandler("/test", buf, 1024, 0, &fi);
    EXPECT_EQ(ret, -EACCES);
}

/**
 * @tc.name: ReadHandler_InvalidFd_001
 * @tc.desc: should return -ENOENT when fd is not in fdMap
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, ReadHandler_InvalidFd_001, TestSize.Level1)
{
    SetupAuthorizedContext(TEST_PID);
    struct fuse_file_info fi{};
    fi.fh = 9999;
    char buf[1024];
    int ret = PasteboardFuseManager::ReadHandler("/test", buf, 1024, 0, &fi);
    EXPECT_EQ(ret, -ENOENT);
}

/**
 * @tc.name: ReadHandler_NullProvider_001
 * @tc.desc: should return -EIO when provider is null (EX-03)
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, ReadHandler_NullProvider_001, TestSize.Level1)
{
    SetupAuthorizedContext(TEST_PID);
    int fd = fuse_->nextFd_++;
    fuse_->fdMap_[fd] = {static_cast<pid_t>(TEST_PID), TEST_USER_ID, TEST_FILE_ID, 0, 0};
    struct fuse_file_info fi{};
    fi.fh = static_cast<uint64_t>(fd);
    char buf[1024];
    int ret = PasteboardFuseManager::ReadHandler("/test", buf, 1024, 0, &fi);
    EXPECT_EQ(ret, -EIO);
}

/**
 * @tc.name: ReadHandler_ProviderError_001
 * @tc.desc: should return -EIO when OnRead callback returns error (EX-03)
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, ReadHandler_ProviderError_001, TestSize.Level1)
{
    SetupAuthorizedContext(TEST_PID);
    auto *getter = new MockFuseGetter();
    getter->readRet_ = -1;
    fuse_->providers_[TEST_USER_ID] = getter;
    int fd = fuse_->nextFd_++;
    fuse_->fdMap_[fd] = {static_cast<pid_t>(TEST_PID), TEST_USER_ID, TEST_FILE_ID, 0, 0};
    struct fuse_file_info fi{};
    fi.fh = static_cast<uint64_t>(fd);
    char buf[1024];
    int ret = PasteboardFuseManager::ReadHandler("/test", buf, 1024, 0, &fi);
    EXPECT_EQ(ret, -EIO);
}

/**
 * @tc.name: ReadHandler_Success_001
 * @tc.desc: should return data bytes and copy data to buf when OnRead succeeds (AC-04.5)
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, ReadHandler_Success_001, TestSize.Level1)
{
    SetupAuthorizedContext(TEST_PID);
    auto *getter = new MockFuseGetter();
    getter->readData_ = {10, 20, 30};
    getter->readRet_ = 0;
    fuse_->providers_[TEST_USER_ID] = getter;
    int fd = fuse_->nextFd_++;
    fuse_->fdMap_[fd] = {static_cast<pid_t>(TEST_PID), TEST_USER_ID, TEST_FILE_ID, 0, 0, 3};
    struct fuse_file_info fi{};
    fi.fh = static_cast<uint64_t>(fd);
    char buf[1024] = {0};
    int ret = PasteboardFuseManager::ReadHandler("/test", buf, 1024, 0, &fi);
    EXPECT_EQ(ret, 3);
    EXPECT_EQ(buf[0], 10);
    EXPECT_EQ(buf[1], 20);
    EXPECT_EQ(buf[2], 30);
}

/**
 * @tc.name: ReadHandler_EofBoundary_001
 * @tc.desc: should return 0 without invoking provider when offset reaches known file size
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, ReadHandler_EofBoundary_001, TestSize.Level1)
{
    SetupAuthorizedContext(TEST_PID);
    auto *getter = new MockFuseGetter();
    fuse_->providers_[TEST_USER_ID] = getter;
    int fd = fuse_->nextFd_++;
    fuse_->fdMap_[fd] = {static_cast<pid_t>(TEST_PID), TEST_USER_ID, TEST_FILE_ID, 0, 0, 5};
    struct fuse_file_info fi{};
    fi.fh = static_cast<uint64_t>(fd);
    char buf[1024] = {0};
    int ret = PasteboardFuseManager::ReadHandler("/test", buf, 1024, 5, &fi);
    EXPECT_EQ(ret, 0);
    EXPECT_EQ(getter->readCallCount_, 0);
}

/**
 * @tc.name: ReadHandler_ClampToFileSize_001
 * @tc.desc: should clamp requested length to fileSize - offset so provider never reads past EOF
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, ReadHandler_ClampToFileSize_001, TestSize.Level1)
{
    SetupAuthorizedContext(TEST_PID);
    auto *getter = new MockFuseGetter();
    getter->onReadHook_ = [](int64_t offset, int32_t length, std::vector<uint8_t> &data) {
        data.assign(static_cast<size_t>(length), 0xAB);
        return 0;
    };
    fuse_->providers_[TEST_USER_ID] = getter;
    int fd = fuse_->nextFd_++;
    fuse_->fdMap_[fd] = {static_cast<pid_t>(TEST_PID), TEST_USER_ID, TEST_FILE_ID, 0, 0, 5};
    struct fuse_file_info fi{};
    fi.fh = static_cast<uint64_t>(fd);
    char buf[1024] = {0};
    int ret = PasteboardFuseManager::ReadHandler("/test", buf, 1024, 0, &fi);
    EXPECT_EQ(ret, 5);
    ASSERT_EQ(getter->readCalls_.size(), 1u);
    EXPECT_EQ(getter->readCalls_[0].first, 0);
    EXPECT_EQ(getter->readCalls_[0].second, 5);
    EXPECT_EQ(static_cast<unsigned char>(buf[0]), 0xAB);
}

/**
 * @tc.name: ReadHandler_ShortReadAccumulates_001
 * @tc.desc: should keep requesting the remaining bytes until the expected size is filled
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, ReadHandler_ShortReadAccumulates_001, TestSize.Level1)
{
    SetupAuthorizedContext(TEST_PID);
    auto *getter = new MockFuseGetter();
    getter->onReadHook_ = [](int64_t offset, int32_t length, std::vector<uint8_t> &data) {
        if (offset == 0) {
            data = {1, 2, 3, 4};
        } else {
            data = {5, 6, 7, 8, 9, 10};
        }
        return 0;
    };
    fuse_->providers_[TEST_USER_ID] = getter;
    int fd = fuse_->nextFd_++;
    fuse_->fdMap_[fd] = {static_cast<pid_t>(TEST_PID), TEST_USER_ID, TEST_FILE_ID, 0, 0, 10};
    struct fuse_file_info fi{};
    fi.fh = static_cast<uint64_t>(fd);
    char buf[1024] = {0};
    int ret = PasteboardFuseManager::ReadHandler("/test", buf, 10, 0, &fi);
    EXPECT_EQ(ret, 10);
    ASSERT_EQ(getter->readCalls_.size(), 2u);
    EXPECT_EQ(getter->readCalls_[0].first, 0);
    EXPECT_EQ(getter->readCalls_[0].second, 10);
    EXPECT_EQ(getter->readCalls_[1].first, 4);
    EXPECT_EQ(getter->readCalls_[1].second, 6);
    for (int i = 0; i < 10; i++) {
        EXPECT_EQ(buf[i], i + 1);
    }
}

/**
 * @tc.name: ReadHandler_EmptyReadKnownSize_Eio_001
 * @tc.desc: should return -EIO when provider reports success with no data while size is known
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, ReadHandler_EmptyReadKnownSize_Eio_001, TestSize.Level1)
{
    SetupAuthorizedContext(TEST_PID);
    auto *getter = new MockFuseGetter();
    getter->onReadHook_ = [](int64_t offset, int32_t length, std::vector<uint8_t> &data) {
        return 0;
    };
    fuse_->providers_[TEST_USER_ID] = getter;
    int fd = fuse_->nextFd_++;
    fuse_->fdMap_[fd] = {static_cast<pid_t>(TEST_PID), TEST_USER_ID, TEST_FILE_ID, 0, 0, 10};
    struct fuse_file_info fi{};
    fi.fh = static_cast<uint64_t>(fd);
    char buf[1024] = {0};
    int ret = PasteboardFuseManager::ReadHandler("/test", buf, 10, 0, &fi);
    EXPECT_EQ(ret, -EIO);
}

/**
 * @tc.name: ReadHandler_EmptyReadUnknownSize_Eof_001
 * @tc.desc: should treat a successful empty read as provider EOF when file size is unknown
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, ReadHandler_EmptyReadUnknownSize_Eof_001, TestSize.Level1)
{
    SetupAuthorizedContext(TEST_PID);
    auto *getter = new MockFuseGetter();
    getter->onReadHook_ = [](int64_t offset, int32_t length, std::vector<uint8_t> &data) {
        return 0;
    };
    fuse_->providers_[TEST_USER_ID] = getter;
    int fd = fuse_->nextFd_++;
    fuse_->fdMap_[fd] = {static_cast<pid_t>(TEST_PID), TEST_USER_ID, TEST_FILE_ID, 0, 0, -1};
    struct fuse_file_info fi{};
    fi.fh = static_cast<uint64_t>(fd);
    char buf[1024] = {0};
    int ret = PasteboardFuseManager::ReadHandler("/test", buf, 10, 0, &fi);
    EXPECT_EQ(ret, 0);
}

/**
 * @tc.name: ReadHandler_PartialThenEmptyUnknownSize_Eof_001
 * @tc.desc: should return accumulated bytes when provider EOFs after a partial read with unknown size
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, ReadHandler_PartialThenEmptyUnknownSize_Eof_001, TestSize.Level1)
{
    SetupAuthorizedContext(TEST_PID);
    auto *getter = new MockFuseGetter();
    getter->onReadHook_ = [](int64_t offset, int32_t length, std::vector<uint8_t> &data) {
        if (offset == 0) {
            data = {1, 2, 3, 4};
            return 0;
        }
        return 0;
    };
    fuse_->providers_[TEST_USER_ID] = getter;
    int fd = fuse_->nextFd_++;
    fuse_->fdMap_[fd] = {static_cast<pid_t>(TEST_PID), TEST_USER_ID, TEST_FILE_ID, 0, 0, -1};
    struct fuse_file_info fi{};
    fi.fh = static_cast<uint64_t>(fd);
    char buf[1024] = {0};
    int ret = PasteboardFuseManager::ReadHandler("/test", buf, 10, 0, &fi);
    EXPECT_EQ(ret, 4);
    ASSERT_EQ(getter->readCalls_.size(), 2u);
}

/**
 * @tc.name: ReadHandler_OverRead_Eio_001
 * @tc.desc: should return -EIO when provider returns more bytes than requested
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, ReadHandler_OverRead_Eio_001, TestSize.Level1)
{
    SetupAuthorizedContext(TEST_PID);
    auto *getter = new MockFuseGetter();
    getter->onReadHook_ = [](int64_t offset, int32_t length, std::vector<uint8_t> &data) {
        data.assign(static_cast<size_t>(length) + 1, 0xCD);
        return 0;
    };
    fuse_->providers_[TEST_USER_ID] = getter;
    int fd = fuse_->nextFd_++;
    fuse_->fdMap_[fd] = {static_cast<pid_t>(TEST_PID), TEST_USER_ID, TEST_FILE_ID, 0, 0, 10};
    struct fuse_file_info fi{};
    fi.fh = static_cast<uint64_t>(fd);
    char buf[1024] = {0};
    int ret = PasteboardFuseManager::ReadHandler("/test", buf, 10, 0, &fi);
    EXPECT_EQ(ret, -EIO);
}

/**
 * @tc.name: ReadHandler_DripFeed_Deadline_001
 * @tc.desc: should abort with -EIO when the fill-up loop exceeds the read deadline
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, ReadHandler_DripFeed_Deadline_001, TestSize.Level1)
{
    SetupAuthorizedContext(TEST_PID);
    auto *getter = new MockFuseGetter();
    getter->onReadHook_ = [](int64_t offset, int32_t length, std::vector<uint8_t> &data) {
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
        data = {0x01};
        return 0;
    };
    fuse_->providers_[TEST_USER_ID] = getter;
    fuse_->readDeadline_ = std::chrono::milliseconds(50);
    int fd = fuse_->nextFd_++;
    fuse_->fdMap_[fd] = {static_cast<pid_t>(TEST_PID), TEST_USER_ID, TEST_FILE_ID, 0, 0, -1};
    struct fuse_file_info fi{};
    fi.fh = static_cast<uint64_t>(fd);
    char buf[1024] = {0};
    int ret = PasteboardFuseManager::ReadHandler("/test", buf, 1024, 0, &fi);
    EXPECT_EQ(ret, -EIO);
}

/**
 * @tc.name: ReadHandler_TransientRetryThenFill_001
 * @tc.desc: should retry a transient provider error and then fill the expected size
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, ReadHandler_TransientRetryThenFill_001, TestSize.Level1)
{
    SetupAuthorizedContext(TEST_PID);
    auto *getter = new MockFuseGetter();
    getter->onReadHook_ = [&calls = getter->readCallCount_](int64_t offset, int32_t length,
        std::vector<uint8_t> &data) -> int32_t {
        if (calls <= 1) {
            return -1;
        }
        data.assign(static_cast<size_t>(length), 0xEF);
        return 0;
    };
    fuse_->providers_[TEST_USER_ID] = getter;
    int fd = fuse_->nextFd_++;
    fuse_->fdMap_[fd] = {static_cast<pid_t>(TEST_PID), TEST_USER_ID, TEST_FILE_ID, 0, 0, 10};
    struct fuse_file_info fi{};
    fi.fh = static_cast<uint64_t>(fd);
    char buf[1024] = {0};
    int ret = PasteboardFuseManager::ReadHandler("/test", buf, 10, 0, &fi);
    EXPECT_EQ(ret, 10);
    EXPECT_EQ(getter->readCallCount_, 2);
    EXPECT_EQ(static_cast<unsigned char>(buf[0]), 0xEF);
}

/**
 * @tc.name: ReadHandler_DeadlineStopsRetries_001
 * @tc.desc: no new retry attempt may start once the read deadline has passed
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, ReadHandler_DeadlineStopsRetries_001, TestSize.Level1)
{
    SetupAuthorizedContext(TEST_PID);
    auto *getter = new MockFuseGetter();
    // 10ms per call: attempt 0 at ~10ms (before the 30ms deadline), attempt 1's
    // pre-check still passes, attempt 2's pre-check is necessarily past the
    // deadline (>= 50ms retry delay elapsed). Old behavior runs all 3 attempts.
    getter->onReadHook_ = [](int64_t offset, int32_t length, std::vector<uint8_t> &data) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        return -1;
    };
    fuse_->providers_[TEST_USER_ID] = getter;
    fuse_->readDeadline_ = std::chrono::milliseconds(30);
    int fd = fuse_->nextFd_++;
    fuse_->fdMap_[fd] = {static_cast<pid_t>(TEST_PID), TEST_USER_ID, TEST_FILE_ID, 0, 0, 10};
    struct fuse_file_info fi{};
    fi.fh = static_cast<uint64_t>(fd);
    char buf[1024] = {0};
    int ret = PasteboardFuseManager::ReadHandler("/test", buf, 10, 0, &fi);
    EXPECT_EQ(ret, -EIO);
    // A failing provider always exhausts MAX_READ_RETRIES+1 = 3 attempts unless the
    // deadline stops them; after the fix at most 2 attempts may start.
    EXPECT_LT(getter->readCallCount_, 3);
}

// ===== ReleaseHandler Tests (AC-04.6) =====

/**
 * @tc.name: ReleaseHandler_Success_001
 * @tc.desc: should return 0 and remove fd from fdMap when close succeeds (AC-04.6)
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, ReleaseHandler_Success_001, TestSize.Level1)
{
    SetupAuthorizedContext(TEST_PID);
    int fd = fuse_->nextFd_++;
    fuse_->fdMap_[fd] = {static_cast<pid_t>(TEST_PID), TEST_USER_ID, "", 0, 0};
    struct fuse_file_info fi{};
    fi.fh = static_cast<uint64_t>(fd);
    int ret = PasteboardFuseManager::ReleaseHandler("/test", &fi);
    EXPECT_EQ(ret, 0);
    EXPECT_EQ(fuse_->fdMap_.count(fd), 0u);
}

/**
 * @tc.name: ReleaseHandler_InvalidFd_001
 * @tc.desc: should return 0 when fd is not in fdMap (no-op for invalid fd)
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, ReleaseHandler_InvalidFd_001, TestSize.Level1)
{
    SetupAuthorizedContext(TEST_PID);
    struct fuse_file_info fi{};
    fi.fh = 9999;
    int ret = PasteboardFuseManager::ReleaseHandler("/test", &fi);
    EXPECT_EQ(ret, 0);
}

// ===== ReaddirHandler Tests (AC-03.4, AC-04.2) =====

/**
 * @tc.name: ReaddirHandler_Unauthorized_001
 * @tc.desc: should return -EACCES when unauthorized access (AC-04.2)
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, ReaddirHandler_Unauthorized_001, TestSize.Level1)
{
    SetupUnauthorizedContext();
    int ret = PasteboardFuseManager::ReaddirHandler("/", nullptr,
        reinterpret_cast<void *>(&TestFiller), 0, nullptr, 0);
    EXPECT_EQ(ret, -EACCES);
}

/**
 * @tc.name: ReaddirHandler_Root_001
 * @tc.desc: should return 0 and list files when readdir on root path "/" (AC-03.4)
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, ReaddirHandler_Root_001, TestSize.Level1)
{
    SetupAuthorizedContext(TEST_PID);
    std::vector<FuseNode> infos = {
        {"file_a", "a.txt", 0, 100, 0, TEST_RECORD_ID, {}},
        {"file_b", "b.txt", 0, 200, 0, TEST_RECORD_ID, {}}
    };
    fuse_->SetProvider(TEST_USER_ID, nullptr, TEST_DATA_ID, infos, TEST_PID);
    int ret = PasteboardFuseManager::ReaddirHandler("/", nullptr,
        reinterpret_cast<void *>(&TestFiller), 0, nullptr, 0);
    EXPECT_EQ(ret, 0);
}

/**
 * @tc.name: ReaddirHandler_NonRoot_001
 * @tc.desc: should return -ENOENT when readdir on non-root path
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, ReaddirHandler_NonRoot_001, TestSize.Level1)
{
    SetupAuthorizedContext(TEST_PID);
    int ret = PasteboardFuseManager::ReaddirHandler("/subdir", nullptr,
        reinterpret_cast<void *>(&TestFiller), 0, nullptr, 0);
    EXPECT_EQ(ret, -ENOENT);
}

// ===== GetMountPath Test =====

/**
 * @tc.name: GetMountPath_001
 * @tc.desc: should return path containing userId and pasteboard directory name
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, GetMountPath_001, TestSize.Level1)
{
    std::string path = fuse_->GetMountPath(TEST_USER_ID);
    EXPECT_NE(path.find("clipboard"), std::string::npos);
    EXPECT_NE(path.find(std::to_string(TEST_USER_ID)), std::string::npos);
}

// ===== Null fuse_get_context Tests (AC: null pointer safety) =====

/**
 * @tc.name: StatHandler_NullContext_001
 * @tc.desc: should return -EACCES when fuse_get_context returns nullptr
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, StatHandler_NullContext_001, TestSize.Level1)
{
    EXPECT_CALL(*fuseMock_, fuse_get_context()).WillRepeatedly(Return(nullptr));
    struct stat stbuf;
    int ret = PasteboardFuseManager::StatHandler("/test", &stbuf, nullptr);
    EXPECT_EQ(ret, -EACCES);
}

/**
 * @tc.name: OpenHandler_NullContext_001
 * @tc.desc: should return -EACCES when fuse_get_context returns nullptr
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, OpenHandler_NullContext_001, TestSize.Level1)
{
    EXPECT_CALL(*fuseMock_, fuse_get_context()).WillRepeatedly(Return(nullptr));
    struct fuse_file_info fi{};
    int ret = PasteboardFuseManager::OpenHandler("/test", &fi);
    EXPECT_EQ(ret, -EACCES);
}

/**
 * @tc.name: ReadHandler_NullContext_001
 * @tc.desc: should return -EACCES when fuse_get_context returns nullptr
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, ReadHandler_NullContext_001, TestSize.Level1)
{
    EXPECT_CALL(*fuseMock_, fuse_get_context()).WillRepeatedly(Return(nullptr));
    struct fuse_file_info fi{};
    char buf[1024];
    int ret = PasteboardFuseManager::ReadHandler("/test", buf, 1024, 0, &fi);
    EXPECT_EQ(ret, -EACCES);
}

/**
 * @tc.name: ReleaseHandler_NullContext_001
 * @tc.desc: should return 0 when fuse_get_context returns nullptr (no-op for release)
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, ReleaseHandler_NullContext_001, TestSize.Level1)
{
    EXPECT_CALL(*fuseMock_, fuse_get_context()).WillRepeatedly(Return(nullptr));
    struct fuse_file_info fi{};
    int ret = PasteboardFuseManager::ReleaseHandler("/test", &fi);
    EXPECT_EQ(ret, 0);
}

/**
 * @tc.name: ReaddirHandler_NullContext_001
 * @tc.desc: should return -EACCES when fuse_get_context returns nullptr
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, ReaddirHandler_NullContext_001, TestSize.Level1)
{
    EXPECT_CALL(*fuseMock_, fuse_get_context()).WillRepeatedly(Return(nullptr));
    int ret = PasteboardFuseManager::ReaddirHandler("/", nullptr,
        reinterpret_cast<void *>(&TestFiller), 0, nullptr, 0);
    EXPECT_EQ(ret, -EACCES);
}

// ===== OpenHandler TOCTOU Tests (AC: atomic auth + fdMap) =====

/**
 * @tc.name: OpenHandler_ToctouSafety_001
 * @tc.desc: should atomically check auth and assign fd under the same lock
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, OpenHandler_ToctouSafety_001, TestSize.Level1)
{
    SetupAuthorizedContext(TEST_PID);
    std::vector<FuseNode> infos = {{TEST_FILE_ID, TEST_FILE_NAME, 0, 1024, 0, TEST_RECORD_ID, {}}};
    fuse_->SetProvider(TEST_USER_ID, nullptr, TEST_DATA_ID, infos, TEST_PID);
    struct fuse_file_info fi{};
    std::string path = "/" + std::to_string(TEST_DATA_ID) + "/" + std::to_string(TEST_RECORD_ID) + "/" + TEST_FILE_NAME;
    int ret = PasteboardFuseManager::OpenHandler(path.c_str(), &fi);
    EXPECT_EQ(ret, 0);
    EXPECT_NE(fi.fh, 0u);
    int32_t assignedFd = static_cast<int32_t>(fi.fh);
    EXPECT_EQ(fuse_->fdMap_.count(assignedFd), 1u);
}

// ===== Multi-User Isolation Tests (AC: per-session user scoping) =====

/**
 * @tc.name: MultiUser_Isolation_001
 * @tc.desc: should deny cross-user uid authorization and cross-user file access via another session's context
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, MultiUser_Isolation_001, TestSize.Level1)
{
    constexpr int32_t userA = 100;
    constexpr int32_t userB = 200;
    constexpr int32_t pidA = 1111;
    constexpr int32_t pidB = 2222;
    constexpr uint32_t dataIdA = 1;
    constexpr uint32_t dataIdB = 2;
    // Authorization is uid based since the lowlevel migration (CheckAuthorizationLocked compares
    // the fuse ctx uid), so the paste caller uids must be registered the same way OnGetData does.
    fuse_->authorizedPastePids_[userA][pidA] = static_cast<uid_t>(pidA);
    fuse_->authorizedPastePids_[userB][pidB] = static_cast<uid_t>(pidB);
    fuse_->authorizedPasteUids_[userA].insert(static_cast<uid_t>(pidA));
    fuse_->authorizedPasteUids_[userB].insert(static_cast<uid_t>(pidB));
    std::vector<FuseNode> infosA = {{"file_a", "a.txt", 0, 100, 0, TEST_RECORD_ID, {}}};
    std::vector<FuseNode> infosB = {{"file_b", "b.txt", 0, 200, 0, TEST_RECORD_ID, {}}};
    fuse_->SetProvider(userA, nullptr, dataIdA, infosA, pidA);
    fuse_->SetProvider(userB, nullptr, dataIdB, infosB, pidB);
    PasteboardFuseManager::SessionContext ctxA{ fuse_, userA };
    // userB's uid is not registered for userA's session, so the request must be denied.
    fuseMock_->mockContext_.pid = pidB;
    fuseMock_->mockContext_.uid = static_cast<uid_t>(pidB);
    fuseMock_->mockContext_.private_data = &ctxA;
    EXPECT_CALL(*fuseMock_, fuse_get_context()).WillRepeatedly(Return(&fuseMock_->mockContext_));
    struct stat stbuf;
    std::string pathA = "/" + std::to_string(dataIdA) + "/" + std::to_string(TEST_RECORD_ID) + "/a.txt";
    int ret = PasteboardFuseManager::StatHandler(pathA.c_str(), &stbuf, nullptr);
    EXPECT_EQ(ret, -EACCES);
    // userA's uid passes authorization, but userB's data stays invisible in userA's session.
    fuseMock_->mockContext_.pid = pidA;
    fuseMock_->mockContext_.uid = static_cast<uid_t>(pidA);
    std::string pathB = "/" + std::to_string(dataIdB) + "/" + std::to_string(TEST_RECORD_ID) + "/b.txt";
    ret = PasteboardFuseManager::StatHandler(pathB.c_str(), &stbuf, nullptr);
    EXPECT_EQ(ret, -ENOENT);
}

/**
 * @tc.name: GetFileInfo_ScopedByUser_001
 * @tc.desc: should only return files belonging to the given userId, not another user's file with the same fileId
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, GetFileInfo_ScopedByUser_001, TestSize.Level1)
{
    constexpr int32_t userA = 100;
    constexpr int32_t userB = 200;
    constexpr uint32_t dataIdA = 1;
    constexpr uint32_t dataIdB = 2;
    constexpr uint32_t sharedRecordId = 5;
    constexpr pid_t copierPidA = 3100;
    constexpr pid_t copierPidB = 3200;
    const std::string sameFileName = "shared.txt";
    std::vector<FuseNode> infosA = {{"shared_file", sameFileName, 0, 111, 0, sharedRecordId, {}}};
    std::vector<FuseNode> infosB = {{"shared_file", sameFileName, 0, 222, 0, sharedRecordId, {}}};
    fuse_->SetProvider(userA, nullptr, dataIdA, infosA, copierPidA);
    fuse_->SetProvider(userB, nullptr, dataIdB, infosB, copierPidB);
    std::lock_guard<std::mutex> lock(fuse_->mutex_);
    auto infoA = fuse_->GetFileInfoLocked(userA, dataIdA, sharedRecordId, sameFileName);
    ASSERT_NE(infoA, nullptr);
    EXPECT_EQ(infoA->userId, userA);
    EXPECT_EQ(infoA->fileSize, 111);
    auto infoB = fuse_->GetFileInfoLocked(userB, dataIdB, sharedRecordId, sameFileName);
    ASSERT_NE(infoB, nullptr);
    EXPECT_EQ(infoB->userId, userB);
    EXPECT_EQ(infoB->fileSize, 222);
    auto infoMiss = fuse_->GetFileInfoLocked(userA, dataIdA, sharedRecordId, "nonexistent.txt");
    EXPECT_EQ(infoMiss, nullptr);
}

// ===== SetProvider Populates rootNodes_ Tests =====

/**
 * @tc.name: SetProvider_PopulatesFileInfos_001
 * @tc.desc: SetProvider should populate rootNodes_ so handlers find files via /<dataId>/<recordId>/<fileName>
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, SetProvider_PopulatesFileInfos_001, TestSize.Level1)
{
    SetupAuthorizedContext(TEST_PID);
    auto *getter = new MockFuseGetter();
    getter->stat_.size = 2048;
    getter->stat_.modifyTime = 9000;
    std::vector<FuseNode> infos = {{TEST_FILE_ID, TEST_FILE_NAME, 0, 2048, 9000, TEST_RECORD_ID, {}}};
    fuse_->SetProvider(TEST_USER_ID, getter, TEST_DATA_ID, infos, TEST_PID);
    EXPECT_EQ(fuse_->rootNodes_.count(TEST_USER_ID), 1u);
    EXPECT_EQ(fuse_->rootNodes_[TEST_USER_ID].size(), 1u);
    EXPECT_EQ(fuse_->rootNodes_[TEST_USER_ID][0].id, TEST_FILE_ID);
    EXPECT_EQ(fuse_->rootNodes_[TEST_USER_ID][0].recordId, TEST_RECORD_ID);
    EXPECT_EQ(fuse_->rootNodes_[TEST_USER_ID][0].name, TEST_FILE_NAME);
    struct stat stbuf;
    std::string path = "/" + std::to_string(TEST_DATA_ID) + "/" + std::to_string(TEST_RECORD_ID) + "/" + TEST_FILE_NAME;
    int ret = PasteboardFuseManager::StatHandler(path.c_str(), &stbuf, nullptr);
    EXPECT_EQ(ret, 0);
    EXPECT_EQ(stbuf.st_size, 2048);
}

/**
 * @tc.name: StatHandler_DataIdDir_001
 * @tc.desc: should return 0 and set S_IFDIR mode when stat a dataId directory /<dataId>
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, StatHandler_DataIdDir_001, TestSize.Level1)
{
    SetupAuthorizedContext(TEST_PID);
    std::vector<FuseNode> infos = {{TEST_FILE_ID, TEST_FILE_NAME, 0, 100, 0, TEST_RECORD_ID, {}}};
    fuse_->SetProvider(TEST_USER_ID, nullptr, TEST_DATA_ID, infos, TEST_PID);
    struct stat stbuf;
    std::string path = "/" + std::to_string(TEST_DATA_ID);
    int ret = PasteboardFuseManager::StatHandler(path.c_str(), &stbuf, nullptr);
    EXPECT_EQ(ret, 0);
    EXPECT_TRUE(stbuf.st_mode & S_IFDIR);
}

/**
 * @tc.name: ReaddirHandler_DataIdDir_001
 * @tc.desc: should return 0 and list recordId directories when readdir on /<dataId>
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, ReaddirHandler_DataIdDir_001, TestSize.Level1)
{
    SetupAuthorizedContext(TEST_PID);
    std::vector<FuseNode> infos = {
        {"file_a", "a.txt", 0, 100, 0, TEST_RECORD_ID, {}},
        {"file_b", "b.txt", 0, 200, 0, TEST_RECORD_ID, {}}
    };
    fuse_->SetProvider(TEST_USER_ID, nullptr, TEST_DATA_ID, infos, TEST_PID);
    std::string path = "/" + std::to_string(TEST_DATA_ID);
    int ret = PasteboardFuseManager::ReaddirHandler(path.c_str(), nullptr,
        reinterpret_cast<void *>(&TestFiller), 0, nullptr, 0);
    EXPECT_EQ(ret, 0);
}

// ===== ParsePath Comprehensive Branch Tests =====

/**
 * @tc.name: ParsePath_001
 * @tc.desc: ParsePath returns PATH_INVALID for nullptr and non-slash-prefixed paths
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, ParsePath_001, TestSize.Level1)
{
    uint32_t dataId = 0;
    uint32_t recordId = 0;
    std::string fileName;
    EXPECT_EQ(PasteboardFuseManager::ParsePath(nullptr, dataId, recordId, fileName),
        PasteboardFuseManager::PATH_INVALID);
    EXPECT_EQ(PasteboardFuseManager::ParsePath("noslash", dataId, recordId, fileName),
        PasteboardFuseManager::PATH_INVALID);
}

/**
 * @tc.name: ParsePath_002
 * @tc.desc: ParsePath returns PATH_ROOT for "/", PATH_DATA_DIR for /<dataId> and
 *           PATH_RECORD_DIR for /<dataId>/<recordId> (no trailing slash)
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, ParsePath_002, TestSize.Level1)
{
    uint32_t dataId = 0;
    uint32_t recordId = 0;
    std::string fileName;
    EXPECT_EQ(PasteboardFuseManager::ParsePath("/", dataId, recordId, fileName),
        PasteboardFuseManager::PATH_ROOT);
    EXPECT_EQ(PasteboardFuseManager::ParsePath("/123", dataId, recordId, fileName),
        PasteboardFuseManager::PATH_DATA_DIR);
    EXPECT_EQ(dataId, 123u);
    EXPECT_EQ(PasteboardFuseManager::ParsePath("/123/", dataId, recordId, fileName),
        PasteboardFuseManager::PATH_INVALID);
    EXPECT_EQ(PasteboardFuseManager::ParsePath("/123/456", dataId, recordId, fileName),
        PasteboardFuseManager::PATH_RECORD_DIR);
    EXPECT_EQ(dataId, 123u);
    EXPECT_EQ(recordId, 456u);
}

/**
 * @tc.name: ParsePath_003
 * @tc.desc: ParsePath returns PATH_RECORD_DIR for /<dataId>/<recordId> and PATH_FILE for file path;
 *           a trailing slash after the record segment leaves an empty file name (PATH_INVALID)
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, ParsePath_003, TestSize.Level1)
{
    uint32_t dataId = 0;
    uint32_t recordId = 0;
    std::string fileName;
    EXPECT_EQ(PasteboardFuseManager::ParsePath("/123/456/", dataId, recordId, fileName),
        PasteboardFuseManager::PATH_INVALID);
    EXPECT_EQ(dataId, 123u);
    EXPECT_EQ(recordId, 456u);
    EXPECT_EQ(PasteboardFuseManager::ParsePath("/123/456", dataId, recordId, fileName),
        PasteboardFuseManager::PATH_RECORD_DIR);
    EXPECT_EQ(PasteboardFuseManager::ParsePath("/123/456/file.txt", dataId, recordId, fileName),
        PasteboardFuseManager::PATH_FILE);
    EXPECT_EQ(fileName, "file.txt");
}

/**
 * @tc.name: ParsePath_004
 * @tc.desc: ParsePath returns PATH_INVALID for non-numeric dataId or recordId segments
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, ParsePath_004, TestSize.Level1)
{
    uint32_t dataId = 0;
    uint32_t recordId = 0;
    std::string fileName;
    EXPECT_EQ(PasteboardFuseManager::ParsePath("/abc", dataId, recordId, fileName),
        PasteboardFuseManager::PATH_INVALID);
    EXPECT_EQ(PasteboardFuseManager::ParsePath("/123/abc", dataId, recordId, fileName),
        PasteboardFuseManager::PATH_INVALID);
    EXPECT_EQ(PasteboardFuseManager::ParsePath("/123/abc/file", dataId, recordId, fileName),
        PasteboardFuseManager::PATH_INVALID);
}

// ===== StatHandler PATH_RECORD_DIR and DataIdDir NotFound Branches =====

/**
 * @tc.name: StatHandler_RecordIdDir_001
 * @tc.desc: should return 0 and set S_IFDIR when stat a recordId directory /<dataId>/<recordId>
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, StatHandler_RecordIdDir_001, TestSize.Level1)
{
    SetupAuthorizedContext(TEST_PID);
    std::vector<FuseNode> infos = {{TEST_FILE_ID, TEST_FILE_NAME, 0, 100, 0, TEST_RECORD_ID, {}}};
    fuse_->SetProvider(TEST_USER_ID, nullptr, TEST_DATA_ID, infos, TEST_PID);
    struct stat stbuf;
    std::string path = "/" + std::to_string(TEST_DATA_ID) + "/" + std::to_string(TEST_RECORD_ID);
    int ret = PasteboardFuseManager::StatHandler(path.c_str(), &stbuf, nullptr);
    EXPECT_EQ(ret, 0);
    EXPECT_TRUE(stbuf.st_mode & S_IFDIR);
}

/**
 * @tc.name: StatHandler_RecordIdDir_NotFound_001
 * @tc.desc: should return -ENOENT when stat a recordId directory that has no matching records
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, StatHandler_RecordIdDir_NotFound_001, TestSize.Level1)
{
    SetupAuthorizedContext(TEST_PID);
    struct stat stbuf;
    int ret = PasteboardFuseManager::StatHandler("/999/888", &stbuf, nullptr);
    EXPECT_EQ(ret, -ENOENT);
}

/**
 * @tc.name: StatHandler_DataIdDir_NotFound_001
 * @tc.desc: should return -ENOENT when stat a dataId directory that has no matching data
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, StatHandler_DataIdDir_NotFound_001, TestSize.Level1)
{
    SetupAuthorizedContext(TEST_PID);
    struct stat stbuf;
    int ret = PasteboardFuseManager::StatHandler("/999", &stbuf, nullptr);
    EXPECT_EQ(ret, -ENOENT);
}

// ===== OpenHandler EISDIR Branch Tests =====

/**
 * @tc.name: OpenHandler_DirPath_001
 * @tc.desc: should return -EISDIR when opening a dataId directory path
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, OpenHandler_DirPath_001, TestSize.Level1)
{
    SetupAuthorizedContext(TEST_PID);
    std::vector<FuseNode> infos = {{TEST_FILE_ID, TEST_FILE_NAME, 0, 100, 0, TEST_RECORD_ID, {}}};
    fuse_->SetProvider(TEST_USER_ID, nullptr, TEST_DATA_ID, infos, TEST_PID);
    struct fuse_file_info fi{};
    std::string path = "/" + std::to_string(TEST_DATA_ID);
    int ret = PasteboardFuseManager::OpenHandler(path.c_str(), &fi);
    EXPECT_EQ(ret, -EISDIR);
}

/**
 * @tc.name: OpenHandler_RecordIdDir_001
 * @tc.desc: should return -ENOENT when opening a recordId directory path (only the
 *           dataId directory reports -EISDIR)
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, OpenHandler_RecordIdDir_001, TestSize.Level1)
{
    SetupAuthorizedContext(TEST_PID);
    std::vector<FuseNode> infos = {{TEST_FILE_ID, TEST_FILE_NAME, 0, 100, 0, TEST_RECORD_ID, {}}};
    fuse_->SetProvider(TEST_USER_ID, nullptr, TEST_DATA_ID, infos, TEST_PID);
    struct fuse_file_info fi{};
    std::string path = "/" + std::to_string(TEST_DATA_ID) + "/" + std::to_string(TEST_RECORD_ID);
    int ret = PasteboardFuseManager::OpenHandler(path.c_str(), &fi);
    EXPECT_EQ(ret, -ENOENT);
}

// ===== ReaddirHandler PATH_RECORD_DIR Branch Tests =====

/**
 * @tc.name: ReaddirHandler_RecordIdDir_001
 * @tc.desc: should return 0 and list files when readdir on /<dataId>/<recordId>
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, ReaddirHandler_RecordIdDir_001, TestSize.Level1)
{
    SetupAuthorizedContext(TEST_PID);
    std::vector<FuseNode> infos = {
        {"file_a", "a.txt", 0, 100, 0, TEST_RECORD_ID, {}},
        {"file_b", "b.txt", 0, 200, 0, TEST_RECORD_ID, {}}
    };
    fuse_->SetProvider(TEST_USER_ID, nullptr, TEST_DATA_ID, infos, TEST_PID);
    std::string path = "/" + std::to_string(TEST_DATA_ID) + "/" + std::to_string(TEST_RECORD_ID);
    int ret = PasteboardFuseManager::ReaddirHandler(path.c_str(), nullptr,
        reinterpret_cast<void *>(&TestFiller), 0, nullptr, 0);
    EXPECT_EQ(ret, 0);
}

/**
 * @tc.name: ReaddirHandler_RecordIdDir_NotFound_001
 * @tc.desc: should return -ENOENT when readdir on a recordId directory with no matching data
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, ReaddirHandler_RecordIdDir_NotFound_001, TestSize.Level1)
{
    SetupAuthorizedContext(TEST_PID);
    std::string path = "/999/888";
    int ret = PasteboardFuseManager::ReaddirHandler(path.c_str(), nullptr,
        reinterpret_cast<void *>(&TestFiller), 0, nullptr, 0);
    EXPECT_EQ(ret, -ENOENT);
}

// ===== OnAppExit Copy-App Path and Paste-App Remaining-Pid Branches =====

/**
 * @tc.name: OnAppExit_CopyApp_001
 * @tc.desc: when the exiting app is the copy app (provider exists), cleanup provider + stop session
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, OnAppExit_CopyApp_001, TestSize.Level1)
{
    auto *getter = new MockFuseGetter();
    std::vector<FuseNode> infos = {{TEST_FILE_ID, TEST_FILE_NAME, 0, 1024, 0, TEST_RECORD_ID, {}}};
    fuse_->SetProvider(TEST_USER_ID, getter, TEST_DATA_ID, infos, TEST_PID);
    fuse_->authorizedPastePids_[TEST_USER_ID][TEST_PID] = static_cast<uid_t>(TEST_PID);
    fuse_->OnAppExit(TEST_PID, TEST_USER_ID);
    EXPECT_FALSE(fuse_->HasProvider(TEST_USER_ID));
    EXPECT_EQ(fuse_->authorizedPastePids_.count(TEST_USER_ID), 0u);
    EXPECT_EQ(fuse_->rootNodes_.count(TEST_USER_ID), 0u);
}

/**
 * @tc.name: OnAppExit_PasteApp_RemainingPids_001
 * @tc.desc: when a paste app exits but other authorized pids remain, do NOT clear the pid set
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, OnAppExit_PasteApp_RemainingPids_001, TestSize.Level1)
{
    constexpr int32_t otherPid = 5555;
    fuse_->authorizedPastePids_[TEST_USER_ID][TEST_PID] = static_cast<uid_t>(TEST_PID);
    fuse_->authorizedPastePids_[TEST_USER_ID][otherPid] = static_cast<uid_t>(otherPid);
    fuse_->authorizedPasteUids_[TEST_USER_ID].insert(static_cast<uid_t>(TEST_PID));
    fuse_->authorizedPasteUids_[TEST_USER_ID].insert(static_cast<uid_t>(otherPid));
    fuse_->OnAppExit(TEST_PID, TEST_USER_ID);
    EXPECT_EQ(fuse_->authorizedPastePids_[TEST_USER_ID].count(TEST_PID), 0u);
    EXPECT_EQ(fuse_->authorizedPastePids_[TEST_USER_ID].count(otherPid), 1u);
    EXPECT_EQ(fuse_->authorizedPasteUids_[TEST_USER_ID].count(static_cast<uid_t>(TEST_PID)), 0u);
    EXPECT_EQ(fuse_->authorizedPasteUids_[TEST_USER_ID].count(static_cast<uid_t>(otherPid)), 1u);
}

/**
 * @tc.name: OnAppExit_UnrelatedApp_001
 * @tc.desc: an unrelated app exit must not tear down the copier's provider or a paster's authorization
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, OnAppExit_UnrelatedApp_001, TestSize.Level1)
{
    auto *getter = new MockFuseGetter();
    std::vector<FuseNode> infos = {{TEST_FILE_ID, TEST_FILE_NAME, 0, 1024, 0, TEST_RECORD_ID, {}}};
    fuse_->SetProvider(TEST_USER_ID, getter, TEST_DATA_ID, infos, TEST_PID);
    fuse_->authorizedPastePids_[TEST_USER_ID][TEST_PID + 1] = static_cast<uid_t>(TEST_PID + 1);
    fuse_->authorizedPasteUids_[TEST_USER_ID].insert(static_cast<uid_t>(TEST_PID + 1));
    fuse_->OnAppExit(UNAUTHORIZED_PID, TEST_USER_ID);
    EXPECT_TRUE(fuse_->HasProvider(TEST_USER_ID));
    EXPECT_EQ(fuse_->authorizedPasteUids_[TEST_USER_ID].count(static_cast<uid_t>(TEST_PID + 1)), 1u);
    EXPECT_EQ(fuse_->authorizedPastePids_[TEST_USER_ID].count(TEST_PID + 1), 1u);
}

/**
 * @tc.name: OnAppExit_PasteApp_SharedUid_001
 * @tc.desc: the paster uid authorization is dropped only when the last pid of that uid exits
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, OnAppExit_PasteApp_SharedUid_001, TestSize.Level1)
{
    auto *getter = new MockFuseGetter();
    std::vector<FuseNode> infos = {{TEST_FILE_ID, TEST_FILE_NAME, 0, 1024, 0, TEST_RECORD_ID, {}}};
    fuse_->SetProvider(TEST_USER_ID, getter, TEST_DATA_ID, infos, TEST_PID);
    constexpr pid_t pidOne = 2001;
    constexpr pid_t pidTwo = 2002;
    constexpr uid_t sharedUid = 3000;
    fuse_->authorizedPastePids_[TEST_USER_ID][pidOne] = sharedUid;
    fuse_->authorizedPastePids_[TEST_USER_ID][pidTwo] = sharedUid;
    fuse_->authorizedPasteUids_[TEST_USER_ID].insert(sharedUid);
    fuse_->OnAppExit(pidOne, TEST_USER_ID);
    EXPECT_TRUE(fuse_->HasProvider(TEST_USER_ID));
    EXPECT_EQ(fuse_->authorizedPasteUids_[TEST_USER_ID].count(sharedUid), 1u);
    EXPECT_EQ(fuse_->authorizedPastePids_[TEST_USER_ID].count(pidTwo), 1u);
    fuse_->OnAppExit(pidTwo, TEST_USER_ID);
    EXPECT_TRUE(fuse_->HasProvider(TEST_USER_ID));
    EXPECT_EQ(fuse_->authorizedPasteUids_.count(TEST_USER_ID), 0u);
    EXPECT_EQ(fuse_->authorizedPastePids_.count(TEST_USER_ID), 0u);
}

// ===== OnGetData Session-Exists and StopSessionLoop No-Session Branches =====

/**
 * @tc.name: OnGetData_SessionExists_001
 * @tc.desc: should return 0 without mounting when a FUSE session already exists for the userId
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, OnGetData_SessionExists_001, TestSize.Level1)
{
    fuse_->authorizedPastePids_[TEST_USER_ID][TEST_PID] = static_cast<uid_t>(TEST_PID);
    fuse_->fuseSessions_[TEST_USER_ID].running.store(true);
    EXPECT_CALL(*mountMock_, MountUdmfClipFuse(_, _, _)).Times(0);
    int32_t ret = fuse_->OnGetData(TEST_USER_ID);
    EXPECT_EQ(ret, 0);
}

/**
 * @tc.name: StopSessionLoop_NoSession_001
 * @tc.desc: StopSessionLoop should be a no-op (no crash) when no session exists for the userId
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, StopSessionLoop_NoSession_001, TestSize.Level1)
{
    fuse_->StopSessionLoop(TEST_USER_ID);
    SUCCEED();
}

// ===== OnGetData Concurrent Mount Lifecycle Serialization =====

/**
 * @tc.name: OnGetData_ConcurrentMount_001
 * @tc.desc: concurrent OnGetData must issue a single mount and never umount the
 *           shared live mount; a duplicate mount used to replace the live mount
 *           (storage manager umounts the shared path first) and the losing caller
 *           then umounted the only live mount, so app open() failed with ENOENT
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, OnGetData_ConcurrentMount_001, TestSize.Level1)
{
    void *userdata = nullptr;
    auto releaseFlag = std::make_shared<std::atomic<bool>>(false);
    ExpectLiveSessionLoop(&userdata, releaseFlag);
    auto mountCount = std::make_shared<std::atomic<int32_t>>(0);
    ON_CALL(*mountMock_, MountUdmfClipFuse(_, _, _))
        .WillByDefault(Invoke([mountCount](int32_t, const std::string &, int32_t &fuseFd) {
            fuseFd = 99;
            mountCount->fetch_add(1);
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
            return 0;
        }));
    auto umountCount = std::make_shared<std::atomic<int32_t>>(0);
    ON_CALL(*mountMock_, UMountUdmfClipFuse(_, _))
        .WillByDefault(Invoke([umountCount](int32_t, const std::string &) {
            umountCount->fetch_add(1);
            return 0;
        }));

    std::atomic<int32_t> firstRet{ -1 };
    std::atomic<int32_t> secondRet{ -1 };
    auto first = std::thread([this, &firstRet]() { firstRet = fuse_->OnGetData(TEST_USER_ID); });
    constexpr int32_t mountStartedWaitMs = 2000;
    for (int32_t waited = 0; mountCount->load() == 0 && waited < mountStartedWaitMs;
         waited += 5) {
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    EXPECT_NE(mountCount->load(), 0);
    auto second = std::thread([this, &secondRet]() { secondRet = fuse_->OnGetData(TEST_USER_ID); });
    first.join();
    second.join();

    EXPECT_EQ(firstRet.load(), 0);
    EXPECT_EQ(secondRet.load(), 0);
    EXPECT_EQ(mountCount->load(), 1);
    EXPECT_EQ(umountCount->load(), 0);
    {
        std::lock_guard<std::mutex> lock(fuse_->mutex_);
        EXPECT_EQ(fuse_->fuseSessions_.count(TEST_USER_ID), 1u);
        EXPECT_TRUE(fuse_->fuseSessions_[TEST_USER_ID].initDone.load());
    }
    releaseFlag->store(true);
}

/**
 * @tc.name: OnGetData_InitFailed_001
 * @tc.desc: when the FUSE loop exits before the kernel INIT handshake, OnGetData
 *           must fail, tear the session down and unmount instead of committing a
 *           dead-at-birth session that would serve a stale mount
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, OnGetData_InitFailed_001, TestSize.Level1)
{
    EXPECT_CALL(*fuseMock_, fuse_session_new(_, _, _, _))
        .WillOnce(Return(reinterpret_cast<struct fuse_session *>(0x11)));
    EXPECT_CALL(*fuseMock_, fuse_loop_cfg_create())
        .WillOnce(Return(reinterpret_cast<struct fuse_loop_config *>(0x22)));
    EXPECT_CALL(*fuseMock_, fuse_session_loop_mt(_, _)).WillOnce(Return(0));
    EXPECT_CALL(*mountMock_, MountUdmfClipFuse(TEST_USER_ID, _, _))
        .WillOnce(DoAll(SetArgReferee<2>(99), Return(0)));
    auto umountCount = std::make_shared<std::atomic<int32_t>>(0);
    ON_CALL(*mountMock_, UMountUdmfClipFuse(_, _))
        .WillByDefault(Invoke([umountCount](int32_t, const std::string &) {
            umountCount->fetch_add(1);
            return 0;
        }));

    int32_t ret = fuse_->OnGetData(TEST_USER_ID);
    EXPECT_NE(ret, 0);
    EXPECT_EQ(umountCount->load(), 1);
    std::lock_guard<std::mutex> lock(fuse_->mutex_);
    EXPECT_EQ(fuse_->fuseSessions_.count(TEST_USER_ID), 0u);
}

/**
 * @tc.name: OnGetData_SessionDeadRemount_001
 * @tc.desc: a session whose loop died earlier must be stopped (single stale umount)
 *           and a fresh mount plus session created in the same OnGetData call
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, OnGetData_SessionDeadRemount_001, TestSize.Level1)
{
    void *userdata = nullptr;
    auto releaseFlag = std::make_shared<std::atomic<bool>>(false);
    ExpectLiveSessionLoop(&userdata, releaseFlag);
    auto mountCount = std::make_shared<std::atomic<int32_t>>(0);
    ON_CALL(*mountMock_, MountUdmfClipFuse(_, _, _))
        .WillByDefault(Invoke([mountCount](int32_t, const std::string &, int32_t &fuseFd) {
            fuseFd = 99;
            mountCount->fetch_add(1);
            return 0;
        }));
    auto umountCount = std::make_shared<std::atomic<int32_t>>(0);
    ON_CALL(*mountMock_, UMountUdmfClipFuse(_, _))
        .WillByDefault(Invoke([umountCount](int32_t, const std::string &) {
            umountCount->fetch_add(1);
            return 0;
        }));
    fuse_->fuseSessions_[TEST_USER_ID].running.store(false);
    fuse_->fuseSessions_[TEST_USER_ID].session = reinterpret_cast<struct fuse_session *>(0x33);
    fuse_->fuseSessions_[TEST_USER_ID].mountPath = fuse_->GetMountPath(TEST_USER_ID);

    int32_t ret = fuse_->OnGetData(TEST_USER_ID);
    EXPECT_EQ(ret, 0);
    EXPECT_EQ(mountCount->load(), 1);
    EXPECT_EQ(umountCount->load(), 1);
    {
        std::lock_guard<std::mutex> lock(fuse_->mutex_);
        EXPECT_EQ(fuse_->fuseSessions_.count(TEST_USER_ID), 1u);
        EXPECT_TRUE(fuse_->fuseSessions_[TEST_USER_ID].initDone.load());
    }
    releaseFlag->store(true);
}

/**
 * @tc.name: OnGetData_ConcurrentReuse_001
 * @tc.desc: multiple concurrent OnGetData with a live session must all return 0
 *           without touching the mount interfaces
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, OnGetData_ConcurrentReuse_001, TestSize.Level1)
{
    fuse_->authorizedPastePids_[TEST_USER_ID][TEST_PID] = static_cast<uid_t>(TEST_PID);
    fuse_->fuseSessions_[TEST_USER_ID].running.store(true);
    fuse_->fuseSessions_[TEST_USER_ID].initDone.store(true);
    auto mountCount = std::make_shared<std::atomic<int32_t>>(0);
    ON_CALL(*mountMock_, MountUdmfClipFuse(_, _, _))
        .WillByDefault(Invoke([mountCount](int32_t, const std::string &, int32_t &fuseFd) {
            fuseFd = 99;
            mountCount->fetch_add(1);
            return 0;
        }));
    auto umountCount = std::make_shared<std::atomic<int32_t>>(0);
    ON_CALL(*mountMock_, UMountUdmfClipFuse(_, _))
        .WillByDefault(Invoke([umountCount](int32_t, const std::string &) {
            umountCount->fetch_add(1);
            return 0;
        }));

    constexpr int32_t callerCount = 4;
    std::vector<int32_t> results(callerCount, -1);
    std::vector<std::thread> callers;
    for (int32_t i = 0; i < callerCount; ++i) {
        callers.emplace_back([this, i, &results]() { results[i] = fuse_->OnGetData(TEST_USER_ID); });
    }
    for (auto &caller : callers) {
        caller.join();
    }
    for (int32_t i = 0; i < callerCount; ++i) {
        EXPECT_EQ(results[i], 0);
    }
    EXPECT_EQ(mountCount->load(), 0);
    EXPECT_EQ(umountCount->load(), 0);
}

/**
 * @tc.name: StopSessionLoop_WaitsForConcurrentMount_001
 * @tc.desc: a stop request (OnRemoveData) arriving while another thread is mounting
 *           must wait for the mount to finish and then stop it, instead of leaving
 *           a live session behind or umounting a mount being established
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, StopSessionLoop_WaitsForConcurrentMount_001, TestSize.Level1)
{
    void *userdata = nullptr;
    auto releaseFlag = std::make_shared<std::atomic<bool>>(false);
    ExpectLiveSessionLoop(&userdata, releaseFlag);
    auto mountCount = std::make_shared<std::atomic<int32_t>>(0);
    ON_CALL(*mountMock_, MountUdmfClipFuse(_, _, _))
        .WillByDefault(Invoke([mountCount](int32_t, const std::string &, int32_t &fuseFd) {
            fuseFd = 99;
            mountCount->fetch_add(1);
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
            return 0;
        }));
    auto umountCount = std::make_shared<std::atomic<int32_t>>(0);
    ON_CALL(*mountMock_, UMountUdmfClipFuse(_, _))
        .WillByDefault(Invoke([umountCount](int32_t, const std::string &) {
            umountCount->fetch_add(1);
            return 0;
        }));

    std::atomic<int32_t> mountRet{ -1 };
    auto mounter = std::thread([this, &mountRet]() { mountRet = fuse_->OnGetData(TEST_USER_ID); });
    constexpr int32_t mountStartedWaitMs = 2000;
    for (int32_t waited = 0; mountCount->load() == 0 && waited < mountStartedWaitMs;
         waited += 5) {
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    EXPECT_NE(mountCount->load(), 0);
    auto stopper = std::thread([this]() { fuse_->OnRemoveData(TEST_USER_ID); });
    mounter.join();
    stopper.join();

    EXPECT_EQ(mountRet.load(), 0);
    EXPECT_EQ(mountCount->load(), 1);
    EXPECT_EQ(umountCount->load(), 1);
    std::lock_guard<std::mutex> lock(fuse_->mutex_);
    EXPECT_EQ(fuse_->fuseSessions_.count(TEST_USER_ID), 0u);
}

// ===== ReadHandler Zero-Size Branch =====

/**
 * @tc.name: ReadHandler_ZeroSize_001
 * @tc.desc: should return 0 immediately when requested read size is 0
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, ReadHandler_ZeroSize_001, TestSize.Level1)
{
    SetupAuthorizedContext(TEST_PID);
    auto *getter = new MockFuseGetter();
    fuse_->providers_[TEST_USER_ID] = getter;
    int fd = fuse_->nextFd_++;
    fuse_->fdMap_[fd] = {static_cast<pid_t>(TEST_PID), TEST_USER_ID, TEST_FILE_ID, 0, 0};
    struct fuse_file_info fi{};
    fi.fh = static_cast<uint64_t>(fd);
    char buf[16];
    int ret = PasteboardFuseManager::ReadHandler("/test", buf, 0, 0, &fi);
    EXPECT_EQ(ret, 0);
}

// ===== GetFileInfoLocked NotFound and NoUser Branch =====

/**
 * @tc.name: GetFileInfo_NoUser_001
 * @tc.desc: GetFileInfoLocked should return nullptr when userId has no file infos
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, GetFileInfo_NoUser_001, TestSize.Level1)
{
    std::lock_guard<std::mutex> lock(fuse_->mutex_);
    auto info = fuse_->GetFileInfoLocked(TEST_USER_ID, TEST_DATA_ID, TEST_RECORD_ID, TEST_FILE_NAME);
    EXPECT_EQ(info, nullptr);
}

// ===== New-Commit Branch Coverage: dataId/recordId existence validation =====

/**
 * @tc.name: ReaddirHandler_RecordIdDir_DataIdNotFound_001
 * @tc.desc: ReaddirHandler on /<dataId>/<recordId>/ should return -ENOENT when fileInfos exist
 *           but no entry matches the requested dataId (new validation branch added in latest commit)
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, ReaddirHandler_RecordIdDir_DataIdNotFound_001, TestSize.Level1)
{
    SetupAuthorizedContext(TEST_PID);
    std::vector<FuseNode> infos = {{TEST_FILE_ID, TEST_FILE_NAME, 0, 100, 0, TEST_RECORD_ID, {}}};
    fuse_->SetProvider(TEST_USER_ID, nullptr, TEST_DATA_ID, infos, TEST_PID);
    constexpr uint32_t absentDataId = 999;
    std::string path = "/" + std::to_string(absentDataId) + "/" + std::to_string(TEST_RECORD_ID);
    int ret = PasteboardFuseManager::ReaddirHandler(path.c_str(), nullptr,
        reinterpret_cast<void *>(&TestFiller), 0, nullptr, 0);
    EXPECT_EQ(ret, -ENOENT);
}

/**
 * @tc.name: ReaddirHandler_RecordIdDir_RecordIdNotFound_001
 * @tc.desc: ReaddirHandler on /<dataId>/<recordId> should return -ENOENT when fileInfos exist
 *           and dataId matches but recordId does not (new validation branch)
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, ReaddirHandler_RecordIdDir_RecordIdNotFound_001, TestSize.Level1)
{
    SetupAuthorizedContext(TEST_PID);
    std::vector<FuseNode> infos = {{TEST_FILE_ID, TEST_FILE_NAME, 0, 100, 0, TEST_RECORD_ID, {}}};
    fuse_->SetProvider(TEST_USER_ID, nullptr, TEST_DATA_ID, infos, TEST_PID);
    constexpr uint32_t absentRecordId = 888;
    std::string path = "/" + std::to_string(TEST_DATA_ID) + "/" + std::to_string(absentRecordId);
    int ret = PasteboardFuseManager::ReaddirHandler(path.c_str(), nullptr,
        reinterpret_cast<void *>(&TestFiller), 0, nullptr, 0);
    EXPECT_EQ(ret, -ENOENT);
}

/**
 * @tc.name: ReaddirHandler_DataIdDir_DataIdNotFound_001
 * @tc.desc: ReadDataIdDirLocked should return -ENOENT when fileInfos exist but no entry
 *           matches the requested dataId (new validation branch added in latest commit)
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, ReaddirHandler_DataIdDir_DataIdNotFound_001, TestSize.Level1)
{
    SetupAuthorizedContext(TEST_PID);
    std::vector<FuseNode> infos = {{TEST_FILE_ID, TEST_FILE_NAME, 0, 100, 0, TEST_RECORD_ID, {}}};
    fuse_->SetProvider(TEST_USER_ID, nullptr, TEST_DATA_ID, infos, TEST_PID);
    constexpr uint32_t absentDataId = 999;
    std::string path = "/" + std::to_string(absentDataId);
    int ret = PasteboardFuseManager::ReaddirHandler(path.c_str(), nullptr,
        reinterpret_cast<void *>(&TestFiller), 0, nullptr, 0);
    EXPECT_EQ(ret, -ENOENT);
}

/**
 * @tc.name: StatHandler_DataIdDir_DataIdNotFound_001
 * @tc.desc: StatHandler on /<dataId> should return -ENOENT when fileInfos exist but no entry
 *           matches the requested dataId (existing second-level validation, not previously covered)
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, StatHandler_DataIdDir_DataIdNotFound_001, TestSize.Level1)
{
    SetupAuthorizedContext(TEST_PID);
    std::vector<FuseNode> infos = {{TEST_FILE_ID, TEST_FILE_NAME, 0, 100, 0, TEST_RECORD_ID, {}}};
    fuse_->SetProvider(TEST_USER_ID, nullptr, TEST_DATA_ID, infos, TEST_PID);
    constexpr uint32_t absentDataId = 999;
    struct stat stbuf;
    std::string path = "/" + std::to_string(absentDataId);
    int ret = PasteboardFuseManager::StatHandler(path.c_str(), &stbuf, nullptr);
    EXPECT_EQ(ret, -ENOENT);
}

/**
 * @tc.name: StatHandler_RecordIdDir_RecordIdNotFound_001
 * @tc.desc: StatHandler on /<dataId>/<recordId>/ should return -ENOENT when fileInfos exist
 *           and dataId matches but recordId does not (existing second-level validation)
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, StatHandler_RecordIdDir_RecordIdNotFound_001, TestSize.Level1)
{
    SetupAuthorizedContext(TEST_PID);
    std::vector<FuseNode> infos = {{TEST_FILE_ID, TEST_FILE_NAME, 0, 100, 0, TEST_RECORD_ID, {}}};
    fuse_->SetProvider(TEST_USER_ID, nullptr, TEST_DATA_ID, infos, TEST_PID);
    constexpr uint32_t absentRecordId = 888;
    struct stat stbuf;
    std::string path = "/" + std::to_string(TEST_DATA_ID) + "/" + std::to_string(absentRecordId);
    int ret = PasteboardFuseManager::StatHandler(path.c_str(), &stbuf, nullptr);
    EXPECT_EQ(ret, -ENOENT);
}

// ===== Mount Lifecycle Serialization Branches (0f498631) =====

/**
 * @tc.name: OnGetData_InitTimeout_001
 * @tc.desc: OnGetData should return -ETIMEDOUT, tear the session down and unmount when the FUSE
 *           loop never completes the kernel INIT handshake within the wait window
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, OnGetData_InitTimeout_001, TestSize.Level1)
{
    EXPECT_CALL(*mountMock_, MountUdmfClipFuse(TEST_USER_ID, _, _))
        .WillOnce(DoAll(SetArgReferee<2>(99), Return(0)));
    EXPECT_CALL(*fuseMock_, fuse_session_new(_, _, _, _))
        .WillOnce(Return(reinterpret_cast<struct fuse_session *>(0x11)));
    EXPECT_CALL(*fuseMock_, fuse_loop_cfg_create())
        .WillOnce(Return(reinterpret_cast<struct fuse_loop_config *>(0x22)));
    EXPECT_CALL(*fuseMock_, fuse_session_loop_mt(_, _))
        .WillOnce(Invoke([](struct fuse_session *, struct fuse_loop_config *) {
            // Loop stays alive but never triggers InitHandler: wait_for must time out.
            std::this_thread::sleep_for(std::chrono::seconds(4));
            return 0;
        }));
    auto umountCount = std::make_shared<std::atomic<int32_t>>(0);
    ON_CALL(*mountMock_, UMountUdmfClipFuse(_, _))
        .WillByDefault(Invoke([umountCount](int32_t, const std::string &) {
            umountCount->fetch_add(1);
            return 0;
        }));

    int32_t ret = fuse_->OnGetData(TEST_USER_ID);
    EXPECT_EQ(ret, -ETIMEDOUT);
    EXPECT_EQ(umountCount->load(), 1);
    std::lock_guard<std::mutex> lock(fuse_->mutex_);
    EXPECT_EQ(fuse_->fuseSessions_.count(TEST_USER_ID), 0u);
}

/**
 * @tc.name: StartSessionLoop_NoSession_001
 * @tc.desc: StartSessionLoop should return -1 immediately when no session exists for the userId
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, StartSessionLoop_NoSession_001, TestSize.Level1)
{
    EXPECT_EQ(fuse_->StartSessionLoop(TEST_USER_ID), -1);
}

/**
 * @tc.name: CreateFuseSession_CustomIoFail_001
 * @tc.desc: CreateFuseSessionLocked should destroy the session, umount and erase the entry when
 *           fuse_session_custom_io fails
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, CreateFuseSession_CustomIoFail_001, TestSize.Level1)
{
    EXPECT_CALL(*fuseMock_, fuse_session_new(_, _, _, _))
        .WillOnce(Return(reinterpret_cast<struct fuse_session *>(0x11)));
    EXPECT_CALL(*fuseMock_, fuse_session_custom_io(_, _, _, _)).WillOnce(Return(-1));
    EXPECT_CALL(*fuseMock_, fuse_session_destroy(_)).Times(1);
    EXPECT_CALL(*mountMock_, UMountUdmfClipFuse(TEST_USER_ID, _)).WillOnce(Return(0));
    int32_t ret = fuse_->CreateFuseSessionLocked(TEST_USER_ID, fuse_->GetMountPath(TEST_USER_ID), 99);
    EXPECT_EQ(ret, -1);
    std::lock_guard<std::mutex> lock(fuse_->mutex_);
    EXPECT_EQ(fuse_->fuseSessions_.count(TEST_USER_ID), 0u);
}

/**
 * @tc.name: CreateFuseSession_EventfdFail_001
 * @tc.desc: CreateFuseSessionLocked should umount and erase the entry when creating the wake fd
 *           fails, so no half-created session is committed
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, CreateFuseSession_EventfdFail_001, TestSize.Level1)
{
    SetFuseEventfdFailCount(1);
    EXPECT_CALL(*mountMock_, MountUdmfClipFuse(TEST_USER_ID, _, _))
        .WillOnce(DoAll(SetArgReferee<2>(99), Return(0)));
    EXPECT_CALL(*mountMock_, UMountUdmfClipFuse(TEST_USER_ID, _)).WillOnce(Return(0));
    EXPECT_CALL(*fuseMock_, fuse_session_new(_, _, _, _)).Times(0);
    int32_t ret = fuse_->OnGetData(TEST_USER_ID);
    EXPECT_EQ(ret, -1);
    std::lock_guard<std::mutex> lock(fuse_->mutex_);
    EXPECT_EQ(fuse_->fuseSessions_.count(TEST_USER_ID), 0u);
}

/**
 * @tc.name: CreateFuseSession_SuccessFields_001
 * @tc.desc: CreateFuseSessionLocked should fill every lowlevel op, register the root inode and
 *           store the mount state on success
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, CreateFuseSession_SuccessFields_001, TestSize.Level1)
{
    struct fuse_lowlevel_ops capturedOps = {};
    EXPECT_CALL(*fuseMock_, fuse_session_new(_, _, _, _))
        .WillOnce(Invoke([&capturedOps](struct fuse_args *, const struct fuse_lowlevel_ops *ops, size_t,
            void *) {
            capturedOps = *ops;
            return reinterpret_cast<struct fuse_session *>(0x11);
        }));
    EXPECT_CALL(*fuseMock_, fuse_session_exit(_)).Times(1);
    EXPECT_CALL(*fuseMock_, fuse_session_destroy(_)).Times(1);
    int32_t ret = fuse_->CreateFuseSessionLocked(TEST_USER_ID, "", 99);
    EXPECT_EQ(ret, 0);
    EXPECT_NE(capturedOps.lookup, nullptr);
    EXPECT_NE(capturedOps.forget, nullptr);
    EXPECT_NE(capturedOps.getattr, nullptr);
    EXPECT_NE(capturedOps.opendir, nullptr);
    EXPECT_NE(capturedOps.readdir, nullptr);
    EXPECT_NE(capturedOps.releasedir, nullptr);
    EXPECT_NE(capturedOps.open, nullptr);
    EXPECT_NE(capturedOps.read, nullptr);
    EXPECT_NE(capturedOps.release, nullptr);
    EXPECT_NE(capturedOps.init, nullptr);
    {
        std::lock_guard<std::mutex> lock(fuse_->mutex_);
        auto it = fuse_->fuseSessions_.find(TEST_USER_ID);
        ASSERT_NE(it, fuse_->fuseSessions_.end());
        EXPECT_GE(it->second.wakeFd, 0);
        EXPECT_EQ(it->second.session, reinterpret_cast<struct fuse_session *>(0x11));
        EXPECT_EQ(it->second.mountPath, "");
        EXPECT_EQ(it->second.fuseFd, 99);
        EXPECT_TRUE(it->second.running.load());
        EXPECT_EQ(it->second.inodePaths.size(), 1u);
        EXPECT_EQ(it->second.pathInodes.size(), 1u);
        EXPECT_EQ(it->second.nextInode, 2u);
    }
    // mountPath is empty: teardown must not touch the umount interface.
    EXPECT_CALL(*mountMock_, UMountUdmfClipFuse(_, _)).Times(0);
    fuse_->StopSessionLoopLocked(TEST_USER_ID);
}

/**
 * @tc.name: LoopMain_EarlyExitBranches_001
 * @tc.desc: LoopMain should exit without side effects when the session entry is missing, and mark
 *           the session dead when the fuse_session is null or the loop config cannot be created
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, LoopMain_EarlyExitBranches_001, TestSize.Level1)
{
    // Missing session entry: no-op.
    fuse_->LoopMain(TEST_USER_ID);
    EXPECT_EQ(fuse_->fuseSessions_.count(TEST_USER_ID), 0u);

    // Null fuse session: MarkSessionDead.
    fuse_->fuseSessions_[TEST_USER_ID].running.store(true);
    fuse_->fuseSessions_[TEST_USER_ID].session = nullptr;
    fuse_->LoopMain(TEST_USER_ID);
    EXPECT_FALSE(fuse_->fuseSessions_[TEST_USER_ID].running.load());

    // fuse_loop_cfg_create failure: MarkSessionDead.
    fuse_->fuseSessions_[TEST_USER_ID].running.store(true);
    fuse_->fuseSessions_[TEST_USER_ID].session = reinterpret_cast<struct fuse_session *>(0x11);
    EXPECT_CALL(*fuseMock_, fuse_loop_cfg_create()).WillOnce(Return(nullptr));
    fuse_->LoopMain(TEST_USER_ID);
    EXPECT_FALSE(fuse_->fuseSessions_[TEST_USER_ID].running.load());
}

/**
 * @tc.name: MarkSessionState_NoMatchingUser_001
 * @tc.desc: MarkInitDone and MarkSessionDead should be no-ops when the userId has no session entry
 *           and update the state when it does
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, MarkSessionState_NoMatchingUser_001, TestSize.Level1)
{
    fuse_->fuseSessions_[TEST_USER_ID].initDone.store(false);
    fuse_->fuseSessions_[TEST_USER_ID].running.store(true);
    fuse_->MarkInitDone(OTHER_USER_ID);
    EXPECT_FALSE(fuse_->fuseSessions_[TEST_USER_ID].initDone.load());
    fuse_->MarkSessionDead(OTHER_USER_ID);
    EXPECT_TRUE(fuse_->fuseSessions_[TEST_USER_ID].running.load());
    fuse_->MarkInitDone(TEST_USER_ID);
    EXPECT_TRUE(fuse_->fuseSessions_[TEST_USER_ID].initDone.load());
    fuse_->MarkSessionDead(TEST_USER_ID);
    EXPECT_FALSE(fuse_->fuseSessions_[TEST_USER_ID].running.load());
}

/**
 * @tc.name: InitHandler_NullArgs_001
 * @tc.desc: InitHandler should keep max_read in sync with MAX_READ_SIZE and skip MarkInitDone when
 *           conn is null or the session context/manager is missing
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, InitHandler_NullArgs_001, TestSize.Level1)
{
    fuse_->fuseSessions_[TEST_USER_ID].initDone.store(false);
    // null conn: early return before touching userdata.
    fuse_->InitHandler(&sessionCtx_, nullptr);
    EXPECT_FALSE(fuse_->fuseSessions_[TEST_USER_ID].initDone.load());
    // null userdata: max_read is still aligned, no init done.
    struct fuse_conn_info conn = {};
    fuse_->InitHandler(nullptr, &conn);
    EXPECT_EQ(conn.max_read, MAX_READ_SIZE);
    EXPECT_FALSE(fuse_->fuseSessions_[TEST_USER_ID].initDone.load());
    // session context with null manager: no init done.
    PasteboardFuseManager::SessionContext nullMgrCtx = { nullptr, TEST_USER_ID, -1 };
    fuse_->InitHandler(&nullMgrCtx, &conn);
    EXPECT_FALSE(fuse_->fuseSessions_[TEST_USER_ID].initDone.load());
    // valid context: init done.
    fuse_->InitHandler(&sessionCtx_, &conn);
    EXPECT_TRUE(fuse_->fuseSessions_[TEST_USER_ID].initDone.load());
}

/**
 * @tc.name: StopSessionLoop_NullSessionEntry_001
 * @tc.desc: StopSessionLoop should skip fuse_session_exit/destroy for a null session, close the
 *           wake fd and only umount when a mount path is recorded
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, StopSessionLoop_NullSessionEntry_001, TestSize.Level1)
{
    // session with a mount path: umount happens.
    fuse_->fuseSessions_[TEST_USER_ID].session = nullptr;
    fuse_->fuseSessions_[TEST_USER_ID].wakeFd = eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK);
    fuse_->fuseSessions_[TEST_USER_ID].mountPath = fuse_->GetMountPath(TEST_USER_ID);
    EXPECT_CALL(*fuseMock_, fuse_session_exit(_)).Times(0);
    EXPECT_CALL(*fuseMock_, fuse_session_destroy(_)).Times(0);
    EXPECT_CALL(*mountMock_, UMountUdmfClipFuse(TEST_USER_ID, _)).WillOnce(Return(0));
    fuse_->StopSessionLoop(TEST_USER_ID);
    EXPECT_EQ(fuse_->fuseSessions_.count(TEST_USER_ID), 0u);

    // session without a mount path: no umount.
    fuse_->fuseSessions_[OTHER_USER_ID].session = nullptr;
    fuse_->fuseSessions_[OTHER_USER_ID].wakeFd = eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK);
    fuse_->fuseSessions_[OTHER_USER_ID].mountPath = "";
    EXPECT_CALL(*mountMock_, UMountUdmfClipFuse(_, _)).Times(0);
    fuse_->StopSessionLoop(OTHER_USER_ID);
    EXPECT_EQ(fuse_->fuseSessions_.count(OTHER_USER_ID), 0u);
}

/**
 * @tc.name: Destructor_StopsAllSessions_001
 * @tc.desc: the destructor should stop every remaining session for all users
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, Destructor_StopsAllSessions_001, TestSize.Level1)
{
    auto *manager = new PasteboardFuseManager();
    struct fuse_session *sessions[] = { reinterpret_cast<struct fuse_session *>(0x31),
        reinterpret_cast<struct fuse_session *>(0x32) };
    int32_t userIds[] = { TEST_USER_ID, OTHER_USER_ID };
    for (size_t i = 0; i < sizeof(userIds) / sizeof(userIds[0]); ++i) {
        auto &sess = manager->fuseSessions_[userIds[i]];
        sess.session = sessions[i];
        sess.mountPath = manager->GetMountPath(userIds[i]);
        sess.running.store(true);
    }
    EXPECT_CALL(*fuseMock_, fuse_session_exit(_)).Times(2);
    EXPECT_CALL(*fuseMock_, fuse_session_destroy(_)).Times(2);
    EXPECT_CALL(*mountMock_, UMountUdmfClipFuse(_, _)).Times(2).WillRepeatedly(Return(0));
    delete manager;
    SUCCEED();
}

// ===== Custom IO (ReadFuseFd / WriteFuseFd) Branches =====

/**
 * @tc.name: ReadFuseFd_InvalidContext_001
 * @tc.desc: ReadFuseFd should return -1 with errno EINVAL when userdata is null or the manager is null
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, ReadFuseFd_InvalidContext_001, TestSize.Level1)
{
    char buf[16] = { 0 };
    errno = 0;
    EXPECT_EQ(PasteboardFuseManager::ReadFuseFd(0, buf, sizeof(buf), nullptr), -1);
    EXPECT_EQ(errno, EINVAL);
    PasteboardFuseManager::SessionContext nullMgrCtx = { nullptr, TEST_USER_ID, -1 };
    errno = 0;
    EXPECT_EQ(PasteboardFuseManager::ReadFuseFd(0, buf, sizeof(buf), &nullMgrCtx), -1);
    EXPECT_EQ(errno, EINVAL);
}

/**
 * @tc.name: ReadFuseFd_WakeSignal_001
 * @tc.desc: ReadFuseFd should return -1 with errno EINTR when the wake fd is signalled so the
 *           session loop can stop promptly
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, ReadFuseFd_WakeSignal_001, TestSize.Level1)
{
    int wakeFd = eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK);
    ASSERT_GE(wakeFd, 0);
    uint64_t value = 1;
    ASSERT_EQ(write(wakeFd, &value, sizeof(value)), static_cast<ssize_t>(sizeof(value)));
    int fds[2] = { -1, -1 };
    ASSERT_EQ(pipe(fds), 0);
    PasteboardFuseManager::SessionContext ctx = { fuse_, TEST_USER_ID, wakeFd };
    char buf[16] = { 0 };
    errno = 0;
    EXPECT_EQ(PasteboardFuseManager::ReadFuseFd(fds[0], buf, sizeof(buf), &ctx), -1);
    EXPECT_EQ(errno, EINTR);
    close(fds[0]);
    close(fds[1]);
    close(wakeFd);
}

/**
 * @tc.name: ReadFuseFd_InvalidFdEvent_001
 * @tc.desc: ReadFuseFd should return -1 with errno EIO when poll reports an invalid event on the
 *           fuse fd (POLLNVAL without POLLIN)
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, ReadFuseFd_InvalidFdEvent_001, TestSize.Level1)
{
    int closedFd = eventfd(0, EFD_CLOEXEC);
    ASSERT_GE(closedFd, 0);
    close(closedFd);
    PasteboardFuseManager::SessionContext ctx = { fuse_, TEST_USER_ID, -1 };
    char buf[16] = { 0 };
    errno = 0;
    EXPECT_EQ(PasteboardFuseManager::ReadFuseFd(closedFd, buf, sizeof(buf), &ctx), -1);
    EXPECT_EQ(errno, EIO);
}

/**
 * @tc.name: ReadFuseFd_EmptyRead_001
 * @tc.desc: ReadFuseFd should return -1 with errno EIO when the fuse fd read hits EOF so the
 *           libfuse worker exits instead of spinning on a zero read
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, ReadFuseFd_EmptyRead_001, TestSize.Level1)
{
    int sv[2] = { -1, -1 };
    ASSERT_EQ(socketpair(AF_UNIX, SOCK_STREAM, 0, sv), 0);
    close(sv[1]);
    PasteboardFuseManager::SessionContext ctx = { fuse_, TEST_USER_ID, -1 };
    char buf[16] = { 0 };
    errno = 0;
    EXPECT_EQ(PasteboardFuseManager::ReadFuseFd(sv[0], buf, sizeof(buf), &ctx), -1);
    EXPECT_EQ(errno, EIO);
    close(sv[0]);
}

/**
 * @tc.name: ReadFuseFd_Success_001
 * @tc.desc: ReadFuseFd should poll the fuse fd and return the bytes read into the buffer
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, ReadFuseFd_Success_001, TestSize.Level1)
{
    int fds[2] = { -1, -1 };
    ASSERT_EQ(pipe(fds), 0);
    const size_t dataLen = strlen("hello");
    ASSERT_EQ(write(fds[1], "hello", dataLen), static_cast<ssize_t>(dataLen));
    PasteboardFuseManager::SessionContext ctx = { fuse_, TEST_USER_ID, -1 };
    char buf[16] = { 0 };
    EXPECT_EQ(PasteboardFuseManager::ReadFuseFd(fds[0], buf, sizeof(buf), &ctx),
        static_cast<ssize_t>(dataLen));
    EXPECT_EQ(memcmp(buf, "hello", dataLen), 0);
    close(fds[0]);
    close(fds[1]);
}

/**
 * @tc.name: WriteFuseFd_001
 * @tc.desc: WriteFuseFd should write the iovec to the fd and return -1 for an invalid fd
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, WriteFuseFd_001, TestSize.Level1)
{
    int fds[2] = { -1, -1 };
    ASSERT_EQ(pipe(fds), 0);
    struct iovec iov = {};
    iov.iov_base = const_cast<char *>("hello");
    iov.iov_len = strlen("hello");
    EXPECT_EQ(PasteboardFuseManager::WriteFuseFd(fds[1], &iov, 1, nullptr),
        static_cast<ssize_t>(strlen("hello")));
    char buf[16] = { 0 };
    EXPECT_EQ(read(fds[0], buf, sizeof(buf)), static_cast<ssize_t>(strlen("hello")));
    EXPECT_STREQ(buf, "hello");
    EXPECT_EQ(PasteboardFuseManager::WriteFuseFd(-1, &iov, 1, nullptr), -1);
    close(fds[0]);
    close(fds[1]);
}

// ===== Authorization and Handler Context Branches =====

/**
 * @tc.name: CheckAuthorizationLocked_UidMismatch_001
 * @tc.desc: CheckAuthorizationLocked should return false when uids are registered but the caller
 *           uid is not among them
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, CheckAuthorizationLocked_UidMismatch_001, TestSize.Level1)
{
    fuse_->authorizedPasteUids_[TEST_USER_ID].insert(static_cast<uid_t>(TEST_PID));
    EXPECT_TRUE(fuse_->CheckAuthorizationLocked(TEST_USER_ID, static_cast<uid_t>(TEST_PID)));
    EXPECT_FALSE(fuse_->CheckAuthorizationLocked(TEST_USER_ID, static_cast<uid_t>(UNAUTHORIZED_PID)));
    EXPECT_FALSE(fuse_->CheckAuthorizationLocked(OTHER_USER_ID, static_cast<uid_t>(TEST_PID)));
}

/**
 * @tc.name: CheckAuthorization_NullFuseContext_001
 * @tc.desc: CheckAuthorization should return false when fuse_get_context returns nullptr
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, CheckAuthorization_NullFuseContext_001, TestSize.Level1)
{
    EXPECT_CALL(*fuseMock_, fuse_get_context()).WillRepeatedly(Return(nullptr));
    EXPECT_FALSE(fuse_->CheckAuthorization(TEST_USER_ID));
}

/**
 * @tc.name: BuildHandlerContext_NullPrivateData_001
 * @tc.desc: handlers should fail with -EACCES when the fuse context carries no private_data
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, BuildHandlerContext_NullPrivateData_001, TestSize.Level1)
{
    fuseMock_->mockContext_.pid = TEST_PID;
    fuseMock_->mockContext_.uid = static_cast<uid_t>(TEST_PID);
    fuseMock_->mockContext_.private_data = nullptr;
    EXPECT_CALL(*fuseMock_, fuse_get_context()).WillRepeatedly(Return(&fuseMock_->mockContext_));
    struct stat stbuf = {};
    EXPECT_EQ(PasteboardFuseManager::StatHandler("/", &stbuf, nullptr), -EACCES);
}

/**
 * @tc.name: StatByPath_NullStbuf_001
 * @tc.desc: the stat paths should return -EACCES when stbuf is null
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, StatByPath_NullStbuf_001, TestSize.Level1)
{
    SetupAuthorizedContext(TEST_PID);
    EXPECT_EQ(PasteboardFuseManager::StatHandler("/", nullptr, nullptr), -EACCES);
    PasteboardFuseManager::HandlerContext ctx = { fuse_, TEST_USER_ID, TEST_PID,
        static_cast<uid_t>(TEST_PID) };
    EXPECT_EQ(fuse_->StatLocked(ctx, "/", nullptr), -EACCES);
}

/**
 * @tc.name: LegacyHandlers_NullPath_001
 * @tc.desc: legacy handlers should treat a null path as empty and report -ENOENT for stat/open
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, LegacyHandlers_NullPath_001, TestSize.Level1)
{
    SetupAuthorizedContext(TEST_PID);
    struct stat stbuf = {};
    EXPECT_EQ(PasteboardFuseManager::StatHandler(nullptr, &stbuf, nullptr), -ENOENT);
    struct fuse_file_info fi = {};
    EXPECT_EQ(PasteboardFuseManager::OpenHandler(nullptr, &fi), -ENOENT);
}

// ===== ParsePath Segment Boundary Branches =====

/**
 * @tc.name: ParsePath_InvalidForms_001
 * @tc.desc: ParsePath returns PATH_INVALID for trailing-slash dir forms, empty segments and an
 *           empty file name
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, ParsePath_InvalidForms_001, TestSize.Level1)
{
    uint32_t dataId = 0;
    uint32_t recordId = 0;
    std::string fileName;
    EXPECT_EQ(PasteboardFuseManager::ParsePath("/123/", dataId, recordId, fileName),
        PasteboardFuseManager::PATH_INVALID);
    EXPECT_EQ(PasteboardFuseManager::ParsePath("/123/456/", dataId, recordId, fileName),
        PasteboardFuseManager::PATH_INVALID);
    EXPECT_EQ(PasteboardFuseManager::ParsePath("/123//file", dataId, recordId, fileName),
        PasteboardFuseManager::PATH_INVALID);
    EXPECT_EQ(PasteboardFuseManager::ParsePath("", dataId, recordId, fileName),
        PasteboardFuseManager::PATH_INVALID);
}

/**
 * @tc.name: ParsePath_NumericBoundary_001
 * @tc.desc: ParseNumericSegment accepts UINT32_MAX and rejects segments that overflow uint32_t
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, ParsePath_NumericBoundary_001, TestSize.Level1)
{
    uint32_t dataId = 0;
    uint32_t recordId = 0;
    std::string fileName;
    EXPECT_EQ(PasteboardFuseManager::ParsePath("/4294967295", dataId, recordId, fileName),
        PasteboardFuseManager::PATH_DATA_DIR);
    EXPECT_EQ(dataId, 4294967295u);
    EXPECT_EQ(PasteboardFuseManager::ParsePath("/4294967296", dataId, recordId, fileName),
        PasteboardFuseManager::PATH_INVALID);
    EXPECT_EQ(PasteboardFuseManager::ParsePath("/1/4294967295/file.txt", dataId, recordId, fileName),
        PasteboardFuseManager::PATH_FILE);
    EXPECT_EQ(recordId, 4294967295u);
    EXPECT_EQ(PasteboardFuseManager::ParsePath("/1/4294967296", dataId, recordId, fileName),
        PasteboardFuseManager::PATH_INVALID);
}

// ===== FindNodeByPath Tree Lookup Branches =====

/**
 * @tc.name: StatHandler_FileLookupMiss_001
 * @tc.desc: stat on a file path should return -ENOENT when the recordId does not match, the name
 *           does not match, or the node does not exist
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, StatHandler_FileLookupMiss_001, TestSize.Level1)
{
    SetupAuthorizedContext(TEST_PID);
    std::vector<FuseNode> infos = { { TEST_FILE_ID, TEST_FILE_NAME, 0, 1024, 5000, TEST_RECORD_ID, {} } };
    fuse_->SetProvider(TEST_USER_ID, nullptr, TEST_DATA_ID, infos, TEST_PID);
    struct stat stbuf = {};
    std::string base = "/" + std::to_string(TEST_DATA_ID) + "/" + std::to_string(TEST_RECORD_ID);
    std::string wrongRecord = "/" + std::to_string(TEST_DATA_ID) + "/888/" + TEST_FILE_NAME;
    // recordId mismatch: FindNodeByPath skips the root and finds nothing.
    EXPECT_EQ(PasteboardFuseManager::StatHandler(wrongRecord.c_str(), &stbuf, nullptr), -ENOENT);
    // name mismatch: the record matches but the name differs and is not a child prefix.
    EXPECT_EQ(PasteboardFuseManager::StatHandler((base + "/other.txt").c_str(), &stbuf, nullptr), -ENOENT);
    // missing file under a matching record.
    EXPECT_EQ(PasteboardFuseManager::StatHandler((base + "/missing.txt").c_str(), &stbuf, nullptr),
        -ENOENT);
}

/**
 * @tc.name: StatHandler_NestedTree_001
 * @tc.desc: stat should resolve nested paths below a directory root via prefix matching and the
 *           FuseNode FindByPath traversal
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, StatHandler_NestedTree_001, TestSize.Level1)
{
    SetupAuthorizedContext(TEST_PID);
    std::vector<FuseNode> infos = {
        { "dir_001", "mydir", 1, -1, 0, TEST_RECORD_ID,
            { { "child_001", "inner.txt", 0, 55, 9000, 0, {} },
              { "child_002", "inner", 1, -1, 0, 0,
                  { { "deep_001", "deep.txt", 0, 77, 0, 0, {} } } } } }
    };
    fuse_->SetProvider(TEST_USER_ID, nullptr, TEST_DATA_ID, infos, TEST_PID);
    struct stat stbuf = {};
    std::string base = "/" + std::to_string(TEST_DATA_ID) + "/" + std::to_string(TEST_RECORD_ID);
    // the directory root itself.
    EXPECT_EQ(PasteboardFuseManager::StatHandler((base + "/mydir").c_str(), &stbuf, nullptr), 0);
    EXPECT_TRUE(stbuf.st_mode & S_IFDIR);
    // nested file: root name prefix match plus FindByPath("inner.txt").
    EXPECT_EQ(PasteboardFuseManager::StatHandler((base + "/mydir/inner.txt").c_str(), &stbuf, nullptr), 0);
    EXPECT_TRUE(stbuf.st_mode & S_IFREG);
    EXPECT_EQ(stbuf.st_size, 55);
    EXPECT_EQ(stbuf.st_mtime, 9);
    // two-segment traversal: FindByPath("inner/deep.txt").
    EXPECT_EQ(PasteboardFuseManager::StatHandler((base + "/mydir/inner/deep.txt").c_str(), &stbuf, nullptr), 0);
    EXPECT_EQ(stbuf.st_size, 77);
    // missing child inside the tree.
    EXPECT_EQ(PasteboardFuseManager::StatHandler((base + "/mydir/missing.txt").c_str(), &stbuf, nullptr),
        -ENOENT);
}

/**
 * @tc.name: OpenHandler_FileLookupMiss_001
 * @tc.desc: open on a file path should return -EISDIR for a directory node, -ENOENT for a missing
 *           node and -ENOENT for a dataId directory that does not match the current data
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, OpenHandler_FileLookupMiss_001, TestSize.Level1)
{
    SetupAuthorizedContext(TEST_PID);
    std::vector<FuseNode> infos = {
        { "dir_001", "mydir", 1, -1, 0, TEST_RECORD_ID, {} },
        { TEST_FILE_ID, TEST_FILE_NAME, 0, 1024, 0, TEST_RECORD_ID, {} }
    };
    fuse_->SetProvider(TEST_USER_ID, nullptr, TEST_DATA_ID, infos, TEST_PID);
    struct fuse_file_info fi = {};
    std::string base = "/" + std::to_string(TEST_DATA_ID) + "/" + std::to_string(TEST_RECORD_ID);
    // directory node under the record: GetFileInfoLocked returns null, node is a dir.
    EXPECT_EQ(PasteboardFuseManager::OpenHandler((base + "/mydir").c_str(), &fi), -EISDIR);
    // missing node.
    EXPECT_EQ(PasteboardFuseManager::OpenHandler((base + "/missing.txt").c_str(), &fi), -ENOENT);
    // dataId directory whose dataId does not match: not -EISDIR but -ENOENT.
    EXPECT_EQ(PasteboardFuseManager::OpenHandler("/999", &fi), -ENOENT);
}

/**
 * @tc.name: StatHandler_MtimeField_001
 * @tc.desc: FillFileStat should expose modifyTime in seconds and the link count for files and
 *           directories
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, StatHandler_MtimeField_001, TestSize.Level1)
{
    SetupAuthorizedContext(TEST_PID);
    std::vector<FuseNode> infos = { { TEST_FILE_ID, TEST_FILE_NAME, 0, 1024, 5000, TEST_RECORD_ID, {} } };
    fuse_->SetProvider(TEST_USER_ID, nullptr, TEST_DATA_ID, infos, TEST_PID);
    struct stat stbuf = {};
    std::string path = "/" + std::to_string(TEST_DATA_ID) + "/" + std::to_string(TEST_RECORD_ID) +
        "/" + TEST_FILE_NAME;
    EXPECT_EQ(PasteboardFuseManager::StatHandler(path.c_str(), &stbuf, nullptr), 0);
    EXPECT_EQ(stbuf.st_mtime, 5);
    EXPECT_EQ(stbuf.st_nlink, 1u);
    // directory stat.
    std::vector<FuseNode> dirInfos = { { "", "mydir", 1, -1, 3000, TEST_RECORD_ID, {} } };
    fuse_->SetProvider(TEST_USER_ID, nullptr, TEST_DATA_ID, dirInfos, TEST_PID);
    struct stat dirStbuf = {};
    std::string dirPath = "/" + std::to_string(TEST_DATA_ID) + "/" + std::to_string(TEST_RECORD_ID) +
        "/mydir";
    EXPECT_EQ(PasteboardFuseManager::StatHandler(dirPath.c_str(), &dirStbuf, nullptr), 0);
    EXPECT_EQ(dirStbuf.st_mtime, 3);
    EXPECT_EQ(dirStbuf.st_nlink, 2u);
}

/**
 * @tc.name: StatHandler_RecordDirNoNodes_001
 * @tc.desc: stat on a record directory should return -ENOENT when the dataId matches but no root
 *           nodes exist for the user
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, StatHandler_RecordDirNoNodes_001, TestSize.Level1)
{
    SetupAuthorizedContext(TEST_PID);
    fuse_->SetProvider(TEST_USER_ID, nullptr, TEST_DATA_ID, {}, TEST_PID);
    fuse_->rootNodes_.erase(TEST_USER_ID);
    struct stat stbuf = {};
    std::string path = "/" + std::to_string(TEST_DATA_ID) + "/" + std::to_string(TEST_RECORD_ID);
    EXPECT_EQ(PasteboardFuseManager::StatHandler(path.c_str(), &stbuf, nullptr), -ENOENT);
}

/**
 * @tc.name: ReaddirHandler_TreeDir_001
 * @tc.desc: readdir should list the children of a directory node, return -ENOTDIR for a file node
 *           and -ENOENT for a missing node
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, ReaddirHandler_TreeDir_001, TestSize.Level1)
{
    SetupAuthorizedContext(TEST_PID);
    std::vector<FuseNode> infos = {
        { "dir_001", "mydir", 1, -1, 0, TEST_RECORD_ID,
            { { "child_001", "inner.txt", 0, 55, 0, 0, {} },
              { "child_002", "sub", 1, -1, 0, 0, {} } } },
        { TEST_FILE_ID, TEST_FILE_NAME, 0, 1024, 0, TEST_RECORD_ID, {} }
    };
    fuse_->SetProvider(TEST_USER_ID, nullptr, TEST_DATA_ID, infos, TEST_PID);
    std::string base = "/" + std::to_string(TEST_DATA_ID) + "/" + std::to_string(TEST_RECORD_ID);
    g_testFillerCount = 0;
    EXPECT_EQ(PasteboardFuseManager::ReaddirHandler((base + "/mydir").c_str(), nullptr,
        reinterpret_cast<void *>(&CountingFiller), 0, nullptr, 0), 0);
    EXPECT_EQ(g_testFillerCount, 4); // ".", "..", "inner.txt", "sub"
    g_testFillerCount = 0;
    EXPECT_EQ(PasteboardFuseManager::ReaddirHandler((base + "/" + TEST_FILE_NAME).c_str(), nullptr,
        reinterpret_cast<void *>(&CountingFiller), 0, nullptr, 0), -ENOTDIR);
    EXPECT_EQ(g_testFillerCount, 0);
    g_testFillerCount = 0;
    EXPECT_EQ(PasteboardFuseManager::ReaddirHandler((base + "/missing").c_str(), nullptr,
        reinterpret_cast<void *>(&CountingFiller), 0, nullptr, 0), -ENOENT);
    EXPECT_EQ(g_testFillerCount, 0);
}

/**
 * @tc.name: ReaddirHandler_MultiRootSameRecord_001
 * @tc.desc: readdir on a record directory should list every root node that belongs to the record
 *           and skip roots of other records
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, ReaddirHandler_MultiRootSameRecord_001, TestSize.Level1)
{
    SetupAuthorizedContext(TEST_PID);
    std::vector<FuseNode> infos = {
        { "file_a", "a.txt", 0, 100, 0, TEST_RECORD_ID, {} },
        { "file_b", "b.txt", 0, 200, 0, TEST_RECORD_ID, {} },
        { "file_c", "c.txt", 0, 300, 0, TEST_RECORD_ID + 1, {} }
    };
    fuse_->SetProvider(TEST_USER_ID, nullptr, TEST_DATA_ID, infos, TEST_PID);
    g_testFillerCount = 0;
    std::string path = "/" + std::to_string(TEST_DATA_ID) + "/" + std::to_string(TEST_RECORD_ID);
    EXPECT_EQ(PasteboardFuseManager::ReaddirHandler(path.c_str(), nullptr,
        reinterpret_cast<void *>(&CountingFiller), 0, nullptr, 0), 0);
    EXPECT_EQ(g_testFillerCount, 4); // ".", "..", "a.txt", "b.txt"
}

/**
 * @tc.name: ReaddirHandler_DirVariants_001
 * @tc.desc: readdir on "/" without data, on a data dir without root nodes and with a null filler
 *           should succeed without unexpected entries
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, ReaddirHandler_DirVariants_001, TestSize.Level1)
{
    SetupAuthorizedContext(TEST_PID);
    // root without any data: only "." and "..".
    g_testFillerCount = 0;
    EXPECT_EQ(PasteboardFuseManager::ReaddirHandler("/", nullptr,
        reinterpret_cast<void *>(&CountingFiller), 0, nullptr, 0), 0);
    EXPECT_EQ(g_testFillerCount, 2);
    // data dir whose dataId matches but has an empty root node list.
    fuse_->SetProvider(TEST_USER_ID, nullptr, TEST_DATA_ID, {}, TEST_PID);
    std::string dataPath = "/" + std::to_string(TEST_DATA_ID);
    g_testFillerCount = 0;
    EXPECT_EQ(PasteboardFuseManager::ReaddirHandler(dataPath.c_str(), nullptr,
        reinterpret_cast<void *>(&CountingFiller), 0, nullptr, 0), 0);
    EXPECT_EQ(g_testFillerCount, 2);
    // rootNodes_ entry absent entirely.
    fuse_->rootNodes_.erase(TEST_USER_ID);
    g_testFillerCount = 0;
    EXPECT_EQ(PasteboardFuseManager::ReaddirHandler(dataPath.c_str(), nullptr,
        reinterpret_cast<void *>(&CountingFiller), 0, nullptr, 0), 0);
    EXPECT_EQ(g_testFillerCount, 2);
    // null filler: names are computed but not delivered.
    EXPECT_EQ(PasteboardFuseManager::ReaddirHandler("/", nullptr, nullptr, 0, nullptr, 0), 0);
}

// ===== Dynamic OnStat / OnRead Retry Branches =====

/**
 * @tc.name: StatHandler_DynamicStatNoCallback_001
 * @tc.desc: stat should keep the static node size without retrying when OnStat reports
 *           FUSE_STAT_NO_CALLBACK
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, StatHandler_DynamicStatNoCallback_001, TestSize.Level1)
{
    SetupAuthorizedContext(TEST_PID);
    auto *getter = new MockFuseGetter();
    getter->statRet_ = FUSE_STAT_NO_CALLBACK;
    std::vector<FuseNode> infos = { { TEST_FILE_ID, TEST_FILE_NAME, 0, 1024, 0, TEST_RECORD_ID, {} } };
    fuse_->SetProvider(TEST_USER_ID, getter, TEST_DATA_ID, infos, TEST_PID);
    struct stat stbuf = {};
    std::string path = "/" + std::to_string(TEST_DATA_ID) + "/" + std::to_string(TEST_RECORD_ID) +
        "/" + TEST_FILE_NAME;
    EXPECT_EQ(PasteboardFuseManager::StatHandler(path.c_str(), &stbuf, nullptr), 0);
    EXPECT_EQ(stbuf.st_size, 1024); // static fallback kept
}

/**
 * @tc.name: StatHandler_DynamicStatFail_001
 * @tc.desc: stat should keep the static node size after every OnStat retry fails
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, StatHandler_DynamicStatFail_001, TestSize.Level1)
{
    SetupAuthorizedContext(TEST_PID);
    auto *getter = new MockFuseGetter();
    getter->statRet_ = -1;
    std::vector<FuseNode> infos = { { TEST_FILE_ID, TEST_FILE_NAME, 0, 1024, 0, TEST_RECORD_ID, {} } };
    fuse_->SetProvider(TEST_USER_ID, getter, TEST_DATA_ID, infos, TEST_PID);
    struct stat stbuf = {};
    std::string path = "/" + std::to_string(TEST_DATA_ID) + "/" + std::to_string(TEST_RECORD_ID) +
        "/" + TEST_FILE_NAME;
    EXPECT_EQ(PasteboardFuseManager::StatHandler(path.c_str(), &stbuf, nullptr), 0);
    EXPECT_EQ(stbuf.st_size, 1024); // static fallback kept
}

/**
 * @tc.name: StatHandler_DynamicStatRetry_001
 * @tc.desc: stat should refresh the file size from OnStat after a transient failure
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, StatHandler_DynamicStatRetry_001, TestSize.Level1)
{
    SetupAuthorizedContext(TEST_PID);
    auto *getter = new MockFuseGetter();
    getter->statFailRemaining_ = 1;
    getter->statRet_ = 0;
    getter->stat_.size = 2048;
    std::vector<FuseNode> infos = { { TEST_FILE_ID, TEST_FILE_NAME, 0, 1024, 0, TEST_RECORD_ID, {} } };
    fuse_->SetProvider(TEST_USER_ID, getter, TEST_DATA_ID, infos, TEST_PID);
    struct stat stbuf = {};
    std::string path = "/" + std::to_string(TEST_DATA_ID) + "/" + std::to_string(TEST_RECORD_ID) +
        "/" + TEST_FILE_NAME;
    EXPECT_EQ(PasteboardFuseManager::StatHandler(path.c_str(), &stbuf, nullptr), 0);
    EXPECT_EQ(stbuf.st_size, 2048); // refreshed from OnStat
}

/**
 * @tc.name: ReadHandler_FdEntryIsDir_001
 * @tc.desc: ReadByPath should return -EISDIR when the fd entry was opened for a directory
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, ReadHandler_FdEntryIsDir_001, TestSize.Level1)
{
    SetupAuthorizedContext(TEST_PID);
    int fd = fuse_->nextFd_++;
    fuse_->fdMap_[fd] = { static_cast<pid_t>(TEST_PID), TEST_USER_ID, TEST_FILE_ID, TEST_RECORD_ID, 1 };
    struct fuse_file_info fi = {};
    fi.fh = static_cast<uint64_t>(fd);
    char buf[16] = { 0 };
    EXPECT_EQ(PasteboardFuseManager::ReadHandler("/test", buf, sizeof(buf), 0, &fi), -EISDIR);
}

/**
 * @tc.name: ReadHandler_ReadSizeClamp_001
 * @tc.desc: InvokeOnReadWithRetry should clamp the requested length to MAX_READ_SIZE before
 *           calling the provider
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, ReadHandler_ReadSizeClamp_001, TestSize.Level1)
{
    SetupAuthorizedContext(TEST_PID);
    auto *getter = new MockFuseGetter();
    fuse_->providers_[TEST_USER_ID] = getter;
    int fd = fuse_->nextFd_++;
    fuse_->fdMap_[fd] = { static_cast<pid_t>(TEST_PID), TEST_USER_ID, TEST_FILE_ID, 0, 0 };
    struct fuse_file_info fi = {};
    fi.fh = static_cast<uint64_t>(fd);
    std::vector<char> buf(MAX_READ_SIZE + 1, 0);
    EXPECT_EQ(PasteboardFuseManager::ReadHandler("/test", buf.data(), buf.size(), 0, &fi), 5);
    EXPECT_EQ(getter->lastLength_, MAX_READ_SIZE);
}

/**
 * @tc.name: ReadHandler_DataTruncatedToSize_001
 * @tc.desc: InvokeOnReadWithRetry should copy only min(provider data size, requested size) bytes
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, ReadHandler_DataTruncatedToSize_001, TestSize.Level1)
{
    SetupAuthorizedContext(TEST_PID);
    auto *getter = new MockFuseGetter();
    getter->readData_ = { 10, 20, 30, 40, 50 };
    fuse_->providers_[TEST_USER_ID] = getter;
    int fd = fuse_->nextFd_++;
    fuse_->fdMap_[fd] = { static_cast<pid_t>(TEST_PID), TEST_USER_ID, TEST_FILE_ID, 0, 0 };
    struct fuse_file_info fi = {};
    fi.fh = static_cast<uint64_t>(fd);
    char buf[3] = { 0 };
    EXPECT_EQ(PasteboardFuseManager::ReadHandler("/test", buf, sizeof(buf), 0, &fi), 3);
    EXPECT_EQ(buf[0], 10);
    EXPECT_EQ(buf[1], 20);
    EXPECT_EQ(buf[2], 30);
}

/**
 * @tc.name: ReadHandler_RetrySuccess_001
 * @tc.desc: InvokeOnReadWithRetry should retry OnRead after a transient failure and succeed
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, ReadHandler_RetrySuccess_001, TestSize.Level1)
{
    SetupAuthorizedContext(TEST_PID);
    auto *getter = new MockFuseGetter();
    getter->readFailRemaining_ = 1;
    getter->readData_ = { 10, 20, 30 };
    fuse_->providers_[TEST_USER_ID] = getter;
    int fd = fuse_->nextFd_++;
    fuse_->fdMap_[fd] = { static_cast<pid_t>(TEST_PID), TEST_USER_ID, TEST_FILE_ID, 0, 0 };
    struct fuse_file_info fi = {};
    fi.fh = static_cast<uint64_t>(fd);
    char buf[16] = { 0 };
    EXPECT_EQ(PasteboardFuseManager::ReadHandler("/test", buf, sizeof(buf), 0, &fi), 3);
    EXPECT_EQ(buf[0], 10);
    EXPECT_EQ(buf[1], 20);
    EXPECT_EQ(buf[2], 30);
}

// ===== Cleanup Branches =====

/**
 * @tc.name: Cleanup_KeepsOtherUserFd_001
 * @tc.desc: CleanupLocked should only erase fdMap entries that belong to the cleaned-up user
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, Cleanup_KeepsOtherUserFd_001, TestSize.Level1)
{
    fuse_->fdMap_[1001] = { static_cast<pid_t>(TEST_PID), TEST_USER_ID, TEST_FILE_ID, TEST_RECORD_ID, 0 };
    fuse_->fdMap_[1002] = { 7777, OTHER_USER_ID, "other_file", TEST_RECORD_ID, 0 };
    fuse_->OnRemoveData(TEST_USER_ID);
    EXPECT_EQ(fuse_->fdMap_.count(1001), 0u);
    EXPECT_EQ(fuse_->fdMap_.count(1002), 1u);
}

/**
 * @tc.name: OnAppExit_PasteApp_CleansFdByOpener_001
 * @tc.desc: the paste-app exit path should erase fdMap entries opened by the exiting pid and keep
 *           entries opened by other pids
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, OnAppExit_PasteApp_CleansFdByOpener_001, TestSize.Level1)
{
    fuse_->authorizedPastePids_[TEST_USER_ID][TEST_PID] = static_cast<uid_t>(TEST_PID);
    fuse_->fdMap_[1001] = { static_cast<pid_t>(TEST_PID), TEST_USER_ID, TEST_FILE_ID, TEST_RECORD_ID, 0 };
    fuse_->fdMap_[1002] = { 7777, TEST_USER_ID, "other_file", TEST_RECORD_ID, 0 };
    fuse_->OnAppExit(TEST_PID, TEST_USER_ID);
    EXPECT_EQ(fuse_->fdMap_.count(1001), 0u);
    EXPECT_EQ(fuse_->fdMap_.count(1002), 1u);
}

// ===== Lowlevel FUSE Handler Branches =====

/**
 * @tc.name: LookupHandler_InvalidArgs_001
 * @tc.desc: LookupHandler should reply EINVAL when the name is null/empty or the session context
 *           or manager is missing
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, LookupHandler_InvalidArgs_001, TestSize.Level1)
{
    auto *reqA = reinterpret_cast<struct fuse_req *>(0x51);
    auto *reqB = reinterpret_cast<struct fuse_req *>(0x52);
    auto *reqC = reinterpret_cast<struct fuse_req *>(0x53);
    EXPECT_CALL(*fuseMock_, fuse_req_userdata(reqA)).WillRepeatedly(Return(&sessionCtx_));
    EXPECT_CALL(*fuseMock_, fuse_req_userdata(reqB)).WillRepeatedly(Return(nullptr));
    PasteboardFuseManager::SessionContext nullMgrCtx = { nullptr, TEST_USER_ID, -1 };
    EXPECT_CALL(*fuseMock_, fuse_req_userdata(reqC)).WillRepeatedly(Return(&nullMgrCtx));
    EXPECT_CALL(*fuseMock_, fuse_reply_err(_, EINVAL)).Times(4);
    PasteboardFuseManager::LookupHandler(reqA, 1, nullptr);
    PasteboardFuseManager::LookupHandler(reqA, 1, "");
    PasteboardFuseManager::LookupHandler(reqB, 1, "1");
    PasteboardFuseManager::LookupHandler(reqC, 1, "1");
}

/**
 * @tc.name: LookupHandler_ErrorPaths_001
 * @tc.desc: LookupHandler should reply ENOENT when no session exists or the parent inode is
 *           unknown, and EACCES when the child stat is rejected
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, LookupHandler_ErrorPaths_001, TestSize.Level1)
{
    auto *req = reinterpret_cast<struct fuse_req *>(0x55);
    SetupLowlevelRequest(TEST_PID, static_cast<uid_t>(UNAUTHORIZED_PID), false);
    // no session entry.
    EXPECT_CALL(*fuseMock_, fuse_reply_err(_, ENOENT)).Times(1);
    PasteboardFuseManager::LookupHandler(req, 1, "1");
    // session exists but the parent inode is unknown.
    (void)fuse_->fuseSessions_[TEST_USER_ID];
    EXPECT_CALL(*fuseMock_, fuse_reply_err(_, ENOENT)).Times(1);
    PasteboardFuseManager::LookupHandler(req, 99, "1");
    // parent known but the caller is not authorized for the child stat.
    RegisterInode(PasteboardFuseManager::FUSE_ROOT_INO, "/");
    EXPECT_CALL(*fuseMock_, fuse_reply_err(_, EACCES)).Times(1);
    PasteboardFuseManager::LookupHandler(req, 1, "abc");
}

/**
 * @tc.name: LookupHandler_NewInode_001
 * @tc.desc: LookupHandler should allocate and register a fresh inode for an unseen child path and
 *           reply the entry with directory attributes
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, LookupHandler_NewInode_001, TestSize.Level1)
{
    auto *req = reinterpret_cast<struct fuse_req *>(0x55);
    SetupLowlevelRequest(TEST_PID, static_cast<uid_t>(TEST_PID), true);
    RegisterInode(PasteboardFuseManager::FUSE_ROOT_INO, "/");
    std::vector<FuseNode> infos = { { TEST_FILE_ID, TEST_FILE_NAME, 0, 1024, 0, TEST_RECORD_ID, {} } };
    fuse_->SetProvider(TEST_USER_ID, nullptr, TEST_DATA_ID, infos, TEST_PID);
    struct fuse_entry_param captured = {};
    EXPECT_CALL(*fuseMock_, fuse_reply_entry(_, _))
        .WillOnce(Invoke([&captured](struct fuse_req *, const struct fuse_entry_param *e) {
            captured = *e;
        }));
    PasteboardFuseManager::LookupHandler(req, PasteboardFuseManager::FUSE_ROOT_INO, "1");
    auto &sess = fuse_->fuseSessions_[TEST_USER_ID];
    EXPECT_EQ(sess.pathInodes.count("/1"), 1u);
    EXPECT_EQ(sess.pathInodes["/1"], 2u);
    EXPECT_EQ(sess.inodePaths.count(2u), 1u);
    EXPECT_EQ(sess.inodePaths[2u], "/1");
    EXPECT_EQ(captured.ino, 2u);
    EXPECT_EQ(captured.attr.st_ino, 2u);
    EXPECT_TRUE(captured.attr.st_mode & S_IFDIR);
    EXPECT_GT(captured.attr_timeout, 0.0);
    EXPECT_GT(captured.entry_timeout, 0.0);
}

/**
 * @tc.name: LookupHandler_ExistingInode_001
 * @tc.desc: LookupHandler should reuse an already registered inode instead of allocating a new one
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, LookupHandler_ExistingInode_001, TestSize.Level1)
{
    auto *req = reinterpret_cast<struct fuse_req *>(0x55);
    SetupLowlevelRequest(TEST_PID, static_cast<uid_t>(TEST_PID), true);
    RegisterInode(PasteboardFuseManager::FUSE_ROOT_INO, "/");
    RegisterInode(7, "/1");
    std::vector<FuseNode> infos = { { TEST_FILE_ID, TEST_FILE_NAME, 0, 1024, 0, TEST_RECORD_ID, {} } };
    fuse_->SetProvider(TEST_USER_ID, nullptr, TEST_DATA_ID, infos, TEST_PID);
    struct fuse_entry_param captured = {};
    EXPECT_CALL(*fuseMock_, fuse_reply_entry(_, _))
        .WillOnce(Invoke([&captured](struct fuse_req *, const struct fuse_entry_param *e) {
            captured = *e;
        }));
    PasteboardFuseManager::LookupHandler(req, PasteboardFuseManager::FUSE_ROOT_INO, "1");
    auto &sess = fuse_->fuseSessions_[TEST_USER_ID];
    EXPECT_EQ(captured.ino, 7u);
    EXPECT_EQ(sess.nextInode, 8u);
    EXPECT_EQ(sess.pathInodes["/1"], 7u);
}

/**
 * @tc.name: LookupHandler_FileEntry_001
 * @tc.desc: LookupHandler on a file child should refresh the entry size from the provider's OnStat
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, LookupHandler_FileEntry_001, TestSize.Level1)
{
    auto *req = reinterpret_cast<struct fuse_req *>(0x55);
    SetupLowlevelRequest(TEST_PID, static_cast<uid_t>(TEST_PID), true);
    RegisterInode(5, "/" + std::to_string(TEST_DATA_ID) + "/" + std::to_string(TEST_RECORD_ID));
    auto *getter = new MockFuseGetter();
    getter->stat_.size = 4096;
    getter->stat_.modifyTime = 7000;
    std::vector<FuseNode> infos = { { TEST_FILE_ID, TEST_FILE_NAME, 0, 1024, 0, TEST_RECORD_ID, {} } };
    fuse_->SetProvider(TEST_USER_ID, getter, TEST_DATA_ID, infos, TEST_PID);
    struct fuse_entry_param captured = {};
    EXPECT_CALL(*fuseMock_, fuse_reply_entry(_, _))
        .WillOnce(Invoke([&captured](struct fuse_req *, const struct fuse_entry_param *e) {
            captured = *e;
        }));
    PasteboardFuseManager::LookupHandler(req, 5, TEST_FILE_NAME.c_str());
    EXPECT_TRUE(captured.attr.st_mode & S_IFREG);
    EXPECT_EQ(captured.attr.st_size, 4096); // dynamic size from OnStat
    EXPECT_EQ(captured.attr.st_mtime, 7);
    EXPECT_EQ(captured.ino, 6u);
}

/**
 * @tc.name: LookupHandler_FileEntryStatFail_001
 * @tc.desc: LookupHandler should keep the static entry size when every OnStat attempt fails
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, LookupHandler_FileEntryStatFail_001, TestSize.Level1)
{
    auto *req = reinterpret_cast<struct fuse_req *>(0x55);
    SetupLowlevelRequest(TEST_PID, static_cast<uid_t>(TEST_PID), true);
    RegisterInode(5, "/" + std::to_string(TEST_DATA_ID) + "/" + std::to_string(TEST_RECORD_ID));
    auto *getter = new MockFuseGetter();
    getter->statRet_ = -1;
    std::vector<FuseNode> infos = { { TEST_FILE_ID, TEST_FILE_NAME, 0, 1024, 0, TEST_RECORD_ID, {} } };
    fuse_->SetProvider(TEST_USER_ID, getter, TEST_DATA_ID, infos, TEST_PID);
    struct fuse_entry_param captured = {};
    EXPECT_CALL(*fuseMock_, fuse_reply_entry(_, _))
        .WillOnce(Invoke([&captured](struct fuse_req *, const struct fuse_entry_param *e) {
            captured = *e;
        }));
    PasteboardFuseManager::LookupHandler(req, 5, TEST_FILE_NAME.c_str());
    EXPECT_EQ(captured.attr.st_size, 1024); // static fallback kept
}

/**
 * @tc.name: GetAttrHandler_ErrorPaths_001
 * @tc.desc: GetAttrHandler should reply ENOENT for a missing session context or session, an
 *           unknown inode and a failed stat, and EACCES when the request context is null
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, GetAttrHandler_ErrorPaths_001, TestSize.Level1)
{
    auto *req = reinterpret_cast<struct fuse_req *>(0x55);
    auto *reqNullUd = reinterpret_cast<struct fuse_req *>(0x56);
    auto *reqNullCtx = reinterpret_cast<struct fuse_req *>(0x57);
    // Per-request mocks: distinct req pointers avoid expectation-ordering surprises.
    EXPECT_CALL(*fuseMock_, fuse_req_userdata(_)).WillRepeatedly(Return(&sessionCtx_));
    EXPECT_CALL(*fuseMock_, fuse_req_userdata(reqNullUd)).WillRepeatedly(Return(nullptr));
    EXPECT_CALL(*fuseMock_, fuse_req_ctx(_)).WillRepeatedly(Return(&reqCtx_));
    EXPECT_CALL(*fuseMock_, fuse_req_ctx(reqNullCtx)).WillRepeatedly(Return(nullptr));
    reqCtx_.pid = TEST_PID;
    reqCtx_.uid = static_cast<uid_t>(TEST_PID);
    fuse_->authorizedPasteUids_[TEST_USER_ID].insert(static_cast<uid_t>(TEST_PID));
    // Four ENOENT replies: missing session context, no session entry, unknown inode,
    // and a path the stat rejects as missing.
    EXPECT_CALL(*fuseMock_, fuse_reply_err(_, ENOENT)).Times(4);
    // missing session context.
    PasteboardFuseManager::GetAttrHandler(reqNullUd, 1, nullptr);
    // no session entry.
    PasteboardFuseManager::GetAttrHandler(req, 1, nullptr);
    // session present but inode unknown.
    (void)fuse_->fuseSessions_[TEST_USER_ID];
    PasteboardFuseManager::GetAttrHandler(req, 9, nullptr);
    // inode resolves to a path the stat rejects as missing.
    std::vector<FuseNode> infos = { { TEST_FILE_ID, TEST_FILE_NAME, 0, 1024, 0, TEST_RECORD_ID, {} } };
    fuse_->SetProvider(TEST_USER_ID, nullptr, TEST_DATA_ID, infos, TEST_PID);
    RegisterInode(3, "/" + std::to_string(TEST_DATA_ID) + "/" + std::to_string(TEST_RECORD_ID) +
        "/missing.txt");
    PasteboardFuseManager::GetAttrHandler(req, 3, nullptr);
    // null request context: uid falls back to -1 and authorization fails.
    EXPECT_CALL(*fuseMock_, fuse_reply_err(_, EACCES)).Times(1);
    PasteboardFuseManager::GetAttrHandler(reqNullCtx, 3, nullptr);
}

/**
 * @tc.name: GetAttrHandler_Success_001
 * @tc.desc: GetAttrHandler should reply the inode attributes with the requested inode number
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, GetAttrHandler_Success_001, TestSize.Level1)
{
    auto *req = reinterpret_cast<struct fuse_req *>(0x55);
    SetupLowlevelRequest(TEST_PID, static_cast<uid_t>(TEST_PID), true);
    RegisterInode(3, "/1");
    std::vector<FuseNode> infos = { { TEST_FILE_ID, TEST_FILE_NAME, 0, 1024, 0, TEST_RECORD_ID, {} } };
    fuse_->SetProvider(TEST_USER_ID, nullptr, TEST_DATA_ID, infos, TEST_PID);
    struct stat captured = {};
    EXPECT_CALL(*fuseMock_, fuse_reply_attr(_, _, _))
        .WillOnce(Invoke([&captured](struct fuse_req *, const struct stat *attr, double) {
            captured = *attr;
        }));
    PasteboardFuseManager::GetAttrHandler(req, 3, nullptr);
    EXPECT_TRUE(captured.st_mode & S_IFDIR);
    EXPECT_EQ(captured.st_ino, 3u);
}

/**
 * @tc.name: OpendirHandler_ErrorPaths_001
 * @tc.desc: OpendirHandler should reply ENOENT for an unknown inode, ENOTDIR for a file inode and
 *           EACCES when the stat is rejected for an unauthorized caller
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, OpendirHandler_ErrorPaths_001, TestSize.Level1)
{
    auto *req = reinterpret_cast<struct fuse_req *>(0x55);
    SetupLowlevelRequest(TEST_PID, static_cast<uid_t>(TEST_PID), true);
    std::vector<FuseNode> infos = { { TEST_FILE_ID, TEST_FILE_NAME, 0, 1024, 0, TEST_RECORD_ID, {} } };
    fuse_->SetProvider(TEST_USER_ID, nullptr, TEST_DATA_ID, infos, TEST_PID);
    struct fuse_file_info fi = {};
    (void)fuse_->fuseSessions_[TEST_USER_ID];
    // inode unknown.
    EXPECT_CALL(*fuseMock_, fuse_reply_err(_, ENOENT)).Times(1);
    PasteboardFuseManager::OpendirHandler(req, 9, &fi);
    // inode maps to a file path: stat succeeds, mode is not a directory.
    RegisterInode(3, "/" + std::to_string(TEST_DATA_ID) + "/" + std::to_string(TEST_RECORD_ID) +
        "/" + TEST_FILE_NAME);
    EXPECT_CALL(*fuseMock_, fuse_reply_err(_, ENOTDIR)).Times(1);
    PasteboardFuseManager::OpendirHandler(req, 3, &fi);
    // stat rejected for an unauthorized caller.
    RegisterInode(4, "/1");
    reqCtx_.uid = static_cast<uid_t>(UNAUTHORIZED_PID);
    EXPECT_CALL(*fuseMock_, fuse_reply_err(_, EACCES)).Times(1);
    PasteboardFuseManager::OpendirHandler(req, 4, &fi);
}

/**
 * @tc.name: OpendirHandler_Success_001
 * @tc.desc: OpendirHandler should reply open for a directory inode
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, OpendirHandler_Success_001, TestSize.Level1)
{
    auto *req = reinterpret_cast<struct fuse_req *>(0x55);
    SetupLowlevelRequest(TEST_PID, static_cast<uid_t>(TEST_PID), true);
    std::vector<FuseNode> infos = { { TEST_FILE_ID, TEST_FILE_NAME, 0, 1024, 0, TEST_RECORD_ID, {} } };
    fuse_->SetProvider(TEST_USER_ID, nullptr, TEST_DATA_ID, infos, TEST_PID);
    RegisterInode(3, "/1");
    struct fuse_file_info fi = {};
    EXPECT_CALL(*fuseMock_, fuse_reply_open(_, _)).Times(1);
    PasteboardFuseManager::OpendirHandler(req, 3, &fi);
}

/**
 * @tc.name: ReaddirLowlevel_ErrorPaths_001
 * @tc.desc: the lowlevel readdir should reply ENOENT when the session or inode is missing or the
 *           directory listing fails
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, ReaddirLowlevel_ErrorPaths_001, TestSize.Level1)
{
    auto *req = reinterpret_cast<struct fuse_req *>(0x55);
    SetupLowlevelRequest(TEST_PID, static_cast<uid_t>(TEST_PID), true);
    EXPECT_CALL(*fuseMock_, fuse_reply_err(_, ENOENT)).Times(2);
    // no session entry.
    PasteboardFuseManager::ReaddirHandler(req, 1, 128, 0, nullptr);
    // session present but inode unknown.
    (void)fuse_->fuseSessions_[TEST_USER_ID];
    PasteboardFuseManager::ReaddirHandler(req, 9, 128, 0, nullptr);
    // listing fails: dataId directory that does not match.
    std::vector<FuseNode> infos = { { TEST_FILE_ID, TEST_FILE_NAME, 0, 1024, 0, TEST_RECORD_ID, {} } };
    fuse_->SetProvider(TEST_USER_ID, nullptr, TEST_DATA_ID, infos, TEST_PID);
    RegisterInode(3, "/999");
    EXPECT_CALL(*fuseMock_, fuse_reply_err(_, ENOENT)).Times(1);
    PasteboardFuseManager::ReaddirHandler(req, 3, 128, 0, nullptr);
}

/**
 * @tc.name: ReaddirLowlevel_Success_001
 * @tc.desc: the lowlevel readdir should encode every directory entry into the reply buffer
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, ReaddirLowlevel_Success_001, TestSize.Level1)
{
    auto *req = reinterpret_cast<struct fuse_req *>(0x55);
    SetupLowlevelRequest(TEST_PID, static_cast<uid_t>(TEST_PID), true);
    std::vector<FuseNode> infos = { { TEST_FILE_ID, TEST_FILE_NAME, 0, 1024, 0, TEST_RECORD_ID, {} } };
    fuse_->SetProvider(TEST_USER_ID, nullptr, TEST_DATA_ID, infos, TEST_PID);
    RegisterInode(3, "/1");
    ON_CALL(*fuseMock_, fuse_add_direntry(_, _, _, _, _, _))
        .WillByDefault(Invoke([](struct fuse_req *, char *, size_t, const char *, const struct stat *,
            off_t) -> size_t { return 32; }));
    size_t replySize = 0;
    EXPECT_CALL(*fuseMock_, fuse_reply_buf(_, _, _)).WillOnce(SaveArg<2>(&replySize));
    PasteboardFuseManager::ReaddirHandler(req, 3, 128, 0, nullptr);
    EXPECT_EQ(replySize, 96u); // ".", "..", "10"
}

/**
 * @tc.name: ReaddirLowlevel_BufferBreak_001
 * @tc.desc: the lowlevel readdir should stop encoding entries once the reply buffer is exhausted
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, ReaddirLowlevel_BufferBreak_001, TestSize.Level1)
{
    auto *req = reinterpret_cast<struct fuse_req *>(0x55);
    SetupLowlevelRequest(TEST_PID, static_cast<uid_t>(TEST_PID), true);
    std::vector<FuseNode> infos = { { TEST_FILE_ID, TEST_FILE_NAME, 0, 1024, 0, TEST_RECORD_ID, {} } };
    fuse_->SetProvider(TEST_USER_ID, nullptr, TEST_DATA_ID, infos, TEST_PID);
    RegisterInode(3, "/1");
    ON_CALL(*fuseMock_, fuse_add_direntry(_, _, _, _, _, _))
        .WillByDefault(Invoke([](struct fuse_req *, char *, size_t, const char *, const struct stat *,
            off_t) -> size_t { return 32; }));
    size_t replySize = 0;
    EXPECT_CALL(*fuseMock_, fuse_reply_buf(_, _, _)).WillOnce(SaveArg<2>(&replySize));
    PasteboardFuseManager::ReaddirHandler(req, 3, 64, 0, nullptr);
    EXPECT_EQ(replySize, 64u); // two entries fit, the third breaks the loop
}

/**
 * @tc.name: ReaddirLowlevel_SizeClamp_001
 * @tc.desc: the lowlevel readdir should clamp the reply buffer to MAX_READDIR_SIZE
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, ReaddirLowlevel_SizeClamp_001, TestSize.Level1)
{
    auto *req = reinterpret_cast<struct fuse_req *>(0x55);
    SetupLowlevelRequest(TEST_PID, static_cast<uid_t>(TEST_PID), true);
    std::vector<FuseNode> infos = { { TEST_FILE_ID, TEST_FILE_NAME, 0, 1024, 0, TEST_RECORD_ID, {} } };
    fuse_->SetProvider(TEST_USER_ID, nullptr, TEST_DATA_ID, infos, TEST_PID);
    RegisterInode(3, "/1");
    ON_CALL(*fuseMock_, fuse_add_direntry(_, _, _, _, _, _))
        .WillByDefault(Invoke([](struct fuse_req *, char *, size_t, const char *, const struct stat *,
            off_t) -> size_t { return 70000; }));
    size_t replySize = 1;
    EXPECT_CALL(*fuseMock_, fuse_reply_buf(_, _, _)).WillOnce(SaveArg<2>(&replySize));
    PasteboardFuseManager::ReaddirHandler(req, 3, 100000, 0, nullptr);
    EXPECT_EQ(replySize, 0u); // no entry fits into the clamped 64K buffer
}

/**
 * @tc.name: ReaddirLowlevel_Offset_001
 * @tc.desc: the lowlevel readdir should honour a positive offset and restart from zero for a
 *           negative offset
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, ReaddirLowlevel_Offset_001, TestSize.Level1)
{
    auto *req = reinterpret_cast<struct fuse_req *>(0x55);
    SetupLowlevelRequest(TEST_PID, static_cast<uid_t>(TEST_PID), true);
    std::vector<FuseNode> infos = { { TEST_FILE_ID, TEST_FILE_NAME, 0, 1024, 0, TEST_RECORD_ID, {} } };
    fuse_->SetProvider(TEST_USER_ID, nullptr, TEST_DATA_ID, infos, TEST_PID);
    RegisterInode(3, "/1");
    ON_CALL(*fuseMock_, fuse_add_direntry(_, _, _, _, _, _))
        .WillByDefault(Invoke([](struct fuse_req *, char *, size_t, const char *, const struct stat *,
            off_t) -> size_t { return 32; }));
    size_t first = 0;
    size_t second = 0;
    EXPECT_CALL(*fuseMock_, fuse_reply_buf(_, _, _))
        .WillOnce(Invoke([&first](struct fuse_req *, const char *, size_t size) { first = size; }))
        .WillOnce(Invoke([&second](struct fuse_req *, const char *, size_t size) { second = size; }));
    PasteboardFuseManager::ReaddirHandler(req, 3, 128, 2, nullptr); // skip "." and ".."
    PasteboardFuseManager::ReaddirHandler(req, 3, 128, -1, nullptr); // negative offset restarts
    EXPECT_EQ(first, 32u);
    EXPECT_EQ(second, 96u);
}

/**
 * @tc.name: OpenLowlevel_ErrorPaths_001
 * @tc.desc: the lowlevel open should reply ENOENT for an unknown inode and EACCES for an
 *           unauthorized caller
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, OpenLowlevel_ErrorPaths_001, TestSize.Level1)
{
    auto *req = reinterpret_cast<struct fuse_req *>(0x55);
    SetupLowlevelRequest(TEST_PID, static_cast<uid_t>(TEST_PID), true);
    std::vector<FuseNode> infos = { { TEST_FILE_ID, TEST_FILE_NAME, 0, 1024, 0, TEST_RECORD_ID, {} } };
    fuse_->SetProvider(TEST_USER_ID, nullptr, TEST_DATA_ID, infos, TEST_PID);
    struct fuse_file_info fi = {};
    (void)fuse_->fuseSessions_[TEST_USER_ID];
    EXPECT_CALL(*fuseMock_, fuse_reply_err(_, ENOENT)).Times(1);
    PasteboardFuseManager::OpenHandler(req, 9, &fi);
    RegisterInode(3, "/" + std::to_string(TEST_DATA_ID) + "/" + std::to_string(TEST_RECORD_ID) +
        "/" + TEST_FILE_NAME);
    reqCtx_.uid = static_cast<uid_t>(UNAUTHORIZED_PID);
    EXPECT_CALL(*fuseMock_, fuse_reply_err(_, EACCES)).Times(1);
    PasteboardFuseManager::OpenHandler(req, 3, &fi);
}

/**
 * @tc.name: OpenLowlevel_Success_001
 * @tc.desc: the lowlevel open should assign an internal fd, register it in fdMap and reply open
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, OpenLowlevel_Success_001, TestSize.Level1)
{
    auto *req = reinterpret_cast<struct fuse_req *>(0x55);
    SetupLowlevelRequest(TEST_PID, static_cast<uid_t>(TEST_PID), true);
    std::vector<FuseNode> infos = { { TEST_FILE_ID, TEST_FILE_NAME, 0, 1024, 0, TEST_RECORD_ID, {} } };
    fuse_->SetProvider(TEST_USER_ID, nullptr, TEST_DATA_ID, infos, TEST_PID);
    RegisterInode(3, "/" + std::to_string(TEST_DATA_ID) + "/" + std::to_string(TEST_RECORD_ID) +
        "/" + TEST_FILE_NAME);
    struct fuse_file_info fi = {};
    EXPECT_CALL(*fuseMock_, fuse_reply_open(_, _)).Times(1);
    PasteboardFuseManager::OpenHandler(req, 3, &fi);
    EXPECT_EQ(fi.fh, 1000u);
    EXPECT_EQ(fuse_->fdMap_.count(1000), 1u);
}

/**
 * @tc.name: ReadLowlevel_ErrorPaths_001
 * @tc.desc: the lowlevel read should reply ENOENT when the fd cannot be resolved for the request
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, ReadLowlevel_ErrorPaths_001, TestSize.Level1)
{
    auto *req = reinterpret_cast<struct fuse_req *>(0x55);
    SetupLowlevelRequest(TEST_PID, static_cast<uid_t>(TEST_PID), true);
    (void)fuse_->fuseSessions_[TEST_USER_ID];
    struct fuse_file_info fi = {};
    fi.fh = 9999;
    char buf[16] = { 0 };
    EXPECT_CALL(*fuseMock_, fuse_reply_err(_, ENOENT)).Times(1);
    PasteboardFuseManager::ReadHandler(req, 9, sizeof(buf), 0, &fi);
}

/**
 * @tc.name: ReadLowlevel_Success_001
 * @tc.desc: the lowlevel read should deliver the provider data through the reply buffer
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, ReadLowlevel_Success_001, TestSize.Level1)
{
    auto *req = reinterpret_cast<struct fuse_req *>(0x55);
    SetupLowlevelRequest(TEST_PID, static_cast<uid_t>(TEST_PID), true);
    auto *getter = new MockFuseGetter();
    getter->readData_ = { 10, 20, 30 };
    std::vector<FuseNode> infos = { { TEST_FILE_ID, TEST_FILE_NAME, 0, 1024, 0, TEST_RECORD_ID, {} } };
    fuse_->SetProvider(TEST_USER_ID, getter, TEST_DATA_ID, infos, TEST_PID);
    RegisterInode(3, "/" + std::to_string(TEST_DATA_ID) + "/" + std::to_string(TEST_RECORD_ID) +
        "/" + TEST_FILE_NAME);
    int fd = fuse_->nextFd_++;
    fuse_->fdMap_[fd] = { static_cast<pid_t>(TEST_PID), TEST_USER_ID, TEST_FILE_ID, TEST_RECORD_ID, 0 };
    struct fuse_file_info fi = {};
    fi.fh = static_cast<uint64_t>(fd);
    size_t replySize = 0;
    EXPECT_CALL(*fuseMock_, fuse_reply_buf(_, _, _)).WillOnce(SaveArg<2>(&replySize));
    PasteboardFuseManager::ReadHandler(req, 3, 16, 0, &fi);
    EXPECT_EQ(replySize, 3u);
}

/**
 * @tc.name: ReadLowlevel_ReadFail_001
 * @tc.desc: the lowlevel read should reply EIO when the provider fails every attempt
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, ReadLowlevel_ReadFail_001, TestSize.Level1)
{
    auto *req = reinterpret_cast<struct fuse_req *>(0x55);
    SetupLowlevelRequest(TEST_PID, static_cast<uid_t>(TEST_PID), true);
    auto *getter = new MockFuseGetter();
    getter->readRet_ = -1;
    std::vector<FuseNode> infos = { { TEST_FILE_ID, TEST_FILE_NAME, 0, 1024, 0, TEST_RECORD_ID, {} } };
    fuse_->SetProvider(TEST_USER_ID, getter, TEST_DATA_ID, infos, TEST_PID);
    RegisterInode(3, "/" + std::to_string(TEST_DATA_ID) + "/" + std::to_string(TEST_RECORD_ID) +
        "/" + TEST_FILE_NAME);
    int fd = fuse_->nextFd_++;
    fuse_->fdMap_[fd] = { static_cast<pid_t>(TEST_PID), TEST_USER_ID, TEST_FILE_ID, TEST_RECORD_ID, 0 };
    struct fuse_file_info fi = {};
    fi.fh = static_cast<uint64_t>(fd);
    char buf[16] = { 0 };
    EXPECT_CALL(*fuseMock_, fuse_reply_err(_, EIO)).Times(1);
    PasteboardFuseManager::ReadHandler(req, 3, sizeof(buf), 0, &fi);
}

/**
 * @tc.name: ReleaseHandlerLowlevel_001
 * @tc.desc: the lowlevel release should erase the fd entry and reply success, and reply success
 *           directly when the session context is missing
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, ReleaseHandlerLowlevel_001, TestSize.Level1)
{
    auto *req = reinterpret_cast<struct fuse_req *>(0x55);
    SetupLowlevelRequest(TEST_PID, static_cast<uid_t>(TEST_PID), true);
    fuse_->fdMap_[1000] = { static_cast<pid_t>(TEST_PID), TEST_USER_ID, TEST_FILE_ID, TEST_RECORD_ID, 0 };
    struct fuse_file_info fi = {};
    fi.fh = 1000;
    EXPECT_CALL(*fuseMock_, fuse_reply_err(_, 0)).Times(2);
    PasteboardFuseManager::ReleaseHandler(req, 3, &fi);
    EXPECT_EQ(fuse_->fdMap_.count(1000), 0u);
    // missing session context: still replies success.
    auto *reqNull = reinterpret_cast<struct fuse_req *>(0x56);
    EXPECT_CALL(*fuseMock_, fuse_req_userdata(reqNull)).WillRepeatedly(Return(nullptr));
    PasteboardFuseManager::ReleaseHandler(reqNull, 3, &fi);
}

/**
 * @tc.name: ForgetHandler_Reply_001
 * @tc.desc: ForgetHandler should reply none
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, ForgetHandler_Reply_001, TestSize.Level1)
{
    auto *req = reinterpret_cast<struct fuse_req *>(0x55);
    EXPECT_CALL(*fuseMock_, fuse_reply_none(_)).Times(1);
    PasteboardFuseManager::ForgetHandler(req, 1, 1);
}

/**
 * @tc.name: ReleasedirHandler_Reply_001
 * @tc.desc: ReleasedirHandler should reply success
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, ReleasedirHandler_Reply_001, TestSize.Level1)
{
    auto *req = reinterpret_cast<struct fuse_req *>(0x55);
    EXPECT_CALL(*fuseMock_, fuse_reply_err(_, 0)).Times(1);
    PasteboardFuseManager::ReleasedirHandler(req, 1, nullptr);
}
} // namespace
