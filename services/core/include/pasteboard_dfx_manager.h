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

#ifndef PASTEBOARD_DFX_MANAGER_H
#define PASTEBOARD_DFX_MANAGER_H

#include <cstdint>
#include <string>
#include <vector>

namespace OHOS {
struct CommonInfo;
struct RadarReportInfo;
struct UeReportInfo;
} // namespace OHOS

namespace OHOS::MiscServices {
class PasteboardService;
class PasteData;
struct AppInfo;
struct HistoryInfo;

class PasteboardDfxManager {
public:
    explicit PasteboardDfxManager(PasteboardService &service);
    ~PasteboardDfxManager() = default;

    void InitializeDumpCommands();
    bool IsBlockedBySecurityGuard(PasteData &data, uint32_t tokenId);
    void ReportUeCopyEvent(PasteData &pasteData, int64_t dataSize, int32_t result);
    CommonInfo GetCommonState(int64_t dataSize);
    void SetRadarEvent(const AppInfo &appInfo, PasteData &data, bool isPeerOnline,
        RadarReportInfo &radarReportInfo, const std::string &peerNetId);
    void SetUeEvent(const AppInfo &appInfo, PasteData &data, bool isPeerOnline,
        UeReportInfo &ueReportInfo, const std::string &peerNetId);
    void ReportSetPasteDataRadar(const AppInfo &appInfo, PasteData &pasteData, int64_t dataSize);
    void SetPasteDataDot(PasteData &pasteData, const int32_t &userId);
    void GetPasteDataDot(PasteData &pasteData, const std::string &bundleName, const int32_t &userId);
    bool SetPasteboardHistory(HistoryInfo &info);
    int Dump(int fd, const std::vector<std::u16string> &args);
    static std::string GetTime();
    std::string DumpUserHistory(int32_t userId) const;
    std::string DumpHistory() const;
    std::string DumpUserData(int32_t userId);
    std::string DumpData();

private:
    PasteboardService &service_;
};
} // namespace OHOS::MiscServices
#endif // PASTEBOARD_DFX_MANAGER_H
