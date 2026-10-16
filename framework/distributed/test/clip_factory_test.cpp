/*
 * Copyright (c) Huawei Technologies Co., Ltd. 2023-2023. All rights reserved.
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

#include <cstdint>
#include <gtest/gtest.h>

#include "clip_factory.h"
#include "pasteboard_hilog.h"
#include "clip/clip_plugin.h"

namespace OHOS::MiscServices {
using namespace testing::ext;
using namespace testing;
class ClipFactoryTest : public testing::Test {
public:
    static void SetUpTestCase();
    static void TearDownTestCase();
    void SetUp();
    void TearDown();
};

void ClipFactoryTest::SetUpTestCase(void)
{
    PASTEBOARD_HILOGD(PASTEBOARD_MODULE_SERVICE, "SetUpTestCase");
}

void ClipFactoryTest::TearDownTestCase(void)
{
    PASTEBOARD_HILOGD(PASTEBOARD_MODULE_SERVICE, "TearDownTestCase");
}

void ClipFactoryTest::SetUp(void)
{
    PASTEBOARD_HILOGD(PASTEBOARD_MODULE_SERVICE, "SetUp");
}

void ClipFactoryTest::TearDown(void)
{
    PASTEBOARD_HILOGD(PASTEBOARD_MODULE_SERVICE, "TearDown");
}

/**
 * @tc.name: Destory001
 * @tc.desc: destory plugin
 * @tc.type: FUNC
 */
HWTEST_F(ClipFactoryTest, Destroy001, TestSize.Level0)
{
    PASTEBOARD_HILOGD(PASTEBOARD_MODULE_SERVICE, "Destroy001, start");
    ClipFactory clipFactory;
    ClipPlugin *plugin = nullptr;
    auto result = clipFactory.Destroy(plugin);
    ASSERT_TRUE(result);
    PASTEBOARD_HILOGD(PASTEBOARD_MODULE_SERVICE, "Destroy001, end");
}

/**
 * @tc.name: Destroy002
 * @tc.desc: Destroy plugin
 * @tc.type: FUNC
 */
HWTEST_F(ClipFactoryTest, Destroy002, TestSize.Level0)
{
    PASTEBOARD_HILOGD(PASTEBOARD_MODULE_SERVICE, "Destroy002, start");
    ClipFactory clipFactory;
    clipFactory.Create();
    ClipPlugin *plugin = nullptr;
    auto result = clipFactory.Destroy(plugin);
    ASSERT_FALSE(result);
    PASTEBOARD_HILOGD(PASTEBOARD_MODULE_SERVICE, "Destroy002, end");
}
} // namespace OHOS::MiscServices