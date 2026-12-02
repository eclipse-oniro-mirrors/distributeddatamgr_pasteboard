/*
 * Copyright (c) 2023-2026 Huawei Device Co., Ltd.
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
#include "clip_para.h"

#include <chrono>
#include <gtest/gtest.h>

namespace OHOS::MiscServices {
using namespace testing::ext;
using namespace std::chrono;
using namespace OHOS::MiscServices;
class ClipParaTest : public testing::Test {
public:
    static void SetUpTestCase(void);
    static void TearDownTestCase(void);
    void SetUp();
    void TearDown();
};

void ClipParaTest::SetUpTestCase(void)
{
}

void ClipParaTest::TearDownTestCase(void)
{
}

void ClipParaTest::SetUp(void)
{
}

void ClipParaTest::TearDown(void)
{
    ClipPara::GetInstance().InitMemberVariable();
}

/**
 * @tc.name: InitMemberVariable_001
 * @tc.desc: Init Member Variable
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(ClipParaTest, InitMemberVariable_001, TestSize.Level0)
{
    ClipPara::GetInstance().InitMemberVariable();
    auto remoteExpiration = ClipPara::GetInstance().GetRemoteExpiration();
    ASSERT_TRUE(remoteExpiration == 0);
}

/**
 * @tc.name: LocalExpiration_001
 * @tc.desc: test LocalExpiration
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(ClipParaTest, LocalExpiration_001, TestSize.Level0)
{
    ClipPara::GetInstance().InitMemberVariable();
    uint64_t localExpiration = 10000;
    ClipPara::GetInstance().SetLocalExpiration(localExpiration);
    auto ret = ClipPara::GetInstance().GetLocalExpiration();
    ASSERT_TRUE(ret == localExpiration);
}

/**
 * @tc.name: RemoteExpiration_001
 * @tc.desc: test RemoteExpiration
 * @tc.type: FUNC
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(ClipParaTest, RemoteExpiration_001, TestSize.Level0)
{
    ClipPara::GetInstance().InitMemberVariable();
    uint64_t remoteExpiration = 10000;
    ClipPara::GetInstance().SetRemoteExpiration(remoteExpiration);
    auto ret = ClipPara::GetInstance().GetRemoteExpiration();
    ASSERT_TRUE(ret == remoteExpiration);
}
}