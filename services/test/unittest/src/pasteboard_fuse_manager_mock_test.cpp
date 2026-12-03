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
#include <memory>
#include <thread>
#include <utility>
#include <vector>

#include <poll.h>
#include <unistd.h>

#include "fuse_api_mock.h"
#include "fuse_mount_api_mock.h"
#include "ipasteboard_fuse_getter.h"
#include "iremote_object.h"
#include "pasteboard_fuse_manager.h"

using namespace testing;
using namespace testing::ext;
using namespace OHOS::MiscServices;

constexpr int32_t TEST_USER_ID = 100;
constexpr int32_t TEST_PID = 1234;
constexpr int32_t UNAUTHORIZED_PID = 9999;
constexpr uint32_t TEST_DATA_ID = 1;
constexpr uint32_t TEST_RECORD_ID = 10;
const std::string TEST_FILE_ID = "file_001";
const std::string TEST_FILE_NAME = "test.txt";

class MockFuseGetter : public IPasteboardFuseGetter {
public:
    OHOS::sptr<OHOS::IRemoteObject> AsObject() override { return nullptr; }
    int32_t OnRead(uint32_t recordId, const std::string &id, int64_t offset, int32_t length,
        std::vector<uint8_t> &data) override
    {
        data = readData_;
        return readRet_;
    }
    int32_t OnStat(uint32_t recordId, const std::string &id, FuseFileStat &stat) override
    {
        stat = stat_;
        return statRet_;
    }
    int32_t OnCancel(uint32_t recordId, const std::vector<std::string> &idList) override
    {
        cancelCalled_ = true;
        return cancelRet_;
    }

    std::vector<uint8_t> readData_{1, 2, 3, 4, 5};
    int32_t readRet_ = 0;
    FuseFileStat stat_{};
    int32_t statRet_ = 0;
    int32_t cancelRet_ = 0;
    bool cancelCalled_ = false;
};

// Callback signature matches fuse_fill_dir_t; parameter names follow libfuse conventions.
// NOLINTNEXTLINE
static int TestFiller(void *buf, const char *name, const struct stat *stbuf, off_t off, enum fuse_fill_dir_flags flags)
{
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

    void SetupAuthorizedContext(int32_t pid);
    void SetupUnauthorizedContext();
    // Stubs the libfuse mocks for a successful session: fuse_session_new captures the
    // SessionContext userdata and returns a fake session; the mocked loop simulates
    // the kernel FUSE INIT handshake via InitHandler and then parks like the real
    // loop until StopSessionLoop wakes the session's wake fd or the test sets
    // releaseFlag. The test must set releaseFlag (or stop the session) before TearDown.
    void ExpectLiveSessionLoop(void **userdata, const std::shared_ptr<std::atomic<bool>> &releaseFlag);
};

void PasteboardFuseManagerTest::SetUpTestCase(void) {}
void PasteboardFuseManagerTest::TearDownTestCase(void) {}

void PasteboardFuseManagerTest::SetUp(void)
{
    mountMock_ = new NiceMock<FuseMountApiMock>();
    fuseMock_ = new NiceMock<FuseApiMock>();
    fuse_ = new PasteboardFuseManager();
    sessionCtx_ = { fuse_, TEST_USER_ID };
}

