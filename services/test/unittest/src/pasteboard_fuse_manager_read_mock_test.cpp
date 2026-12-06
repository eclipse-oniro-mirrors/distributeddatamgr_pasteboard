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
#include "pasteboard_fuse_manager_mock_test_common.h"

namespace {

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

} // namespace
