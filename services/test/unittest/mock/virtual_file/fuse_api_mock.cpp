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

#include "fuse_api_mock.h"

#include <atomic>
#include <cerrno>
#include <sys/eventfd.h>
#include <sys/syscall.h>
#include <unistd.h>

// Mock implementations of the libfuse C API; snake_case names are required.
// NOLINTBEGIN

static std::atomic<int32_t> g_eventfdFailCount{ 0 };

void SetFuseEventfdFailCount(int32_t count)
{
    g_eventfdFailCount.store(count);
}

// Symbol override for the libc eventfd(): same interposition technique as the
// libfuse mocks above, so CreateFuseSessionLocked can be driven into its
// wake-fd failure branch. Delegates to the real syscall when not forced.
int eventfd(unsigned int initval, int flags)
{
    if (g_eventfdFailCount.load() > 0) {
        g_eventfdFailCount.fetch_sub(1);
        errno = EINVAL;
        return -1;
    }
    return static_cast<int>(syscall(SYS_eventfd2, initval, static_cast<long>(flags)));
}

FuseApiMock::FuseApiMock()
{
    FuseApiMock::mock_ = this;
    mockContext_.pid = getpid();
}

FuseApiMock::~FuseApiMock()
{
    FuseApiMock::mock_ = nullptr;
}

FuseApiMock *FuseApiMock::GetMock()
{
    return FuseApiMock::mock_;
}

struct fuse *fuse_new(struct fuse_args *args, const struct fuse_operations *op, size_t op_size, void *user_data)
{
    auto mock = FuseApiMock::GetMock();
    if (mock == nullptr) {
        return nullptr;
    }
    return mock->fuse_new(args, op, op_size, user_data);
}

int fuse_mount(struct fuse *f, const char *mountpoint)
{
    auto mock = FuseApiMock::GetMock();
    if (mock == nullptr) {
        return 0;
    }
    return mock->fuse_mount(f, mountpoint);
}

void fuse_unmount(struct fuse *f)
{
    auto mock = FuseApiMock::GetMock();
    if (mock == nullptr) {
        return;
    }
    mock->fuse_unmount(f);
}

int fuse_loop_mt(struct fuse *f, struct fuse_loop_config *config)
{
    auto mock = FuseApiMock::GetMock();
    if (mock == nullptr) {
        return 0;
    }
    return mock->fuse_loop_mt(f, config);
}

struct fuse_loop_config *fuse_loop_cfg_create(void)
{
    auto mock = FuseApiMock::GetMock();
    if (mock == nullptr) {
        return nullptr;
    }
    return mock->fuse_loop_cfg_create();
}

void fuse_loop_cfg_set_max_threads(struct fuse_loop_config *config, unsigned int max_threads)
{
    auto mock = FuseApiMock::GetMock();
    if (mock == nullptr) {
        return;
    }
    mock->fuse_loop_cfg_set_max_threads(config, max_threads);
}

void fuse_loop_cfg_destroy(struct fuse_loop_config *config)
{
    auto mock = FuseApiMock::GetMock();
    if (mock == nullptr) {
        return;
    }
    mock->fuse_loop_cfg_destroy(config);
}

void fuse_destroy(struct fuse *f)
{
    auto mock = FuseApiMock::GetMock();
    if (mock == nullptr) {
        return;
    }
    mock->fuse_destroy(f);
}

void fuse_exit(struct fuse *f)
{
    auto mock = FuseApiMock::GetMock();
    if (mock == nullptr) {
        return;
    }
    mock->fuse_exit(f);
}

struct fuse_context *fuse_get_context(void)
{
    auto mock = FuseApiMock::GetMock();
    if (mock == nullptr) {
        return nullptr;
    }
    return mock->fuse_get_context();
}

int fuse_opt_add_arg(struct fuse_args *args, const char *arg)
{
    auto mock = FuseApiMock::GetMock();
    if (mock == nullptr) {
        return 0;
    }
    return mock->fuse_opt_add_arg(args, arg);
}

void fuse_opt_free_args(struct fuse_args *args)
{
    auto mock = FuseApiMock::GetMock();
    if (mock == nullptr) {
        return;
    }
    mock->fuse_opt_free_args(args);
}

