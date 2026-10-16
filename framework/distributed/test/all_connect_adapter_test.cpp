/*
 * Copyright (c) 2025 Huawei Device Co., Ltd.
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

#include "account_test_common.h"
#include "all_connect_adapter.h"
#include "pasteboard_error.h"
#include "pasteboard_hilog.h"
 
namespace OHOS {
namespace MiscServices {
using namespace testing::ext;
using namespace testing;

class AllConnectAdapterTest : public testing::Test {
public:
    static void SetUpTestCase();
    static void TearDownTestCase();
    void SetUp();
    void TearDown();

private:
    static AllConnectAdapter *allConnect_;
};

AllConnectAdapter *AllConnectAdapterTest::allConnect_ = nullptr;

void AllConnectAdapterTest::SetUpTestCase(void)
{
    AccountSA::MockTokenId("pasteboard_service");
    allConnect_ = new AllConnectAdapter();
}

void AllConnectAdapterTest::TearDownTestCase(void)
{
    constexpr unsigned int TEAR_DOWN_SLEEP_SEC = 2;
    sleep(TEAR_DOWN_SLEEP_SEC);
    delete allConnect_;
    allConnect_ = nullptr;
}

void AllConnectAdapterTest::SetUp(void)
{
}

void AllConnectAdapterTest::TearDown(void)
{
}

/**
 * @tc.name: TestRegisterLifecycleCallback
 * @tc.number: test RegisterLifecycleCallback
 * @tc.desc:
 */
HWTEST_F(AllConnectAdapterTest, TestRegisterLifecycleCallback, TestSize.Level0)
{
    int32_t ret = allConnect_->RegisterLifecycleCallback();
    EXPECT_EQ(ret, AllConnectAdapter::ErrorCode::SUCCESS);
    sleep(2);
}

/**
 * @tc.name: TestBuildResourceRequest
 * @tc.number: test BuildResourceRequest
 * @tc.desc:
 */
HWTEST_F(AllConnectAdapterTest, TestBuildResourceRequest, TestSize.Level0)
{
    auto request = allConnect_->BuildResourceRequest();
    EXPECT_NE(request, nullptr);
    sleep(2);
}

/**
 * @tc.name: TestApplyAdvancedResource
 * @tc.number: test ApplyAdvancedResource
 * @tc.desc:
 */
HWTEST_F(AllConnectAdapterTest, TestApplyAdvancedResource001, TestSize.Level0)
{
    int32_t ret = allConnect_->ApplyAdvancedResource("");
    EXPECT_EQ(ret, static_cast<int32_t>(PasteboardError::INVALID_PARAM_ERROR));

    allConnect_->applying_.InsertOrAssign("1234", true);
    ret = allConnect_->ApplyAdvancedResource("1234");
    EXPECT_NE(ret, static_cast<int32_t>(PasteboardError::E_OK));
    allConnect_->applying_.Erase("1234");
}

/**
 * @tc.name: TestApplyAdvancedResource
 * @tc.number: test ApplyAdvancedResource
 * @tc.desc:
 */
HWTEST_F(AllConnectAdapterTest, TestApplyAdvancedResource002, TestSize.Level0)
{
    int32_t ret = allConnect_->ApplyAdvancedResource("");
    EXPECT_EQ(ret, static_cast<int32_t>(PasteboardError::INVALID_PARAM_ERROR));

    allConnect_->applyCallback_ = nullptr;
    allConnect_->applying_.InsertOrAssign("1234", true);
    ret = allConnect_->ApplyAdvancedResource("1234");
    EXPECT_NE(ret, static_cast<int32_t>(PasteboardError::E_OK));
    allConnect_->applying_.Erase("1234");
}

/**
 * @tc.name: TestApplyAdvancedResource
 * @tc.number: test ApplyAdvancedResource
 * @tc.desc:
 */
