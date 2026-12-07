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

#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

// Single-TU inclusion of the production implementation so the anonymous-namespace
// CapiFuseGetter can be constructed directly. This target must NOT link libpasteboard.
// -Wheader-hygiene fires on the production TU's global using-directive when it is
// pulled in via #include; scope the suppression to this include only.
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wheader-hygiene"
#include "../src/oh_pasteboard_virtual_file.cpp"
#pragma clang diagnostic pop

#include "pasteboard_error.h"

using namespace testing::ext;
using namespace OHOS::MiscServices;

namespace {
constexpr uint32_t TEST_READ_LENGTH = 16;
const std::string TEST_FILE_ID = "file_001";

class PasteboardVirtualFileCapiTest : public testing::Test {
public:
    static void SetUpTestCase(void) {}
    static void TearDownTestCase(void) {}
    void SetUp() {}
    void TearDown() {}
};

// Reports more bytes than requested without actually writing past the buffer:
// only the reported count is inflated, so the guard is exercised memory-safely.
static int OverReadCallback(void *context, const char *id, int64_t offset, uint32_t length,
    uint8_t *data, uint32_t *bytesRead)
{
    (void)context;
    (void)id;
    (void)offset;
    (void)data;
    *bytesRead = length + 1;
    return 0;
}

static int ShortReadCallback(void *context, const char *id, int64_t offset, uint32_t length,
    uint8_t *data, uint32_t *bytesRead)
{
    (void)context;
    (void)id;
    (void)offset;
    uint32_t shortLen = length > 4 ? length - 4 : 0;
    for (uint32_t i = 0; i < shortLen; i++) {
        data[i] = 0xAB;
    }
    *bytesRead = shortLen;
    return 0;
}

static int ExactReadCallback(void *context, const char *id, int64_t offset, uint32_t length,
    uint8_t *data, uint32_t *bytesRead)
{
    (void)context;
    (void)id;
    (void)offset;
    for (uint32_t i = 0; i < length; i++) {
        data[i] = 0xCD;
    }
    *bytesRead = length;
    return 0;
}

/**
 * @tc.name: CapiFuseGetter_OnRead_BytesReadExceedsLength_001
 * @tc.desc: OnRead should fail when the callback reports more bytes than requested
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardVirtualFileCapiTest, CapiFuseGetter_OnRead_BytesReadExceedsLength_001, TestSize.Level1)
{
    OH_UDMF_VirtualFileCallbacks callbacks = {};
    callbacks.onRead = OverReadCallback;
    auto getter = sptr<CapiFuseGetter>::MakeSptr(&callbacks, nullptr, nullptr);
    ASSERT_NE(getter, nullptr);
    std::vector<uint8_t> data;
    int32_t ret = getter->OnRead(0, TEST_FILE_ID, 0, static_cast<int32_t>(TEST_READ_LENGTH), data);
    EXPECT_EQ(ret, static_cast<int32_t>(PasteboardError::INVALID_RETURN_VALUE_ERROR));
    EXPECT_TRUE(data.empty());
}

/**
 * @tc.name: CapiFuseGetter_OnRead_ShortRead_Succeeds_001
 * @tc.desc: OnRead should succeed with the short byte count when the callback returns fewer bytes
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardVirtualFileCapiTest, CapiFuseGetter_OnRead_ShortRead_Succeeds_001, TestSize.Level1)
{
    OH_UDMF_VirtualFileCallbacks callbacks = {};
    callbacks.onRead = ShortReadCallback;
    auto getter = sptr<CapiFuseGetter>::MakeSptr(&callbacks, nullptr, nullptr);
    ASSERT_NE(getter, nullptr);
    std::vector<uint8_t> data;
    int32_t ret = getter->OnRead(0, TEST_FILE_ID, 0, static_cast<int32_t>(TEST_READ_LENGTH), data);
    EXPECT_EQ(ret, 0);
    ASSERT_EQ(data.size(), static_cast<size_t>(TEST_READ_LENGTH - 4));
    EXPECT_EQ(data[0], 0xAB);
}

/**
 * @tc.name: CapiFuseGetter_OnRead_ExactRead_Succeeds_001
 * @tc.desc: OnRead should succeed with the full byte count when the callback fills the request
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardVirtualFileCapiTest, CapiFuseGetter_OnRead_ExactRead_Succeeds_001, TestSize.Level1)
{
    OH_UDMF_VirtualFileCallbacks callbacks = {};
    callbacks.onRead = ExactReadCallback;
    auto getter = sptr<CapiFuseGetter>::MakeSptr(&callbacks, nullptr, nullptr);
    ASSERT_NE(getter, nullptr);
    std::vector<uint8_t> data;
    int32_t ret = getter->OnRead(0, TEST_FILE_ID, 0, static_cast<int32_t>(TEST_READ_LENGTH), data);
    EXPECT_EQ(ret, 0);
    ASSERT_EQ(data.size(), static_cast<size_t>(TEST_READ_LENGTH));
    EXPECT_EQ(data[0], 0xCD);
}
} // namespace
