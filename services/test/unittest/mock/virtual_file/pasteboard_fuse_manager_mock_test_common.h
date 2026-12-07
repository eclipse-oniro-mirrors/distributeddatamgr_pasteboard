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
#ifndef PASTEBOARD_FUSE_MANAGER_MOCK_TEST_COMMON_H
#define PASTEBOARD_FUSE_MANAGER_MOCK_TEST_COMMON_H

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

namespace {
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
        // Simulates a slow provider (e.g. the copy app whose worker thread is blocked in
        // clearSync and cannot run the cancel callback promptly).
        if (onCancelSleepMs_.load() > 0) {
            std::this_thread::sleep_for(std::chrono::milliseconds(onCancelSleepMs_.load()));
        }
        lastCancelRecordId_ = recordId;
        lastCancelIds_ = idList;
        cancelCalls_.emplace_back(recordId, idList);
        cancelCalled_ = true;
        // Written last with release semantics: WaitForCancelCalls polls this counter with
        // acquire semantics, so all field writes above are visible once the count is seen.
        cancelCount_.fetch_add(1, std::memory_order_release);
        return cancelRet_;
    }

    std::vector<uint8_t> readData_{1, 2, 3, 4, 5};
    int32_t readRet_ = 0;
    FuseFileStat stat_{};
    int32_t statRet_ = 0;
    int32_t cancelRet_ = 0;
    bool cancelCalled_ = false;
    // Slow-provider knob for the async-cancel tests: OnCancel parks this long before
    // recording the call.
    std::atomic<int32_t> onCancelSleepMs_{0};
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
    // OnCancel forensics: total calls (atomic, written last in OnCancel as the polling
    // barrier for the async notification), last call's fields, and the full call log
    // as (recordId, idList) pairs, for notify-trigger assertions.
    std::atomic<int32_t> cancelCount_{0};
    uint32_t lastCancelRecordId_ = 0;
    std::vector<std::string> lastCancelIds_;
    std::vector<std::pair<uint32_t, std::vector<std::string>>> cancelCalls_;
};

// Reset per test by PasteboardFuseManagerTest::SetUp; incremented by CountingFiller
// (both live in pasteboard_fuse_manager_mock_test.cpp with the readdir tests).
static int g_testFillerCount = 0;

// The provider cancel notification runs on a detached worker thread, so tests must poll
// for the OnCancel calls instead of asserting right after the trigger. Returns true once
// the mock has recorded expectedCount calls, false on timeout.
inline bool WaitForCancelCalls(const MockFuseGetter &getter, int32_t expectedCount, int32_t timeoutMs = 5000)
{
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
    while (std::chrono::steady_clock::now() < deadline) {
        if (getter.cancelCount_.load(std::memory_order_acquire) >= expectedCount) {
            return true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(PARK_INTERVAL_MS));
    }
    return getter.cancelCount_.load(std::memory_order_acquire) >= expectedCount;
}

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

} // namespace

#endif // PASTEBOARD_FUSE_MANAGER_MOCK_TEST_COMMON_H
