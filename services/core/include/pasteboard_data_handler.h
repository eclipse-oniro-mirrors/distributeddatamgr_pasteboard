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

#ifndef PASTEBOARD_DATA_HANDLER_H
#define PASTEBOARD_DATA_HANDLER_H

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "ipasteboard_delay_getter.h"
#include "ipasteboard_entry_getter.h"
#include "ipasteboard_fuse_getter.h"
#include "paste_data_info.h"
#include "pasteboard_event_common.h"
#include "pasteboard_pattern.h"
#include "pasteboard_virtual_entry.h"

namespace OHOS::MiscServices {
class PasteboardService;
struct AppInfo;

class PasteboardDataHandler {
public:
    explicit PasteboardDataHandler(PasteboardService &service);
    ~PasteboardDataHandler() = default;

    int32_t Clear(int32_t userId);
    int32_t GetChangeCount(uint32_t &changeCount);
    int32_t GetRecordValueByType(int32_t userId, uint32_t dataId, uint32_t recordId, int64_t &rawDataSize,
        std::vector<uint8_t> &buffer, int &fd);
    int32_t GetPasteData(int32_t userId, int &fd, int64_t &size, std::vector<uint8_t> &rawData,
        uint32_t pasteSeqId, int32_t &syncTime, int32_t &realErrCode);
    int32_t SetPasteData(int32_t userId, int fd, int64_t memSize, const std::vector<uint8_t> &buffer,
        const sptr<IPasteboardDelayGetter> &delayGetter, const sptr<IPasteboardEntryGetter> &entryGetter);
    int32_t SetPasteDataDelayData(int32_t userId, int fd, int64_t memSize, const std::vector<uint8_t> &buffer,
        const sptr<IPasteboardDelayGetter> &delayGetter);
    int32_t SetPasteDataEntryData(int32_t userId, int fd, int64_t memSize, const std::vector<uint8_t> &buffer,
        const sptr<IPasteboardEntryGetter> &entryGetter);
    int32_t SetPasteDataOnly(
        int32_t userId, int fd, int64_t memSize, const std::vector<uint8_t> &buffer);
    int32_t SetPasteDataVirtualFile(int32_t userId, int fd, int64_t memSize,
        const std::vector<uint8_t> &buffer, const sptr<IPasteboardFuseGetter> &fuseGetter);
    int32_t GetMimeTypes(std::vector<std::string> &funcResult);
    int32_t GetPasteDataInfo(PasteDataInfo &pasteDataInfo);
    int32_t HasDataType(const std::string &mimeType, bool &funcResult);
    int32_t HasUtdType(const std::string &utdType, bool &funcResult);
    int32_t DetectPatterns(
        const std::vector<Pattern> &patternsToCheck, std::vector<Pattern>& funcResult);
    int32_t GetDataSource(std::string &bundleName);
    int32_t ShowProgress(const std::string &progressKey, const sptr<IRemoteObject> &observer);
    int32_t ShowToast(const std::string &appName, int32_t userId, int32_t displayId);

