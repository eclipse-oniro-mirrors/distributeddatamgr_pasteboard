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
#include "sync_callback.h"

#include <gtest/gtest.h>

namespace OHOS::MiscServices {
using namespace testing::ext;
using namespace testing;
using namespace std;
using Status = DistributedKv::Status;
class SyncCallbackTest : public ::testing::Test {
public:
    void SetUp();
    void TearDown();
    SyncCallback* callback;
};

void SyncCallbackTest::SetUp()
{
    uint32_t seqId = 0;
    uint32_t interval = 0;
    callback = new SyncCallback(seqId, interval);
}

void SyncCallbackTest::TearDown()
{
    delete callback;
    callback = nullptr;
}
/**
 * @tc.name  : SyncCallbackTest001
 * @tc.desc  : Test when results are empty, GetSyncStatus should return TIME_OUT
 */
HWTEST_F(SyncCallbackTest, SyncCallbackTest001, TestSize.Level0)
{
    ASSERT_TRUE(callback != nullptr);
    callback->SyncCompleted(std::map<std::string, Status>());
    SyncCallback::Status status = callback->GetSyncStatus();
    EXPECT_EQ(status, Status::TIME_OUT);
}

/**
 * @tc.name  : SyncCallbackTest002
 * @tc.desc  : Test when results are not empty, GetSyncStatus should return the first element's value
 */
HWTEST_F(SyncCallbackTest, SyncCallbackTest002, TestSize.Level0)
{
    std::map<std::string, Status> results;
    results["key"] = Status::SUCCESS;
    ASSERT_TRUE(callback != nullptr);
    callback->SyncCompleted(results);
    SyncCallback::Status status = callback->GetSyncStatus();
    EXPECT_EQ(status, Status::SUCCESS);
}
}