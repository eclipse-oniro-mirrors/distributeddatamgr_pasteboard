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

#ifndef PASTEBOARD_REMOTE_DATA_MANAGER_H
#define PASTEBOARD_REMOTE_DATA_MANAGER_H

#include <atomic>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <utility>

#include "clip/clip_plugin.h"
#include "common/block_object.h"
#include "common/concurrent_map.h"

namespace OHOS::MiscServices {
class PasteboardService;
class PasteData;
struct AppInfo;
struct PasteDateTime;

class PasteboardRemoteDataManager {
public:
    explicit PasteboardRemoteDataManager(PasteboardService &service);
    ~PasteboardRemoteDataManager() = default;

    using Event = ClipPlugin::GlobalEvent;

    class RemoteDataTaskManager {
    public:
        struct TaskContext {
            std::atomic<bool> pasting_ = false;
            ConcurrentMap<uint32_t, std::shared_ptr<BlockObject<bool>>> getDataBlocks_;
            std::shared_ptr<PasteDateTime> data_;
        };
        using DataTask = std::pair<std::shared_ptr<TaskContext>, bool>;
        DataTask GetRemoteDataTask(const Event &event);
        bool IsRemoteDataPasting(const Event &event);
        bool HasRunningTask();
        void Notify(const Event &event, std::shared_ptr<PasteDateTime> data);
        void ClearRemoteDataTask(const Event &event);
        std::shared_ptr<PasteDateTime> WaitRemoteData(const Event &event);

    private:
        std::atomic<uint32_t> mapKey_ = 0;
        std::mutex mutex_;
        std::map<std::string, std::shared_ptr<TaskContext>> dataTasks_;
    };

    int32_t GetData(const AppInfo &appInfo, PasteData &data, int32_t &syncTime, bool &isPeerOnline,
        std::string &peerNetId, std::string &peerUdid);
    void HandleNotificationsAndStatusChecks(const AppInfo &appInfo,
        const PasteData &data, const std::string &peerNetId, bool &isPeerOnline);
    void PublishServiceState(const PasteData &data, int32_t syncTime,
        const std::string &peerNetId, std::shared_ptr<BlockObject<int32_t>> pasteBlock);
    void HandleGetDataError(int32_t result, std::shared_ptr<BlockObject<int32_t>> pasteBlock,
        const std::string &deviceId, const std::string &pasteId);
    int32_t GetRemoteData(int32_t userId, const Event &event, PasteData &data, int32_t &syncTime);
    int32_t GetRemotePasteData(int32_t userId, const Event &event, PasteData &data, int32_t &syncTime);
    int32_t GetLocalData(const AppInfo &appInfo, PasteData &data);
    void UpdateClipOnRead(int32_t userId, const PasteData &data,
        const std::string &originBundleName, uint64_t startTime, uint64_t curTime);
    void EstablishP2PLink(const std::string &networkId, const std::string &pasteId);
    bool IsContainUri(const Event &evt);
    std::shared_ptr<BlockObject<int32_t>> EstablishP2PLinkTask(
        const std::string &pasteId, const ClipPlugin::GlobalEvent &event);
    void CloseP2PLink(const std::string &networkId);
    int32_t PasteStart(const std::string &pasteId);
    int32_t PasteComplete(const std::string &deviceId, const std::string &pasteId);
    int32_t GetRemoteDeviceName(std::string &deviceName, bool &isRemote);
    int32_t HasPasteData(bool &funcResult);
    bool HasPasteData();
    bool HasRemoteUri(std::shared_ptr<PasteData> data);
    int32_t HasRemoteData(bool &funcResult);
    bool HasRemoteData();
    int32_t IsRemoteData(bool &funcResult);
    bool IsRemoteData();
    void PreEstablishP2PLinkCallback(const std::string &networkId, ClipPlugin *clipPlugin);
    void PreSyncRemotePasteboardData();
    void PreSyncSwitchMonitorCallback();
    void RegisterPreSyncMonitor();
    void UnRegisterPreSyncMonitor();

private:
    PasteboardService &service_;
    RemoteDataTaskManager taskMgr_;
};
} // namespace OHOS::MiscServices
#endif // PASTEBOARD_REMOTE_DATA_MANAGER_H