void PasteboardFuseManagerTest::TearDown(void)
{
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
        .WillOnce(DoAll(SaveArg<3>(userdata), Return(reinterpret_cast<struct fuse_session *>(0x11))));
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
            // Park like the real loop until StopSessionLoop wakes the wake fd.
            while (!releaseFlag->load()) {
                if (wakeFd < 0) {
                    std::this_thread::sleep_for(std::chrono::milliseconds(10));
                    continue;
                }
                struct pollfd wakePoll = { wakeFd, POLLIN, 0 };
                int pollRet = poll(&wakePoll, 1, 10);
                if (pollRet > 0 && (wakePoll.revents & POLLIN) != 0) {
                    uint64_t value = 0;
                    (void)read(wakeFd, &value, sizeof(value));
                    break;
                }
            }
            return 0;
        }));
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
    fuse_->fdMap_[fd] = {static_cast<pid_t>(TEST_PID), TEST_USER_ID, TEST_FILE_ID, 0, 0};
    struct fuse_file_info fi{};
    fi.fh = static_cast<uint64_t>(fd);
    char buf[1024] = {0};
    int ret = PasteboardFuseManager::ReadHandler("/test", buf, 1024, 0, &fi);
    EXPECT_EQ(ret, 3);
    EXPECT_EQ(buf[0], 10);
    EXPECT_EQ(buf[1], 20);
    EXPECT_EQ(buf[2], 30);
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
 * @tc.desc: should deny cross-user pid authorization and cross-user file access via another session's context
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, MultiUser_Isolation_001, TestSize.Level1)
{
    constexpr int32_t USER_A = 100;
    constexpr int32_t USER_B = 200;
    constexpr int32_t PID_A = 1111;
    constexpr int32_t PID_B = 2222;
    constexpr uint32_t DATA_ID_A = 1;
    constexpr uint32_t DATA_ID_B = 2;
    fuse_->authorizedPastePids_[USER_A][PID_A] = static_cast<uid_t>(PID_A);
    fuse_->authorizedPastePids_[USER_B][PID_B] = static_cast<uid_t>(PID_B);
    std::vector<FuseNode> infosA = {{"file_a", "a.txt", 0, 100, 0, TEST_RECORD_ID, {}}};
    std::vector<FuseNode> infosB = {{"file_b", "b.txt", 0, 200, 0, TEST_RECORD_ID, {}}};
    fuse_->SetProvider(USER_A, nullptr, DATA_ID_A, infosA, PID_A);
    fuse_->SetProvider(USER_B, nullptr, DATA_ID_B, infosB, PID_B);
    PasteboardFuseManager::SessionContext ctxA{ fuse_, USER_A };
    fuseMock_->mockContext_.pid = PID_B;
    fuseMock_->mockContext_.private_data = &ctxA;
    EXPECT_CALL(*fuseMock_, fuse_get_context()).WillRepeatedly(Return(&fuseMock_->mockContext_));
    struct stat stbuf;
    std::string pathA = "/" + std::to_string(DATA_ID_A) + "/" + std::to_string(TEST_RECORD_ID) + "/a.txt";
    int ret = PasteboardFuseManager::StatHandler(pathA.c_str(), &stbuf, nullptr);
    EXPECT_EQ(ret, -EACCES);
    fuseMock_->mockContext_.pid = PID_A;
    std::string pathB = "/" + std::to_string(DATA_ID_B) + "/" + std::to_string(TEST_RECORD_ID) + "/b.txt";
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
    constexpr int32_t USER_A = 100;
    constexpr int32_t USER_B = 200;
    constexpr uint32_t DATA_ID_A = 1;
    constexpr uint32_t DATA_ID_B = 2;
    constexpr uint32_t SHARED_RECORD_ID = 5;
    constexpr pid_t COPIER_PID_A = 3100;
    constexpr pid_t COPIER_PID_B = 3200;
    const std::string SAME_FILE_NAME = "shared.txt";
    std::vector<FuseNode> infosA = {{"shared_file", SAME_FILE_NAME, 0, 111, 0, SHARED_RECORD_ID, {}}};
    std::vector<FuseNode> infosB = {{"shared_file", SAME_FILE_NAME, 0, 222, 0, SHARED_RECORD_ID, {}}};
    fuse_->SetProvider(USER_A, nullptr, DATA_ID_A, infosA, COPIER_PID_A);
    fuse_->SetProvider(USER_B, nullptr, DATA_ID_B, infosB, COPIER_PID_B);
    std::lock_guard<std::mutex> lock(fuse_->mutex_);
    auto infoA = fuse_->GetFileInfoLocked(USER_A, DATA_ID_A, SHARED_RECORD_ID, SAME_FILE_NAME);
    ASSERT_NE(infoA, nullptr);
    EXPECT_EQ(infoA->userId, USER_A);
    EXPECT_EQ(infoA->fileSize, 111);
    auto infoB = fuse_->GetFileInfoLocked(USER_B, DATA_ID_B, SHARED_RECORD_ID, SAME_FILE_NAME);
    ASSERT_NE(infoB, nullptr);
    EXPECT_EQ(infoB->userId, USER_B);
    EXPECT_EQ(infoB->fileSize, 222);
    auto infoMiss = fuse_->GetFileInfoLocked(USER_A, DATA_ID_A, SHARED_RECORD_ID, "nonexistent.txt");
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
 * @tc.desc: ParsePath returns PATH_ROOT for "/" and PATH_DATA_DIR for /<dataId> forms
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
        PasteboardFuseManager::PATH_DATA_DIR);
    EXPECT_EQ(PasteboardFuseManager::ParsePath("/123/456", dataId, recordId, fileName),
        PasteboardFuseManager::PATH_DATA_DIR);
    EXPECT_EQ(dataId, 123u);
    EXPECT_EQ(recordId, 456u);
}

