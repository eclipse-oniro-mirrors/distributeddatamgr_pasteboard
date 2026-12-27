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

#include "pasteboard_dfx_manager.h"

#include "pasteboard_service.h"

#include <ctime>
#include <sys/time.h>

#include "calculate_time_consuming.h"
#include "hiview_adapter.h"
#include "ipc_skeleton.h"
#include "pasteboard_common.h"
#include "pasteboard_dump_helper.h"
#include "pasteboard_error.h"
#include "pasteboard_event_common.h"
#include "pasteboard_event_dfx.h"
#include "pasteboard_event_ue.h"
#include "pasteboard_hilog.h"
#include "pasteboard_user_context.h"
#include "reporter.h"
#ifdef PB_COCKPIT_PLATFORM_ENABLE
#include "pasteboard_subprofile_subscriber.h"
#endif // PB_COCKPIT_PLATFORM_ENABLE

namespace OHOS {
namespace MiscServices {
namespace {
constexpr const char *PASTEBOARD_SERVICE_SA_NAME = "pasteboard_service";
constexpr const char *FAIL_TO_GET_TIME_STAMP = "FAIL_TO_GET_TIME_STAMP";
constexpr const char *UE_COPY = "DISTRIBUTED_PASTEBOARD_COPY";
constexpr int32_t E_OK_OPERATION = 0;
} // namespace

using namespace RadarReporter;
using namespace UeReporter;

PasteboardDfxManager::PasteboardDfxManager(PasteboardService &service) : service_(service) {}

void PasteboardDfxManager::InitializeDumpCommands()
{
    PasteboardService::copyHistory = std::make_shared<Command>(std::vector<std::string>{ "--copy-history" },
        "Dump access history last ten times.",
        [this](const std::vector<std::string> &input, std::string &output) -> bool {
            output = DumpHistory();
            return true;
        });
    PasteboardService::copyData = std::make_shared<Command>(std::vector<std::string>{ "--data" },
        "Show copy data details.",
        [this](const std::vector<std::string> &input, std::string &output) -> bool {
            output = DumpData();
            return true;
        });
    PasteboardDumpHelper::GetInstance().RegisterCommand(PasteboardService::copyHistory);
    PasteboardDumpHelper::GetInstance().RegisterCommand(PasteboardService::copyData);
    service_.CommonEventSubscriber();
    service_.AccountStateSubscriber();
#ifdef PB_COCKPIT_PLATFORM_ENABLE
    service_.SubProfileSubscriber();
#endif // PB_COCKPIT_PLATFORM_ENABLE
    service_.PasteboardEventSubscriber();
}

bool PasteboardDfxManager::IsBlockedBySecurityGuard(PasteData &data, uint32_t tokenId)
{
    if (data.IsRemote()) {
        return false;
    }
    auto strategy = SecurityGuardAdapter::GetInstance().QueryStrategy(data.GetTokenId(), tokenId);
    if (strategy == SecurityGuardAdapter::StrategyResult::DENY) {
        PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "blocked by strategy");
        auto errCode = static_cast<int32_t>(PasteboardError::PERMISSION_VERIFICATION_ERROR);
        HiViewAdapter::ReportUseBehaviour(data, HiViewAdapter::PASTE_STATE, errCode);
        return true;
    }
    return false;
}

void PasteboardDfxManager::ReportUeCopyEvent(PasteData &pasteData, int64_t dataSize, int32_t result)
{
    auto appInfo = service_.GetAppInfo(IPCSkeleton::GetCallingTokenID());
    auto res = (result == static_cast<int32_t>(PasteboardError::E_OK)) ? E_OK_OPERATION : result;
    UeReportInfo reportInfo;
    reportInfo.ret = res;
    reportInfo.dataType = pasteData.GenerateDataType();
    reportInfo.bundleName = appInfo.bundleName;
    reportInfo.description = pasteData.GetReportDescription();
    reportInfo.commonInfo = GetCommonState(dataSize);
    reportInfo.timestamp = pasteData.GetProperty().timestamp;
    UE_REPORT(UE_COPY, reportInfo,
        "RECORD_NUM", reportInfo.description.recordNum,
        "DATA_SIZE", reportInfo.commonInfo.dataSize,
        "CURRENT_ACCOUNT_ID", reportInfo.commonInfo.currentAccountId,
        "ENTRY_NUM", reportInfo.description.entryNum,
        "MIMETYPES", reportInfo.description.mimeTypes,
        "DATA_TIMESTAMP", reportInfo.timestamp);
}

CommonInfo PasteboardDfxManager::GetCommonState(int64_t dataSize)
{
    CommonInfo commonInfo;
    commonInfo.currentAccountId = service_.GetAppInfo(IPCSkeleton::GetCallingTokenID()).userId;
    commonInfo.deviceType = DMAdapter::GetInstance().GetLocalDeviceType();
    commonInfo.dataSize = dataSize;
    return commonInfo;
}

void PasteboardDfxManager::SetRadarEvent(const AppInfo &appInfo, PasteData &data, bool isPeerOnline,
    RadarReportInfo &radarReportInfo, const std::string &peerNetId)
{
#ifdef PB_DEVICE_MANAGER_ENABLE
    DmDeviceInfo remoteDevice;
    auto ret = DMAdapter::GetInstance().GetRemoteDeviceInfo(peerNetId, remoteDevice);
    if (ret == static_cast<int32_t>(PasteboardError::E_OK)) {
        DeviceManager::GetInstance().GetNetworkTypeByNetworkId(PASTEBOARD_SERVICE_SA_NAME, peerNetId,
            radarReportInfo.pasteInfo.networkType);
    }
#endif
    std::string peerUdid = DMAdapter::GetInstance().GetUdidByNetworkId(peerNetId);
    radarReportInfo.stageRes = DFX_SUCCESS;
    radarReportInfo.bundleName = appInfo.bundleName;
    radarReportInfo.description = data.GetReportDescription();
    radarReportInfo.pasteInfo.onlineDevNum = DMAdapter::GetInstance().GetDeviceNum();
    radarReportInfo.pasteInfo.peerNetId = PasteboardDfxUntil::GetAnonymousID(peerNetId);
    radarReportInfo.pasteInfo.peerUdid = PasteboardDfxUntil::GetAnonymousID(peerUdid);
    radarReportInfo.pasteInfo.peerBundleName = data.GetOriginAuthority().first;
    radarReportInfo.pasteInfo.isPeerOnline = isPeerOnline;
}

void PasteboardDfxManager::SetUeEvent(const AppInfo &appInfo, PasteData &data, bool isPeerOnline,
    UeReportInfo &ueReportInfo, const std::string &peerNetId)
{
#ifdef PB_DEVICE_MANAGER_ENABLE
    DmDeviceInfo remoteDevice;
    auto ret = DMAdapter::GetInstance().GetRemoteDeviceInfo(peerNetId, remoteDevice);
    if (ret == static_cast<int32_t>(PasteboardError::E_OK)) {
        DeviceManager::GetInstance().GetNetworkTypeByNetworkId(PASTEBOARD_SERVICE_SA_NAME, peerNetId,
            ueReportInfo.pasteInfo.networkType);
    }
#endif
    ueReportInfo.bundleName = appInfo.bundleName;
    ueReportInfo.dataType = data.GenerateDataType();
    ueReportInfo.pasteInfo.peerBundleName = data.GetOriginAuthority().first;
    ueReportInfo.pasteInfo.isDistributed = data.IsRemote();
    ueReportInfo.pasteInfo.isPeerOnline = isPeerOnline;
    ueReportInfo.pasteInfo.onlineDevNum = DMAdapter::GetInstance().GetDeviceNum();
    ueReportInfo.description = data.GetReportDescription();
    ueReportInfo.timestamp = data.GetProperty().timestamp;
}

void PasteboardDfxManager::ReportSetPasteDataRadar(const AppInfo &appInfo, PasteData &pasteData, int64_t dataSize)
{
    RadarReportInfo radarReportInfo;
    radarReportInfo.stageRes = static_cast<int32_t>(pasteData.IsDelayData());
    radarReportInfo.bundleName = appInfo.bundleName;
    radarReportInfo.description = pasteData.GetReportDescription();
    radarReportInfo.commonInfo = GetCommonState(dataSize);
    COPY_RADAR_REPORT(DFX_SET_PASTEBOARD, DFX_CHECK_SET_DELAY_COPY, radarReportInfo);
}

void PasteboardDfxManager::SetPasteDataDot(PasteData &pasteData, const int32_t &userId)
{
    auto bundleName = pasteData.GetBundleName();
    HistoryInfo info{ pasteData.GetTime(), bundleName, "set", "", userId };
    SetPasteboardHistory(info);

    PASTEBOARD_HILOGD(PASTEBOARD_MODULE_SERVICE, "SetPasteData Report!");
    Reporter::GetInstance().PasteboardBehaviour().Report(
        { static_cast<int>(BehaviourPasteboardState::BPS_COPY_STATE), bundleName });

    int state = static_cast<int>(StatisticPasteboardState::SPS_COPY_STATE);
    PASTEBOARD_HILOGD(PASTEBOARD_MODULE_SERVICE, "SetPasteData GetTextSize!");
    size_t dataSize = pasteData.GetTextSize();
    PASTEBOARD_HILOGD(PASTEBOARD_MODULE_SERVICE, "SetPasteData timeC!");
    CalculateTimeConsuming timeC(dataSize, state);
}

void PasteboardDfxManager::GetPasteDataDot(PasteData &pasteData, const std::string &bundleName, const int32_t &userId)
{
    std::string remote;
    if (pasteData.IsRemote()) {
        remote = "remote";
    }
    std::string time = GetTime();
    HistoryInfo info{ time, bundleName, "get", remote, userId };
    SetPasteboardHistory(info);
    PASTEBOARD_HILOGD(PASTEBOARD_MODULE_SERVICE, "GetPasteData Report!");
    int pState = StatisticPasteboardState::SPS_INVALID_STATE;
    int bState = BehaviourPasteboardState::BPS_INVALID_STATE;
    if (pasteData.IsRemote()) {
        pState = static_cast<int>(StatisticPasteboardState::SPS_REMOTE_PASTE_STATE);
        bState = static_cast<int>(BehaviourPasteboardState::BPS_REMOTE_PASTE_STATE);
    } else {
        pState = static_cast<int>(StatisticPasteboardState::SPS_PASTE_STATE);
        bState = static_cast<int>(BehaviourPasteboardState::BPS_PASTE_STATE);
    };

    Reporter::GetInstance().PasteboardBehaviour().Report({ bState, bundleName });
    size_t dataSize = pasteData.GetTextSize();
    CalculateTimeConsuming timeC(dataSize, pState);
}

bool PasteboardDfxManager::SetPasteboardHistory(HistoryInfo &info)
{
    PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(info.userId != ERROR_USERID, false,
        PASTEBOARD_MODULE_SERVICE, "invalid userId");
    std::string history = std::move(info.time) + " " + std::move(info.bundleName) + " " + std::move(info.state) + " " +
                          " " + std::move(info.remote) + " userId:" + std::to_string(info.userId);
    constexpr const size_t DATA_HISTORY_SIZE = 10;
    std::lock_guard<decltype(PasteboardService::historyMutex_)> lg(PasteboardService::historyMutex_);
    if (PasteboardService::dataHistory_.size() == DATA_HISTORY_SIZE) {
        PasteboardService::dataHistory_.erase(PasteboardService::dataHistory_.begin());
    }
    PasteboardService::dataHistory_.push_back(std::move(history));
    return true;
}

int PasteboardDfxManager::Dump(int fd, const std::vector<std::u16string> &args)
{
    if (fd < 0) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "invalid fd: %{public}d", fd);
        return 0;
    }
    int uid = static_cast<int>(IPCSkeleton::GetCallingUid());
    const int maxUid = 10000;
    if (uid > maxUid) {
        return 0;
    }

    std::vector<std::string> argsStr;
    for (auto item : args) {
        argsStr.emplace_back(Str16ToStr8(item));
    }

    if (PasteboardDumpHelper::GetInstance().Dump(fd, argsStr)) {
        return 0;
    }
    return 0;
}