    int32_t ClearInner(const AppInfo &appInfo);
    void IncreaseChangeCount(int32_t userId);
    int32_t GetRecordValueByTypeInner(const AppInfo &appInfo, uint32_t dataId,
        uint32_t recordId, int64_t &rawDataSize, std::vector<uint8_t> &buffer, int &fd);
    int32_t GetRecordValueByType(int64_t &rawDataSize, std::vector<uint8_t> &buffer, int &fd,
        const PasteDataEntry &entryValue);
    int32_t GetRecordValueByType(uint32_t dataId, uint32_t recordId, PasteDataEntry &value);
    int32_t GetRecordValueByType(const AppInfo &appInfo, uint32_t dataId, uint32_t recordId,
        PasteDataEntry &value);
    int32_t FindRecordEntry(std::shared_ptr<PasteData> data, uint32_t recordId, const std::string &utdId,
        std::shared_ptr<PasteDataRecord> &record, std::shared_ptr<PasteDataEntry> &entry, bool &isRemoteData);
    int32_t ProcessDelayHtmlEntry(PasteData &data, const AppInfo &targetAppInfo, PasteDataEntry &entry);
    int32_t PostProcessDelayHtmlEntry(PasteData &data, const AppInfo &targetAppInfo, PasteDataEntry &entry);
    static void SetLocalPasteFlag(bool isCrossPaste, uint32_t tokenId, PasteData &pasteData);
    bool WriteRawData(const void *data, int64_t size, int &serFd);
    int32_t GetPasteDataInner(const AppInfo &appInfo, int &fd, int64_t &size,
        std::vector<uint8_t> &rawData, const std::string &pasteId, int32_t &syncTime, UeReportInfo &ueReportInfo);
    void HandleDelayDataAndFuse(const AppInfo &appInfo, const PasteData &data);
    int32_t DealData(int &fd, int64_t &size, std::vector<uint8_t> &rawData, PasteData &data);
    int32_t GetDataTokenId(PasteData &pasteData);
    int32_t SaveData(const AppInfo &appInfo, PasteData &pasteData, int64_t dataSize,
        const sptr<IPasteboardDelayGetter> delayGetter = nullptr,
        const sptr<IPasteboardEntryGetter> entryGetter = nullptr);
    void ClearAgedData(int32_t userId);
    void SetDataExpirationTimer(int32_t userId);
    void SetPasteDataInfo(PasteData &pasteData, const AppInfo &appInfo);
    void HandleDelayDataAndRecord(PasteData &pasteData,
        const sptr<IPasteboardDelayGetter> delayGetter,
        const sptr<IPasteboardEntryGetter> entryGetter, const AppInfo &appInfo);
    bool IsBasicType(const std::string &mimeType);
    bool HasDataType(const std::string &mimeType);
    bool HasUtdType(const std::string &utdType);
    void CloseSharedMemFd(int fd);
    int32_t WritePasteData(
        int fd, int64_t rawDataSize, const std::vector<uint8_t> &buffer, PasteData &pasteData, bool &hasData);
    int32_t SetPasteDataInner(const AppInfo &appInfo, int fd, int64_t rawDataSize,
        const std::vector<uint8_t> &buffer, const sptr<IPasteboardDelayGetter> &delayGetter,
        const sptr<IPasteboardEntryGetter> &entryGetter);
    int32_t SetPasteDataOnlyInner(const AppInfo &appInfo, int fd, int64_t rawDataSize,
        const std::vector<uint8_t> &buffer);
    int32_t SetPasteDataDelayDataInner(const AppInfo &appInfo, int fd,
        int64_t rawDataSize, const std::vector<uint8_t> &buffer, const sptr<IPasteboardDelayGetter> &delayGetter);
    int32_t SetPasteDataEntryDataInner(const AppInfo &appInfo, int fd,
        int64_t rawDataSize, const std::vector<uint8_t> &buffer, const sptr<IPasteboardEntryGetter> &entryGetter);
    void RemovePasteData(int32_t userId);
    bool ProcessVirtualFileEntries(PasteDataRecord &record, uint32_t dataId,
        size_t &virtualFileCount, bool &limitReached);
    void HandleVirtualFile(PasteData &pasteData, const sptr<IPasteboardFuseGetter> &fuseGetter,
        const AppInfo &appInfo, pid_t copierPid);
    std::vector<FuseNode> CollectFuseNodeTrees(const PasteData &pasteData,
        const sptr<IPasteboardFuseGetter> &fuseGetter, const AppInfo &appInfo, uint32_t dataId,
        size_t virtualFileCount, pid_t copierPid);
    std::shared_ptr<FuseNode> BuildFuseNodeTree(const std::shared_ptr<PasteDataEntry> &entry,
        const sptr<IPasteboardFuseGetter> &fuseGetter, const AppInfo &appInfo,
        uint32_t dataId, uint32_t recordId);
    std::string GenerateVirtualUri(uint32_t dataId, uint32_t recordId, const std::string &fileName);
    bool HasVirtualFileData();

private:
    PasteboardService &service_;
};
} // namespace OHOS::MiscServices
#endif // PASTEBOARD_DATA_HANDLER_H