/**
 * @tc.name: ParsePath_003
 * @tc.desc: ParsePath returns PATH_RECORD_DIR for /<dataId>/<recordId>/ and PATH_FILE for file path
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, ParsePath_003, TestSize.Level1)
{
    uint32_t dataId = 0;
    uint32_t recordId = 0;
    std::string fileName;
    EXPECT_EQ(PasteboardFuseManager::ParsePath("/123/456/", dataId, recordId, fileName),
        PasteboardFuseManager::PATH_RECORD_DIR);
    EXPECT_EQ(dataId, 123u);
    EXPECT_EQ(recordId, 456u);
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
 * @tc.desc: should return 0 and set S_IFDIR when stat a recordId directory /<dataId>/<recordId>/
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, StatHandler_RecordIdDir_001, TestSize.Level1)
{
    SetupAuthorizedContext(TEST_PID);
    std::vector<FuseNode> infos = {{TEST_FILE_ID, TEST_FILE_NAME, 0, 100, 0, TEST_RECORD_ID, {}}};
    fuse_->SetProvider(TEST_USER_ID, nullptr, TEST_DATA_ID, infos, TEST_PID);
    struct stat stbuf;
    std::string path = "/" + std::to_string(TEST_DATA_ID) + "/" + std::to_string(TEST_RECORD_ID) + "/";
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
    int ret = PasteboardFuseManager::StatHandler("/999/888/", &stbuf, nullptr);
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
 * @tc.desc: should return -EISDIR when opening a recordId directory path
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, OpenHandler_RecordIdDir_001, TestSize.Level1)
{
    SetupAuthorizedContext(TEST_PID);
    struct fuse_file_info fi{};
    std::string path = "/" + std::to_string(TEST_DATA_ID) + "/" + std::to_string(TEST_RECORD_ID) + "/";
    int ret = PasteboardFuseManager::OpenHandler(path.c_str(), &fi);
    EXPECT_EQ(ret, -EISDIR);
}

// ===== ReaddirHandler PATH_RECORD_DIR Branch Tests =====

/**
 * @tc.name: ReaddirHandler_RecordIdDir_001
 * @tc.desc: should return 0 and list files when readdir on /<dataId>/<recordId>/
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
    std::string path = "/" + std::to_string(TEST_DATA_ID) + "/" + std::to_string(TEST_RECORD_ID) + "/";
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
    std::string path = "/999/888/";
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
    constexpr int32_t OTHER_PID = 5555;
    fuse_->authorizedPastePids_[TEST_USER_ID][TEST_PID] = static_cast<uid_t>(TEST_PID);
    fuse_->authorizedPastePids_[TEST_USER_ID][OTHER_PID] = static_cast<uid_t>(OTHER_PID);
    fuse_->authorizedPasteUids_[TEST_USER_ID].insert(static_cast<uid_t>(TEST_PID));
    fuse_->authorizedPasteUids_[TEST_USER_ID].insert(static_cast<uid_t>(OTHER_PID));
    fuse_->OnAppExit(TEST_PID, TEST_USER_ID);
    EXPECT_EQ(fuse_->authorizedPastePids_[TEST_USER_ID].count(TEST_PID), 0u);
    EXPECT_EQ(fuse_->authorizedPastePids_[TEST_USER_ID].count(OTHER_PID), 1u);
    EXPECT_EQ(fuse_->authorizedPasteUids_[TEST_USER_ID].count(static_cast<uid_t>(TEST_PID)), 0u);
    EXPECT_EQ(fuse_->authorizedPasteUids_[TEST_USER_ID].count(static_cast<uid_t>(OTHER_PID)), 1u);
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
    constexpr pid_t PID_ONE = 2001;
    constexpr pid_t PID_TWO = 2002;
    constexpr uid_t SHARED_UID = 3000;
    fuse_->authorizedPastePids_[TEST_USER_ID][PID_ONE] = SHARED_UID;
    fuse_->authorizedPastePids_[TEST_USER_ID][PID_TWO] = SHARED_UID;
    fuse_->authorizedPasteUids_[TEST_USER_ID].insert(SHARED_UID);
    fuse_->OnAppExit(PID_ONE, TEST_USER_ID);
    EXPECT_TRUE(fuse_->HasProvider(TEST_USER_ID));
    EXPECT_EQ(fuse_->authorizedPasteUids_[TEST_USER_ID].count(SHARED_UID), 1u);
    EXPECT_EQ(fuse_->authorizedPastePids_[TEST_USER_ID].count(PID_TWO), 1u);
    fuse_->OnAppExit(PID_TWO, TEST_USER_ID);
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
    // Slow mount simulates the storage manager IPC so the second caller surely
    // arrives while the first one is still mounting.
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
    // Wait until the first caller is inside the (slow) mount call, which means it
    // holds the lifecycle lock, so the second caller surely queues behind it.
    constexpr int32_t MOUNT_STARTED_WAIT_MS = 2000;
    for (int32_t waited = 0; mountCount->load() == 0 && waited < MOUNT_STARTED_WAIT_MS;
         waited += 5) {
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    // EXPECT (not ASSERT): a fatal failure returning here would destroy the joinable
    // thread below while it references locals, terminating the whole test binary.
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
    // The loop dies immediately without the kernel INIT handshake.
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
    // Inject a stale session whose loop died earlier.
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
    // Live-session reuse path: inject an initialized running session so concurrent
    // callers hit the early return without touching the mount interfaces.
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

    constexpr int32_t CALLER_COUNT = 4;
    std::vector<int32_t> results(CALLER_COUNT, -1);
    std::vector<std::thread> callers;
    for (int32_t i = 0; i < CALLER_COUNT; ++i) {
        callers.emplace_back([this, i, &results]() { results[i] = fuse_->OnGetData(TEST_USER_ID); });
    }
    for (auto &caller : callers) {
        caller.join();
    }
    for (int32_t i = 0; i < CALLER_COUNT; ++i) {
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
    // Wait until the mounter is inside the (slow) mount call, which means it holds
    // the lifecycle lock, so the stop request surely queues behind the mount.
    constexpr int32_t MOUNT_STARTED_WAIT_MS = 2000;
    for (int32_t waited = 0; mountCount->load() == 0 && waited < MOUNT_STARTED_WAIT_MS;
         waited += 5) {
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    // EXPECT (not ASSERT): a fatal failure returning here would destroy the joinable
    // thread below while it references locals, terminating the whole test binary.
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
    constexpr uint32_t ABSENT_DATA_ID = 999;
    std::string path = "/" + std::to_string(ABSENT_DATA_ID) + "/" + std::to_string(TEST_RECORD_ID) + "/";
    int ret = PasteboardFuseManager::ReaddirHandler(path.c_str(), nullptr,
        reinterpret_cast<void *>(&TestFiller), 0, nullptr, 0);
    EXPECT_EQ(ret, -ENOENT);
}

/**
 * @tc.name: ReaddirHandler_RecordIdDir_RecordIdNotFound_001
 * @tc.desc: ReaddirHandler on /<dataId>/<recordId>/ should return -ENOENT when fileInfos exist
 *           and dataId matches but recordId does not (new validation branch)
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardFuseManagerTest, ReaddirHandler_RecordIdDir_RecordIdNotFound_001, TestSize.Level1)
{
    SetupAuthorizedContext(TEST_PID);
    std::vector<FuseNode> infos = {{TEST_FILE_ID, TEST_FILE_NAME, 0, 100, 0, TEST_RECORD_ID, {}}};
    fuse_->SetProvider(TEST_USER_ID, nullptr, TEST_DATA_ID, infos, TEST_PID);
    constexpr uint32_t ABSENT_RECORD_ID = 888;
    std::string path = "/" + std::to_string(TEST_DATA_ID) + "/" + std::to_string(ABSENT_RECORD_ID) + "/";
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
    constexpr uint32_t ABSENT_DATA_ID = 999;
    std::string path = "/" + std::to_string(ABSENT_DATA_ID);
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
    constexpr uint32_t ABSENT_DATA_ID = 999;
    struct stat stbuf;
    std::string path = "/" + std::to_string(ABSENT_DATA_ID);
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
    constexpr uint32_t ABSENT_RECORD_ID = 888;
    struct stat stbuf;
    std::string path = "/" + std::to_string(TEST_DATA_ID) + "/" + std::to_string(ABSENT_RECORD_ID) + "/";
    int ret = PasteboardFuseManager::StatHandler(path.c_str(), &stbuf, nullptr);
    EXPECT_EQ(ret, -ENOENT);
}
} // namespace
