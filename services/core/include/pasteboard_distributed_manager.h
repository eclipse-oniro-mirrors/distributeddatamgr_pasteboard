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

#ifndef PASTEBOARD_DISTRIBUTED_MANAGER_H
#define PASTEBOARD_DISTRIBUTED_MANAGER_H

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "clip/clip_plugin.h"

namespace OHOS::MiscServices {
class PasteboardService;
class PasteData;
struct PasteDateResult;
class Event;

class PasteboardDistributedManager {
public:
    explicit PasteboardDistributedManager(PasteboardService &service);
    ~PasteboardDistributedManager() = default;

    void HandleWifiOffAndClearDistributedEvent(int32_t userId);
    std::pair<int32_t, ClipPlugin::GlobalEvent> GetValidDistributeEvent(int32_t user);
    int32_t GetRemoteMimeTypes(std::vector<std::string> &mimeTypes, const ClipPlugin::GlobalEvent &event);
    bool HasRemoteDataType(const std::string &mimeType, const ClipPlugin::GlobalEvent &event);
    std::vector<std::string> GetLocalMimeTypes();
    bool HasLocalDataType(const std::string &mimeType, uint32_t tokenId, int32_t userId);
    std::pair<std::shared_ptr<PasteData>, PasteDateResult> GetDistributedData(
        const ClipPlugin::GlobalEvent &event, int32_t user);
    bool IsConstraintEnabled(int32_t user);
    bool IsDisallowDistributed();
    bool IsNeedLink(PasteData &data);
    bool SetDistributedData(int32_t user, PasteData &data);
    bool SetCurrentDistributedData(PasteData &data, ClipPlugin::GlobalEvent event);
    bool SetCurrentData();
    std::shared_ptr<ClipPlugin> GetClipPlugin();
    void CleanDistributedData(int32_t user);
    bool IsValidCurrentEvent();
    void CloseDistributedStore(int32_t user, bool isNeedClear);
    void OnConfigChange(bool isOn);
    void OnConfigChangeInner(bool isOn);
    void ChangeStoreStatus(int32_t userId);
    std::function<void(const Event &)> RemotePasteboardChange();
    std::vector<uint8_t> EncodeMimeTypes(const std::vector<std::string> &mimeTypes);
    std::vector<std::string> DecodeMimeTypes(const std::vector<uint8_t> &rawData);

private:
    PasteboardService &service_;
};
} // namespace OHOS::MiscServices
#endif // PASTEBOARD_DISTRIBUTED_MANAGER_H