HWTEST_F(AllConnectAdapterTest, TestApplyAdvancedResource003, TestSize.Level0)
{
    allConnect_->applyCallback_ = nullptr;
    allConnect_->applying_.InsertOrAssign("1234", true);
    auto ret = allConnect_->ApplyAdvancedResource("1234");
    EXPECT_NE(ret, static_cast<int32_t>(PasteboardError::E_OK));
    allConnect_->applying_.Erase("1234");
}

/**
 * @tc.name: TestStop
 * @tc.number: test Stop
 * @tc.desc:
 */
HWTEST_F(AllConnectAdapterTest, TestStop, TestSize.Level0)
{
    int32_t ret = allConnect_->Stop("1234", "invalid", "Pasteboard", 0);
    EXPECT_EQ(ret, static_cast<int32_t>(PasteboardError::INVALID_PARAM_ERROR));

    ret = allConnect_->Stop("1234", "lifecycle", "invalid", 0);
    EXPECT_EQ(ret, static_cast<int32_t>(PasteboardError::INVALID_PARAM_ERROR));

    ret = allConnect_->Stop("1234", "lifecycle", "Pasteboard", 0);
    EXPECT_EQ(ret, static_cast<int32_t>(AllConnectAdapter::ErrorCode::SUCCESS));
}

/**
 * @tc.name: TestApplyResult
 * @tc.number: test ApplyResult
 * @tc.desc:
 */
HWTEST_F(AllConnectAdapterTest, TestApplyResult, TestSize.Level0)
{
    int32_t ret = allConnect_->ApplyResult("1234", "invalid", "", 0, 0);
    EXPECT_EQ(ret, static_cast<int32_t>(PasteboardError::INVALID_PARAM_ERROR));

    ret = allConnect_->ApplyResult("1234", "Pasteboard", "", 0, AllConnectAdapter::ErrorCode::APPLY_RESOURCE_PASS);
    EXPECT_EQ(ret, static_cast<int32_t>(PasteboardError::RESOURCE_APPLY_NOT_FIND));

    std::string reason = R"({"reason" : "PASS", "subcode" : 461570099})";
    ret = allConnect_->ApplyResult("1234", "Pasteboard", reason, 0,
        AllConnectAdapter::ErrorCode::APPLY_RESOURCE_PASS);
    EXPECT_EQ(ret, static_cast<int32_t>(PasteboardError::RESOURCE_APPLY_NOT_FIND));

    reason = R"({"reason" : "PASS", "subcode" : -1})";
    ret = allConnect_->ApplyResult("1234", "Pasteboard", reason, 0,
        AllConnectAdapter::ErrorCode::APPLY_RESOURCE_REJECT);
    EXPECT_EQ(ret, -1);
}

/**
 * @tc.name: TestPublishServiceState
 * @tc.number: test PublishServiceState
 * @tc.desc:
 */
HWTEST_F(AllConnectAdapterTest, TestPublishServiceState, TestSize.Level0)
{
    int32_t ret = allConnect_->PublishServiceState("1234", ClipPlugin::ServiceStatus::UNKNOWN);
    EXPECT_EQ(ret, static_cast<int32_t>(PasteboardError::INVALID_PARAM_ERROR));

    ret = allConnect_->PublishServiceState("1234", ClipPlugin::ServiceStatus::IDLE);
    EXPECT_EQ(ret, AllConnectAdapter::ErrorCode::SUCCESS);

    ret = allConnect_->PublishServiceState("1234", ClipPlugin::ServiceStatus::CONNECT_SUCC);
    EXPECT_EQ(ret, AllConnectAdapter::ErrorCode::SUCCESS);
}

/**
 * @tc.name: TestUnRegisterLifeCycleCallback
 * @tc.number: test UnRegisterLifeCycleCallback
 * @tc.desc:
 */
HWTEST_F(AllConnectAdapterTest, TestUnRegisterLifeCycleCallback, TestSize.Level0)
{
    int32_t ret = allConnect_->UnRegisterLifeCycleCallback();
    EXPECT_EQ(ret, AllConnectAdapter::ErrorCode::SUCCESS);
}
} // namespace MiscServices
} // namespace OHOS