std::string PasteboardDfxManager::GetTime()
{
    constexpr int USEC_TO_MSEC = 1000;
    time_t timeSeconds = time(0);
    if (timeSeconds == -1) {
        return FAIL_TO_GET_TIME_STAMP;
    }
    struct tm nowTime;
    localtime_r(&timeSeconds, &nowTime);

    struct timeval timeVal = { 0, 0 };
    gettimeofday(&timeVal, nullptr);

    std::string targetTime = std::to_string(nowTime.tm_year + 1900) + "-" + std::to_string(nowTime.tm_mon + 1) + "-" +
                             std::to_string(nowTime.tm_mday) + " " + std::to_string(nowTime.tm_hour) + ":" +
                             std::to_string(nowTime.tm_min) + ":" + std::to_string(nowTime.tm_sec) + "." +
                             std::to_string(timeVal.tv_usec / USEC_TO_MSEC);
    return targetTime;
}

std::string PasteboardDfxManager::DumpUserHistory(int32_t userId) const
{
    std::lock_guard<decltype(PasteboardService::historyMutex_)> lg(PasteboardService::historyMutex_);
    PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(userId != ERROR_USERID, "Access history fail! invalid userId.",
        PASTEBOARD_MODULE_SERVICE, "invalid userId");
    std::string result;
    if (!PasteboardService::dataHistory_.empty()) {
        result.append("Access history last ten times: ").append("\n");
        for (auto iter = PasteboardService::dataHistory_.rbegin(); iter != PasteboardService::dataHistory_.rend();
             ++iter) {
            std::string userIdPrefix = " userId:" + std::to_string(userId);
            size_t userIdPos = (*iter).find(userIdPrefix);
            if (userIdPos != std::string::npos) {
                std::string historyWithoutUserId = (*iter).substr(0, userIdPos);
                result.append("          ").append(historyWithoutUserId).append("\n");
            }
        }
    } else {
        result.append("Access history fail! dataHistory_ no data.").append("\n");
    }
    return result;
}

