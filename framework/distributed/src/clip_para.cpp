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
#include "pasteboard_hilog.h"
#include "utils.h"

namespace OHOS {
namespace MiscServices {
using namespace std::chrono;

ClipPara::ClipPara()
{
}

ClipPara &ClipPara::GetInstance()
{
    static ClipPara instance;
    return instance;
}

void ClipPara::InitMemberVariable()
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "InitMemberVariable");
    sendInformation_ = nullptr;
    remoteExpiration_ = 0;
    lastSyncNetworkId_ = "";
    isPullEvent_ = false;
    isPullEventResult_ = false;
    isPasted_ = false;
    activeSync_ = false;
    frameNum_ = 0;
}

uint64_t ClipPara::GetLocalExpiration()
{
    return localExpiration_.load();
}

uint64_t ClipPara::GetRemoteExpiration()
{
    return remoteExpiration_;
}

bool ClipPara::GetPullEvent()
{
    return isPullEvent_.load();
}

void ClipPara::SetLastLocalSyncKey(const std::string &lastSyncKey)
{
    std::lock_guard<decltype(mutex_)> lockGuard(mutex_);
    lastLocalSyncKey_ = lastSyncKey;
}

void ClipPara::SetLastRemoteSyncKey(const std::string lastRemoteSyncKey)
{
    lastRemoteSyncKey_ = lastRemoteSyncKey;
}

void ClipPara::SetLastSyncNetworkId(const std::string lastSyncNetworkId)
{
    lastSyncNetworkId_ = lastSyncNetworkId;
}

void ClipPara::SetLocalExpiration(uint64_t expiration)
{
    localExpiration_.store(expiration);
}

void ClipPara::SetRemoteExpiration(uint64_t remoteExpiration)
{
    remoteExpiration_.store(remoteExpiration);
}

void ClipPara::SetSendInformation(const ClipPara::SendInformation &senderInformation)
{
    sendInformation_ = std::make_shared<ClipPara::SendInformation>(senderInformation);
}

void ClipPara::SetPullEvent(const bool isPullEvent)
{
    isPullEvent_.store(isPullEvent);
}

void ClipPara::SetPasted(const bool isPasted)
{
    isPasted_.store(isPasted);
}

void ClipPara::SetFrameNum(uint8_t frameNum)
{
    frameNum_.store(frameNum);
}
} // namespace MiscServices
} // namespace OHOS