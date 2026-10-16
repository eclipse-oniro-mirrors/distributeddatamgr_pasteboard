/*
 * Copyright (c) 2022 Huawei Device Co., Ltd.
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

#include <chrono>
#include <cinttypes>

#include "hitrace_meter.h"
#include "pasteboard_hilog.h"
#include "utils.h"

namespace OHOS::MiscServices {
using namespace std::chrono;
void SyncCallback::SyncCompleted(const std::map<std::string, Status> &results)
{
    uint64_t time = static_cast<uint64_t>(Utils::GetBootTimeMs());
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE,
        "Distributed_Clip Sync Completed seqId=%{public}u, time=%{public}" PRIu64, seqId_, time);
    result_.SetValue(results);
    if (isPreSync_ && distributedClip_) {
        distributedClip_->SendPreSyncFinishEvent(userId_, seqId_, deviceId_);
    }
}

SyncCallback::Status SyncCallback::GetSyncStatus()
{
    auto results = result_.GetValue();
    if (results.empty()) {
        return Status::TIME_OUT;
    }
    return results.begin()->second;
}
} // namespace OHOS::MiscServices