std::string PasteboardDfxManager::DumpHistory() const
{
    auto foregroundUsers = service_.ResolveForegroundUsers();
    PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(!foregroundUsers.empty(), "Access history fail! no foreground user.",
        PASTEBOARD_MODULE_SERVICE, "no foreground user");
    std::string result;
    for (const auto &ctx : foregroundUsers) {
        if (ctx.userId == ERROR_USERID) {
            continue;
        }
        result += "UserId: " + std::to_string(ctx.userId) + "\n";
        result += DumpUserHistory(ctx.userId);
    }
    return result;
}

std::string PasteboardDfxManager::DumpUserData(int32_t userId)
{
    auto it = service_.clips_.Find(userId);
    if (!it.first || it.second == nullptr) {
        return "No copy data.\n";
    }
    std::shared_lock<std::shared_mutex> read(PasteboardService::pasteDataMutex_);
    size_t recordCounts = it.second->GetRecordCount();
    auto property = it.second->GetProperty();
    std::string shareOption;
    PasteData::ShareOptionToString(property.shareOption, shareOption);
    std::string sourceDevice = property.isRemote ? "remote" : "local";
    std::string result;
    result.append("|Owner       :  ").append(property.bundleName).append("\n")
        .append("|Timestamp   :  ").append(property.setTime).append("\n")
        .append("|Share Option:  ").append(shareOption).append("\n")
        .append("|Record Count:  ").append(std::to_string(recordCounts)).append("\n")
        .append("|Mime types  :  {");
    if (!property.mimeTypes.empty()) {
        for (size_t i = 0; i < property.mimeTypes.size(); ++i) {
            result.append(property.mimeTypes[i]).append(",");
        }
    }
    result.append("}").append("\n").append("|source device:  ").append(sourceDevice);
    return result;
}

std::string PasteboardDfxManager::DumpData()
{
    auto foregroundUsers = service_.ResolveForegroundUsers();
    if (foregroundUsers.empty()) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "query foreground users failed.");
        return "";
    }
    std::string result;
    for (const auto &ctx : foregroundUsers) {
        if (ctx.userId == ERROR_USERID) {
            continue;
        }
        result += "UserId: " + std::to_string(ctx.userId) + "\n";
        result += DumpUserData(ctx.userId);
    }
    return result;
}
} // namespace MiscServices
} // namespace OHOS
