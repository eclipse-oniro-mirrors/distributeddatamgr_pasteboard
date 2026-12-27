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

#ifndef PASTEBOARD_DELAY_HANDLER_H
#define PASTEBOARD_DELAY_HANDLER_H

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "clip/clip_plugin.h"
#include "paste_data_info.h"

namespace OHOS::MiscServices {
class PasteboardService;
class PasteData;
class PasteDataRecord;
class PasteDataEntry;
struct AppInfo;

class PasteboardDelayHandler {
public:
    using Event = ClipPlugin::GlobalEvent;

    explicit PasteboardDelayHandler(PasteboardService &service);
    ~PasteboardDelayHandler() = default;

    void NotifyDelayGetterDied(int32_t userId);
    void NotifyEntryGetterDied(int32_t userId);
    void GetDelayPasteData(int32_t userId, PasteData &data);
    int32_t GetDelayPasteRecord(int32_t userId, PasteData &data);
    int32_t GetFullDelayPasteData(int32_t userId, PasteData &data);
    int32_t SyncDelayedData();
    int32_t GetLocalEntryValue(int32_t userId, PasteData &data, PasteDataRecord &record, PasteDataEntry &value);
    int32_t GetRemoteEntryValue(const AppInfo &appInfo, PasteData &data, PasteDataRecord &record,
        PasteDataEntry &entry);
    int32_t ProcessRemoteDelayUri(const std::string &deviceId, const AppInfo &appInfo,
        PasteData &data, PasteDataRecord &record, PasteDataEntry &entry);
    int32_t ProcessRemoteDelayHtml(const std::string &remoteDeviceId, const AppInfo &appInfo,
        const std::vector<uint8_t> &rawData, PasteData &data, PasteDataRecord &record, PasteDataEntry &entry);
    int32_t ProcessRemoteDelayHtmlInner(const std::string &remoteDeviceId, const AppInfo &appInfo,
        PasteData &tmpData, PasteData &data, PasteDataEntry &entry);
    int32_t GetDistributedDelayEntry(const Event &evt, uint32_t recordId, const std::string &utdId,
        std::vector<uint8_t> &rawData);
    int32_t ProcessDistributedDelayUri(int32_t userId, PasteData &data, PasteDataEntry &entry,
        uint32_t recordId, std::vector<uint8_t> &rawData);
    int32_t ProcessDistributedDelayHtml(PasteData &data, PasteDataEntry &entry, std::vector<uint8_t> &rawData);
    int32_t ProcessDistributedDelayEntry(PasteDataEntry &entry, std::vector<uint8_t> &rawData);
    int32_t GetDistributedDelayData(const Event &evt, uint8_t version, std::vector<uint8_t> &rawData);

private:
    PasteboardService &service_;
};
} // namespace OHOS::MiscServices
#endif // PASTEBOARD_DELAY_HANDLER_H