int fuse_session_custom_io(struct fuse_session *se, void *io, size_t io_size, int fd)
{
    auto mock = FuseApiMock::GetMock();
    if (mock == nullptr) {
        return -1;
    }
    return mock->fuse_session_custom_io(se, io, io_size, fd);
}

int fuse_session_loop_mt(struct fuse_session *se, struct fuse_loop_config *config)
{
    auto mock = FuseApiMock::GetMock();
    if (mock == nullptr) {
        return -1;
    }
    return mock->fuse_session_loop_mt(se, config);
}

struct fuse_session *fuse_session_new(struct fuse_args *args, const struct fuse_lowlevel_ops *ops,
    size_t op_size, void *userdata)
{
    auto mock = FuseApiMock::GetMock();
    if (mock == nullptr) {
        return nullptr;
    }
    return mock->fuse_session_new(args, ops, op_size, userdata);
}

void fuse_session_destroy(struct fuse_session *se)
{
    auto mock = FuseApiMock::GetMock();
    if (mock == nullptr) {
        return;
    }
    mock->fuse_session_destroy(se);
}

void fuse_session_exit(struct fuse_session *se)
{
    auto mock = FuseApiMock::GetMock();
    if (mock == nullptr) {
        return;
    }
    mock->fuse_session_exit(se);
}

void fuse_loop_cfg_set_idle_threads(struct fuse_loop_config *config, unsigned int idle_threads)
{
    auto mock = FuseApiMock::GetMock();
    if (mock == nullptr) {
        return;
    }
    mock->fuse_loop_cfg_set_idle_threads(config, idle_threads);
}

void fuse_loop_cfg_set_clone_fd(struct fuse_loop_config *config, int clone_fd)
{
    FuseApiMock *mock = FuseApiMock::GetMock();
    if (mock == nullptr) {
        return;
    }
    mock->fuse_loop_cfg_set_clone_fd(config, clone_fd);
}

// ===== Lowlevel request/reply functions =====

void *fuse_req_userdata(struct fuse_req *req)
{
    FuseApiMock *mock = FuseApiMock::GetMock();
    if (mock == nullptr) {
        return nullptr;
    }
    return mock->fuse_req_userdata(req);
}

const struct fuse_ctx *fuse_req_ctx(struct fuse_req *req)
{
    FuseApiMock *mock = FuseApiMock::GetMock();
    if (mock == nullptr) {
        return nullptr;
    }
    return mock->fuse_req_ctx(req);
}

void fuse_reply_entry(struct fuse_req *req, const struct fuse_entry_param *e)
{
    FuseApiMock *mock = FuseApiMock::GetMock();
    if (mock == nullptr) {
        return;
    }
    mock->fuse_reply_entry(req, e);
}

void fuse_reply_err(struct fuse_req *req, int err)
{
    FuseApiMock *mock = FuseApiMock::GetMock();
    if (mock == nullptr) {
        return;
    }
    mock->fuse_reply_err(req, err);
}

void fuse_reply_attr(struct fuse_req *req, const struct stat *attr, double timeout)
{
    FuseApiMock *mock = FuseApiMock::GetMock();
    if (mock == nullptr) {
        return;
    }
    mock->fuse_reply_attr(req, attr, timeout);
}

void fuse_reply_open(struct fuse_req *req, const struct fuse_file_info *fi)
{
    FuseApiMock *mock = FuseApiMock::GetMock();
    if (mock == nullptr) {
        return;
    }
    mock->fuse_reply_open(req, fi);
}

void fuse_reply_buf(struct fuse_req *req, const char *buf, size_t size)
{
    FuseApiMock *mock = FuseApiMock::GetMock();
    if (mock == nullptr) {
        return;
    }
    mock->fuse_reply_buf(req, buf, size);
}

void fuse_reply_none(struct fuse_req *req)
{
    FuseApiMock *mock = FuseApiMock::GetMock();
    if (mock == nullptr) {
        return;
    }
    mock->fuse_reply_none(req);
}

size_t fuse_add_direntry(struct fuse_req *req, char *buf, size_t bufsize,
    const char *name, const struct stat *stbuf, off_t off)
{
    FuseApiMock *mock = FuseApiMock::GetMock();
    if (mock == nullptr) {
        return 0;
    }
    return mock->fuse_add_direntry(req, buf, bufsize, name, stbuf, off);
}
// NOLINTEND
