/*
 * Copyright (C) 2021-2026 Huawei Device Co., Ltd.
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
#include "pasteboard_service.h"

#include "pasteboard_observer_manager.h"
#include "pasteboard_uri_permission_manager.h"
#include "pasteboard_user_context_manager.h"
#include "pasteboard_distributed_manager.h"
#include "pasteboard_remote_data_manager.h"

#include "input_event_callback.h"
#include "pasteboard_account_state_subscriber.h"
#include "pasteboard_common_event_subscriber.h"

#include <dlfcn.h>
#include <sys/mman.h>

#include "ashmem.h"
#include "accesstoken_kit.h"
#include "account_manager.h"
#include "calculate_time_consuming.h"
#include "common_event_manager.h"
#include "device/dev_profile.h"
#include "distributed_file_daemon_manager.h"
#ifdef WITH_DLP
#include "dlp_permission_kit.h"
#include "dlp_permission.h"
#endif // WITH_DLP
#include "eventcenter/pasteboard_event.h"
#include "fd_san.h"
#include "hiview_adapter.h"
#include "input_method_controller.h"
#include "ipasteboard_changed_observer.h"
#include "ipc_skeleton.h"
#include "iservice_registry.h"
#include "mem_mgr_client.h"
#include "message_parcel_warp.h"
#include "os_account_manager.h"
#include "parameters.h"
#include "pasteboard_ability_manager.h"
#include "pasteboard_common.h"
#include "common/pasteboard_common_utils.h"
#include "pasteboard_delay_manager.h"
#include "pasteboard_dialog.h"
#include "pasteboard_disposable_manager.h"
#include "pasteboard_error.h"
#include "pasteboard_hilog.h"
#include "paste_data_info.h"
#include "pasteboard_event_dfx.h"
#include "pasteboard_event_ue.h"
#include "pasteboard_img_extractor.h"
#include "pasteboard_pattern.h"
#include "pasteboard_time.h"
#include "pasteboard_trace.h"
#include "pasteboard_web_controller.h"
#include "permission/permission_utils.h"
#include "remote_file_share.h"
#include "res_sched_client.h"
#include "reporter.h"
#include "distributed_module_config.h"
#include "file_mount_manager.h"
#include "pasteboard_fuse_manager.h"
#ifdef PB_SCREENLOCK_MGR_ENABLE
#include "screenlock_manager.h"
#endif // PB_SCREENLOCK_MGR_ENABLE
#include "tokenid_kit.h"
#include "uri_permission_manager_client.h"
#ifdef SCENE_BOARD_ENABLE
#include "window_manager_lite.h"
#else
#include "window_manager.h"
#endif // SCENE_BOARD_ENABLE
#ifdef PB_COCKPIT_PLATFORM_ENABLE
#include "pasteboard_subprofile_subscriber.h"
#include "os_account_subprofile_client.h"
#endif // PB_COCKPIT_PLATFORM_ENABLE

namespace OHOS {
namespace MiscServices {
using namespace Rosen;
using namespace std::chrono;
using namespace Storage::DistributedFile;
using namespace RadarReporter;
using namespace UeReporter;
namespace {
constexpr int32_t COMMON_USERID = 0;
constexpr int32_t INIT_INTERVAL = 10000L;
constexpr uint32_t MAX_IPC_THREAD_NUM = 32;
constexpr const char *PASTEBOARD_SERVICE_SA_NAME = "pasteboard_service";
constexpr const char *PASTEBOARD_SERVICE_NAME = "PasteboardService";
constexpr const char *NLU_SO_PATH = "libai_nlu_innerapi.z.so";
constexpr const char *SSL_SO_PATH = "libcrypto_openssl.z.so";
constexpr const char *GET_PASTE_DATA_PROCESSOR = "GetPasteDataProcessor";
constexpr const char *FAIL_TO_GET_TIME_STAMP = "FAIL_TO_GET_TIME_STAMP";
constexpr const char *SECURE_PASTE_PERMISSION = "ohos.permission.SECURE_PASTE";
constexpr const char *READ_PASTEBOARD_PERMISSION = "ohos.permission.READ_PASTEBOARD";
constexpr const char *TRANSMIT_CONTROL_PROP_KEY = "persist.distributed_scene.datafiles_trans_ctrl";
constexpr const char *MANAGE_PASTEBOARD_APP_SHARE_OPTION_PERMISSION =
    "ohos.permission.MANAGE_PASTEBOARD_APP_SHARE_OPTION";
constexpr const char *GET_DATA_APP = "GET_DATA_APP";
constexpr const char *NETWORK_DEV_NUM = "NETWORK_DEV_NUM";
constexpr const char *COVER_DELAY_DATA = "COVER_DELAY_DATA";
constexpr const char *UE_COPY = "DISTRIBUTED_PASTEBOARD_COPY";
constexpr const char *UE_PASTE = "DISTRIBUTED_PASTEBOARD_PASTE";
constexpr int32_t INVALID_VERSION = -1;
constexpr int32_t ADD_PERMISSION_CHECK_SDK_VERSION = 12;
constexpr int32_t CONTROL_TYPE_ALLOW_SEND_RECEIVE = 1;
constexpr uint32_t MAX_RECOGNITION_LENGTH = 1000;
constexpr uint64_t SYSTEM_APP_MASK = (static_cast<uint64_t>(1) << 32);
constexpr uint32_t MAX_BUNDLE_NAME_LENGTH = 127;
constexpr int64_t MIN_ASHMEM_DATA_SIZE = 32 * 1024;
constexpr int32_t E_OK_OPERATION = 0;
constexpr uid_t ANCO_SERVICE_BROKER_UID = 5557;
constexpr float RECALCULATE_DATA_SIZE = 0.9;
constexpr const char *FUSE_URI_SCHEME = "file";
constexpr const char *FUSE_URI_PATH = "/data/service/el2/clipboard_fuse/files";

const bool G_REGISTER_RESULT = SystemAbility::MakeAndRegisterAbility(new PasteboardService());
} // namespace
using namespace Security::AccessToken;
using namespace OHOS::AppFileService::ModuleRemoteFileShare;
std::mutex PasteboardService::historyMutex_;
std::shared_mutex PasteboardService::pasteDataMutex_;
std::vector<std::string> PasteboardService::dataHistory_;
std::shared_ptr<Command> PasteboardService::copyHistory;
std::shared_ptr<Command> PasteboardService::copyData;
std::atomic<int32_t> PasteboardService::currentUserId_{ERROR_USERID};

const std::string PasteboardService::REGISTER_PRESYNC_MONITOR = "RegisterPresyncMonitor";
const std::string PasteboardService::UNREGISTER_PRESYNC_MONITOR = "UnregisterPresyncMonitor";

PasteboardService::PasteboardService(): SystemAbility(PASTEBOARD_SERVICE_ID, true)
{
    PASTEBOARD_HILOGD(PASTEBOARD_MODULE_SERVICE, "PasteboardService Start.");
    PasteboardService::state_ = ServiceRunningState::STATE_NOT_START;
    fuse_ = std::make_unique<PasteboardFuseManager>();
    dfxManager_ = std::make_unique<PasteboardDfxManager>(*this);
    observerManager_ = std::make_unique<PasteboardObserverManager>(*this);
    uriPermissionManager_ = std::make_unique<PasteboardUriPermissionManager>(*this);
    userContextManager_ = std::make_unique<PasteboardUserContextManager>(*this);
    distributedManager_ = std::make_unique<PasteboardDistributedManager>(*this);
    remoteDataManager_ = std::make_unique<PasteboardRemoteDataManager>(*this);
    dataHandler_ = std::make_unique<PasteboardDataHandler>(*this);
}

PasteboardService::~PasteboardService()
{
    clients_.Clear();
    UnsubscribeAllEntityObserver();
}

int32_t PasteboardService::Init()
{
    if (!Publish(this)) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "OnStart register to system ability manager failed.");
        auto userId = ResolveMainDisplayUserId();
        Reporter::GetInstance().PasteboardFault().Report({ userId, "ERR_INVALID_OPTION" });
        return static_cast<int32_t>(PasteboardError::INVALID_OPTION_ERROR);
    }
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "Init Success.");
    PasteboardService::state_ = ServiceRunningState::STATE_RUNNING;
    InitScreenStatus();
    return ERR_OK;
}

void PasteboardService::InitScreenStatus()
{
#ifdef PB_SCREENLOCK_MGR_ENABLE
    auto screenLockManager = OHOS::ScreenLock::ScreenLockManager::GetInstance();
    PASTEBOARD_CHECK_AND_RETURN_LOGE(screenLockManager != nullptr, PASTEBOARD_MODULE_SERVICE,
        "ScreenLockManager instance is null.");
    auto foregroundUsers = ResolveForegroundUsers();
    for (const auto &ctx : foregroundUsers) {
        if (!ctx.isValid) {
            continue;
        }
        bool isLocked = false;
        auto ret = screenLockManager->IsLockedWithUserId(ctx.userId, isLocked);
        if (ret == ERR_OK) {
            screenStatusMap_.InsertOrAssign(ctx.userId,
                isLocked ? ScreenEvent::ScreenLocked : ScreenEvent::ScreenUnlocked);
            PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "screen status userId=%{public}d is %{public}d",
                ctx.userId, isLocked ? ScreenEvent::ScreenLocked : ScreenEvent::ScreenUnlocked);
        } else {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE,
                "IsLockedWithUserId failed, userId=%{public}d, ret=%{public}d", ctx.userId, ret);
        }
    }
#else
    PASTEBOARD_HILOGW(PASTEBOARD_MODULE_SERVICE, "PB_SCREENLOCK_MGR_ENABLE not defined");
    return;
#endif
}

void PasteboardService::OnStart()
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "PasteboardService OnStart.");
    std::lock_guard<std::mutex> lock(saMutex_);
    PASTEBOARD_CHECK_AND_RETURN_LOGE(PasteboardService::state_ != ServiceRunningState::STATE_RUNNING,
        PASTEBOARD_MODULE_SERVICE, "PasteboardService is already running.");
    IPCSkeleton::SetMaxWorkThreadNum(MAX_IPC_THREAD_NUM);
    InitServiceHandler();
    Loader loader;
    uid_ = loader.LoadUid();
    int32_t capacity = OHOS::system::GetIntParameter("const.pasteboard.local_data_capacity",
        DEFAULT_LOCAL_CAPACITY);
    int64_t maxLocalCapacity =
        (capacity >= MIN_LOCAL_CAPACITY && capacity <= MAX_LOCAL_CAPACITY) ? capacity : DEFAULT_LOCAL_CAPACITY;
    maxLocalCapacity_.store(maxLocalCapacity * SIZE_K * SIZE_K);
    moduleConfig_.Init();
    moduleConfig_.Watch(std::bind(&PasteboardService::OnConfigChange, this, std::placeholders::_1));
    ffrtTimer_ = FFRTPool::GetTimer("pasteboard_service");
    p2pLinkManager_.Init(ffrtTimer_, std::bind(&PasteboardService::GetClipPlugin, this));
    UpdateAgedTime();
    AddSysAbilityListener();

    if (Init() != ERR_OK && serviceHandler_ != nullptr) {
        HandleInitFailure();
        return;
    }
    std::thread thread([this]() {
        auto userId = ResolveMainDisplayUserId();
        if (userId != ERROR_USERID) {
            switch_.Init(userId);
        }
    });
    PasteBoardCommonUtils::SetThreadTaskName(thread, "SwitchInit");
    thread.detach();
    InitializeDumpCommands();
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "Start PasteboardService success.");
    EventCenter::GetInstance().Subscribe(OHOS::MiscServices::Event::EVT_REMOTE_CHANGE, RemotePasteboardChange());
    HiViewAdapter::StartTimerThread();
    return;
}

void PasteboardService::HandleInitFailure()
{
    auto callback = [this]() {
        Init();
    };
    serviceHandler_->PostTask(callback, INIT_INTERVAL);
    PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "Init failed. Try again 10s later.");
}

void PasteboardService::InitializeDumpCommands()
{
    dfxManager_->InitializeDumpCommands();
}

void PasteboardService::OnStop()
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "OnStop Started.");
    std::lock_guard<std::mutex> lock(saMutex_);
    if (PasteboardService::state_ != ServiceRunningState::STATE_RUNNING) {
        return;
    }

#ifdef PB_COCKPIT_PLATFORM_ENABLE
    SubProfileUnsubscriber();
#endif

    serviceHandler_ = nullptr;
    PasteboardService::state_ = ServiceRunningState::STATE_NOT_START;
    DMAdapter::GetInstance().DeInitialize();
    if (commonEventSubscriber_ != nullptr) {
        EventFwk::CommonEventManager::UnSubscribeCommonEvent(commonEventSubscriber_);
    }
    moduleConfig_.DeInit();
    switch_.DeInit();
    EventCenter::GetInstance().Unsubscribe(PasteboardEvent::DISCONNECT);
    EventCenter::GetInstance().Unsubscribe(OHOS::MiscServices::Event::EVT_REMOTE_CHANGE);
    CancelCriticalTimer();
    Memory::MemMgrClient::GetInstance().NotifyProcessStatus(getpid(), 1, 0, PASTEBOARD_SERVICE_ID);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "OnStop End.");
}

void PasteboardService::AddSysAbilityListener()
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "begin.");
    for (uint32_t i = 0; i < sizeof(LISTENING_SERVICE) / sizeof(LISTENING_SERVICE[0]); i++) {
        auto ret = AddSystemAbilityListener(LISTENING_SERVICE[i]);
        if (ret) {
            PASTEBOARD_HILOGD(PASTEBOARD_MODULE_SERVICE, "Add listener success, serviceId = %{public}d.",
                LISTENING_SERVICE[i]);
        } else {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "Add listener failed, serviceId = %{public}d.",
                LISTENING_SERVICE[i]);
        }
    }
}

void PasteboardService::OnAddSystemAbility(int32_t systemAbilityId, const std::string &deviceId)
{
    (void)deviceId;
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "systemAbilityId=%{public}d", systemAbilityId);

    switch (systemAbilityId) {
        case DISTRIBUTED_HARDWARE_DEVICEMANAGER_SA_ID:
            OnAddDeviceManager();
            break;
        case MEMORY_MANAGER_SA_ID:
            OnAddMemoryManager();
            break;
        case DISTRIBUTED_DEVICE_PROFILE_SA_ID:
            OnAddDeviceProfile();
            break;
        case SecurityGuardAdapter::SECURITY_GUARD_SA_ID:
            OnAddSecurityGuard();
            break;
        default:
            break;
    }
}

void PasteboardService::OnRemoveSystemAbility(int32_t systemAbilityId, const std::string &deviceId)
{
    (void)deviceId;
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "systemAbilityId=%{public}d", systemAbilityId);

    switch (systemAbilityId) {
        case DISTRIBUTED_DEVICE_PROFILE_SA_ID:
            OnRemoveDeviceProfile();
            break;
        case SecurityGuardAdapter::SECURITY_GUARD_SA_ID:
            OnRemoveSecurityGuard();
            break;
        default:
            break;
    }
}

void PasteboardService::OnAddSecurityGuard()
{
    SecurityGuardAdapter::GetInstance().OnProviderCreate();
}

void PasteboardService::OnRemoveSecurityGuard()
{
    SecurityGuardAdapter::GetInstance().OnProviderDestroy();
}

bool PasteboardService::IsBlockedBySecurityGuard(PasteData &data, uint32_t tokenId)
{
    return dfxManager_->IsBlockedBySecurityGuard(data, tokenId);
}

PasteboardService::DelayGetterDeathRecipient::DelayGetterDeathRecipient(int32_t userId, PasteboardService &service)
    : userId_(userId), service_(service)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "Construct Delay Getter Death Recipient");
}

void PasteboardService::DelayGetterDeathRecipient::OnRemoteDied(const wptr<IRemoteObject> &remote)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "start");
    (void)remote;
    service_.NotifyDelayGetterDied(userId_);
}

void PasteboardService::NotifyDelayGetterDied(int32_t userId)
{
    if (userId == ERROR_USERID) {
        PASTEBOARD_HILOGW(PASTEBOARD_MODULE_SERVICE, "error userId: %{public}d", userId);
        return;
    }
    delayGetters_.Erase(userId);
}

PasteboardService::EntryGetterDeathRecipient::EntryGetterDeathRecipient(int32_t userId, PasteboardService &service)
    : userId_(userId), service_(service)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "Construct Entry Getter Death Recipient");
}

void PasteboardService::EntryGetterDeathRecipient::OnRemoteDied(const wptr<IRemoteObject> &remote)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "start");
    (void)remote;
    service_.NotifyEntryGetterDied(userId_);
}

void PasteboardService::NotifyEntryGetterDied(int32_t userId)
{
    if (userId == ERROR_USERID) {
        PASTEBOARD_HILOGW(PASTEBOARD_MODULE_SERVICE, "error userId: %{public}d", userId);
        return;
    }
    entryGetters_.Erase(userId);
}

void PasteboardService::UpdateAgedTime()
{
    int32_t agedTime = system::GetIntParameter("const.pasteboard.local_data_aging_time", ONE_HOUR_MINUTES,
        MIN_AGED_TIME, MAX_AGED_TIME);
    agedTime_.store(agedTime * MINUTES_TO_MILLISECONDS);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "agedTime_: %{public}d", agedTime_.load());
}

void PasteboardService::CancelCriticalTimer()
{
    PASTEBOARD_CHECK_AND_RETURN_LOGE(ffrtTimer_ != nullptr, PASTEBOARD_MODULE_SERVICE, "ffrtTimer_ is null");
    ffrtTimer_->CancelTimer(SET_CRITICAL_ID);
    Memory::MemMgrClient::GetInstance().SetCritical(getpid(), false, PASTEBOARD_SERVICE_ID);
    isCritical_.store(false);
}

bool PasteboardService::HasActivePasteboardWork()
{
    bool hasClip = false;
    clips_.ForEachCopies([&hasClip](const auto &, auto &data) {
        if (data != nullptr) {
            hasClip = true;
            return true;
        }
        return false;
    });
    return hasClip;
}

void PasteboardService::RefreshCriticalState()
{
    bool isCritical = HasActivePasteboardWork();
    Memory::MemMgrClient::GetInstance().SetCritical(getpid(), isCritical, PASTEBOARD_SERVICE_ID);
    isCritical_.store(isCritical);
}

void PasteboardService::SetCriticalTimer()
{
    PASTEBOARD_CHECK_AND_RETURN_LOGE(ffrtTimer_ != nullptr, PASTEBOARD_MODULE_SERVICE, "ffrtTimer_ is null");

    FFRTTask task = [this] {
        std::thread thread([=]() {
            if (!HasActivePasteboardWork()) {
                Memory::MemMgrClient::GetInstance().SetCritical(getpid(), false, PASTEBOARD_SERVICE_ID);
                isCritical_.store(false);
            }
        });
        PasteBoardCommonUtils::SetThreadTaskName(thread, "SetCriticalTime");
        thread.detach();
    };

    ffrtTimer_->SetTimer(SET_CRITICAL_ID, task, static_cast<uint32_t>(agedTime_.load()));

    if (!isCritical_.load()) {
        Memory::MemMgrClient::GetInstance().SetCritical(getpid(), true, PASTEBOARD_SERVICE_ID);
        isCritical_.store(true);
    }
}

void PasteboardService::OnAddDeviceManager()
{
    DMAdapter::GetInstance().Initialize();
}

void PasteboardService::OnAddMemoryManager()
{
    Memory::MemMgrClient::GetInstance().NotifyProcessStatus(getpid(), 1, 1, PASTEBOARD_SERVICE_ID);
    SetCriticalTimer();
}

void PasteboardService::OnAddDeviceProfile()
{
    DevProfile::GetInstance().SendSubscribeInfos();
}

void PasteboardService::OnRemoveDeviceProfile()
{
    DevProfile::GetInstance().ClearDeviceProfileService();
}

void PasteboardService::HandleWifiOffAndClearDistributedEvent(int32_t userId)
{
    distributedManager_->HandleWifiOffAndClearDistributedEvent(userId);
}

void PasteboardService::ReportUeCopyEvent(PasteData &pasteData, int64_t dataSize, int32_t result)
{
    dfxManager_->ReportUeCopyEvent(pasteData, dataSize, result);
}

void PasteboardService::InitServiceHandler()
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "InitServiceHandler started.");
    if (serviceHandler_ != nullptr) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "Already init.");
        return;
    }
    std::shared_ptr<AppExecFwk::EventRunner> runner =
        AppExecFwk::EventRunner::Create(PASTEBOARD_SERVICE_NAME, AppExecFwk::ThreadMode::FFRT);
    serviceHandler_ = std::make_shared<AppExecFwk::EventHandler>(runner);

    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "InitServiceHandler Succeeded.");
}

int32_t PasteboardService::Clear(int32_t userId)
{
    return dataHandler_->Clear(userId);
}

int32_t PasteboardService::ClearInner(const AppInfo &appInfo)
{
    return dataHandler_->ClearInner(appInfo);
}

int32_t PasteboardService::GetChangeCount(uint32_t &changeCount)
{
    return dataHandler_->GetChangeCount(changeCount);
}

void PasteboardService::IncreaseChangeCount(int32_t userId)
{
    dataHandler_->IncreaseChangeCount(userId);
}

void PasteboardService::NotifyEntityObservers(std::string &entity, EntityType entityType, uint32_t dataLength)
{
    observerManager_->NotifyEntityObservers(entity, entityType, dataLength);
}

int32_t PasteboardService::GetAllEntryPlainText(uint32_t dataId, uint32_t recordId,
    std::vector<std::shared_ptr<PasteDataEntry>> &entries, std::string &primaryText)
{
    return observerManager_->GetAllEntryPlainText(dataId, recordId, entries, primaryText);
}

std::string PasteboardService::GetAllPrimaryText(const PasteData &pasteData)
{
    return observerManager_->GetAllPrimaryText(pasteData);
}

int32_t PasteboardService::ExtractEntity(const std::string &entity, std::string &location)
{
    return observerManager_->ExtractEntity(entity, location);
}

void PasteboardService::OnRecognizePasteData(const std::string &primaryText)
{
    observerManager_->OnRecognizePasteData(primaryText);
}

void PasteboardService::OnRecognizePasteDataInner(const std::string &primaryText, void *nulHandle)
{
    observerManager_->OnRecognizePasteDataInner(primaryText, nulHandle);
}

void PasteboardService::RecognizePasteData(PasteData &pasteData)
{
    observerManager_->RecognizePasteData(pasteData);
}

int32_t PasteboardService::SubscribeEntityObserver(
    EntityType entityType, uint32_t expectedDataLength, const sptr<IEntityRecognitionObserver> &observer)
{
    return observerManager_->SubscribeEntityObserver(entityType, expectedDataLength, observer);
}

int32_t PasteboardService::UnsubscribeEntityObserver(
    EntityType entityType, uint32_t expectedDataLength, const sptr<IEntityRecognitionObserver> &observer)
{
    return observerManager_->UnsubscribeEntityObserver(entityType, expectedDataLength, observer);
}

void PasteboardService::UnsubscribeAllEntityObserver()
{
    observerManager_->UnsubscribeAllEntityObserver();
}

int32_t PasteboardService::GetRecordValueByType(int32_t userId, uint32_t dataId, uint32_t recordId,
    int64_t &rawDataSize, std::vector<uint8_t> &buffer, int &fd)
{
    return dataHandler_->GetRecordValueByType(userId, dataId, recordId, rawDataSize, buffer, fd);
}

int32_t PasteboardService::GetRecordValueByTypeInner(const AppInfo &appInfo, uint32_t dataId,
    uint32_t recordId, int64_t &rawDataSize, std::vector<uint8_t> &buffer, int &fd)
{
    return dataHandler_->GetRecordValueByTypeInner(appInfo, dataId, recordId, rawDataSize, buffer, fd);
}

int32_t PasteboardService::GetRecordValueByType(int64_t &rawDataSize,
    std::vector<uint8_t> &buffer, int32_t &fd, const PasteDataEntry &entryValue)
{
    return dataHandler_->GetRecordValueByType(rawDataSize, buffer, fd, entryValue);
}

int32_t PasteboardService::GetRecordValueByType(uint32_t dataId, uint32_t recordId, PasteDataEntry &value)
{
    return dataHandler_->GetRecordValueByType(dataId, recordId, value);
}

int32_t PasteboardService::FindRecordEntry(std::shared_ptr<PasteData> data, uint32_t recordId,
    const std::string &utdId, std::shared_ptr<PasteDataRecord> &record,
    std::shared_ptr<PasteDataEntry> &entry, bool &isRemoteData)
{
    return dataHandler_->FindRecordEntry(data, recordId, utdId, record, entry, isRemoteData);
}

int32_t PasteboardService::GetRecordValueByType(const AppInfo &appInfo,
    uint32_t dataId, uint32_t recordId, PasteDataEntry &value)
{
    return dataHandler_->GetRecordValueByType(appInfo, dataId, recordId, value);
}

int32_t PasteboardService::ProcessDelayHtmlEntry(PasteData &data, const AppInfo &targetAppInfo,
    PasteDataEntry &entry)
{
    return dataHandler_->ProcessDelayHtmlEntry(data, targetAppInfo, entry);
}

int32_t PasteboardService::PostProcessDelayHtmlEntry(PasteData &data, const AppInfo &targetAppInfo,
    PasteDataEntry &entry)
{
    return dataHandler_->PostProcessDelayHtmlEntry(data, targetAppInfo, entry);
}

bool PasteboardService::VerifyPermission(uint32_t tokenId)
{
    auto version = GetSdkVersion(tokenId);
    auto callPid = IPCSkeleton::GetCallingPid();
    if (version == INVALID_VERSION) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE,
            "get hap version failed, callPid is %{public}d, tokenId is %{public}d", callPid, tokenId);
        return false;
    }
    auto isReadGrant = PermissionUtils::IsPermissionGranted(READ_PASTEBOARD_PERMISSION, tokenId);
    auto isSecureGrant = PermissionUtils::IsPermissionGranted(SECURE_PASTE_PERMISSION, tokenId);
    AddPermissionRecord(tokenId, isReadGrant, isSecureGrant);
    if (isSecureGrant || isReadGrant) {
        return true;
    }
    auto tokenType = AccessTokenKit::GetTokenTypeFlag(tokenId);
    bool isAllowTokenAccess = (tokenType == ATokenTypeEnum::TOKEN_NATIVE || tokenType == ATokenTypeEnum::TOKEN_SHELL);
    PASTEBOARD_HILOGD(PASTEBOARD_MODULE_SERVICE,
        "isReadGrant is %{public}d, isSecureGrant is %{public}d, isAllowTokenAccess is %{public}d", isReadGrant,
        isSecureGrant, isAllowTokenAccess);
    bool isCtrlVAction = false;
    {
        std::lock_guard<std::mutex> lock(eventMutex_);
        if (inputEventCallback_ != nullptr) {
            isCtrlVAction = inputEventCallback_->IsCtrlVProcess(callPid, IsFocusedApp(tokenId));
            inputEventCallback_->Clear();
        }
    }
    auto isGrant = isReadGrant || isSecureGrant || isAllowTokenAccess || isCtrlVAction;
    if (!isGrant && version >= ADD_PERMISSION_CHECK_SDK_VERSION) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "no permission, callPid is %{public}d, version is %{public}d",
            callPid, version);
        return false;
    }
    return true;
}

int32_t PasteboardService::IsDataValid(PasteData &pasteData, uint32_t tokenId, int32_t userId)
{
    if (pasteData.IsDraggedData() || !pasteData.IsValid()) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "data is invalid");
        return static_cast<int32_t>(PasteboardError::INVALID_PARAM_ERROR);
    }
    if (IsDataAged(userId)) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "data is aged");
        return static_cast<int32_t>(PasteboardError::DATA_EXPIRED_ERROR);
    }
    auto screenStatus = GetScreenStatus(userId);
    if (pasteData.GetScreenStatus() > screenStatus) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "current screen is %{public}d, set data screen is %{public}d.",
            screenStatus, pasteData.GetScreenStatus());
        return static_cast<int32_t>(PasteboardError::CROSS_BORDER_ERROR);
    }
    switch (pasteData.GetShareOption()) {
        case ShareOption::InApp: {
            if (pasteData.GetTokenId() != tokenId) {
                PASTEBOARD_HILOGW(PASTEBOARD_MODULE_SERVICE, "InApp check failed.");
                return static_cast<int32_t>(PasteboardError::PERMISSION_VERIFICATION_ERROR);
            }
            break;
        }
        case ShareOption::LocalDevice: {
            break;
        }
        case ShareOption::CrossDevice: {
            break;
        }
        default: {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "tokenId = 0x%{public}x, shareOption = %{public}d is error.",
                tokenId, pasteData.GetShareOption());
            return static_cast<int32_t>(PasteboardError::INVALID_DATA_ERROR);
        }
    }
    return static_cast<int32_t>(PasteboardError::E_OK);
}

int32_t PasteboardService::GetSdkVersion(uint32_t tokenId)
{
    if (AccessTokenKit::GetTokenTypeFlag(tokenId) != ATokenTypeEnum::TOKEN_HAP) {
        PASTEBOARD_HILOGD(PASTEBOARD_MODULE_SERVICE, "caller is not application");
        return 0;
    }
    HapTokenInfo hapTokenInfo;
    auto ret = AccessTokenKit::GetHapTokenInfo(tokenId, hapTokenInfo);
    if (ret != 0) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "GetHapTokenInfo fail, tokenid is %{public}u, ret is %{public}d.",
            tokenId, ret);
        return INVALID_VERSION;
    }
    PASTEBOARD_HILOGD(PASTEBOARD_MODULE_SERVICE, "ver:%{public}d.", hapTokenInfo.apiVersion);
    return hapTokenInfo.apiVersion;
}

bool PasteboardService::IsDataAged(int32_t userId)
{
    PASTEBOARD_HILOGD(PASTEBOARD_MODULE_SERVICE, "IsDataAged start");
    if (userId == ERROR_USERID) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "userId invalid.");
        return true;
    }
    auto it = copyTime_.Find(userId);
    if (!it.first) {
        return true;
    }
    return false;
}

AppInfo PasteboardService::GetAppInfo(uint32_t tokenId, int32_t userId) const
{
    return userContextManager_->GetAppInfo(tokenId, userId);
}

int32_t PasteboardService::GetAndCheckByUserAppInfo(AppInfo &outAppInfo, int32_t userId) const
{
    return userContextManager_->GetAndCheckByUserAppInfo(outAppInfo, userId);
}

void PasteboardService::FillHapAppInfo(uint32_t tokenId, AppInfo &info) const
{
    userContextManager_->FillHapAppInfo(tokenId, info);
}

void PasteboardService::FillNativeAppInfo(uint32_t tokenId, AppInfo &info) const
{
    userContextManager_->FillNativeAppInfo(tokenId, info);
}

std::string PasteboardService::GetAppBundleName(const AppInfo &appInfo)
{
    return PasteboardUserContextManager::GetAppBundleName(appInfo);
}

void PasteboardService::SetLocalPasteFlag(bool isCrossPaste, uint32_t tokenId, PasteData &pasteData)
{
    dataHandler_->SetLocalPasteFlag(isCrossPaste, tokenId, pasteData);
}

int32_t PasteboardService::ShowProgress(const std::string &progressKey, const sptr<IRemoteObject> &observer)
{
    return dataHandler_->ShowProgress(progressKey, observer);
}

int32_t PasteboardService::ShowToast(const std::string &appName, int32_t userId, int32_t displayId)
{
    return dataHandler_->ShowToast(appName, userId, displayId);
}

bool PasteboardService::WriteRawData(const void *data, int64_t size, int &serFd)
{
    return dataHandler_->WriteRawData(data, size, serFd);
}

CommonInfo PasteboardService::GetCommonState(int64_t dataSize)
{
    return dfxManager_->GetCommonState(dataSize);
}

void PasteboardService::SetRadarEvent(const AppInfo &appInfo, PasteData &data, bool isPeerOnline,
    RadarReportInfo &radarReportInfo, const std::string &peerNetId)
{
    dfxManager_->SetRadarEvent(appInfo, data, isPeerOnline, radarReportInfo, peerNetId);
}

void PasteboardService::SetUeEvent(const AppInfo &appInfo, PasteData &data, bool isPeerOnline,
    UeReportInfo &ueReportInfo, const std::string &peerNetId)
{
    dfxManager_->SetUeEvent(appInfo, data, isPeerOnline, ueReportInfo, peerNetId);
}

int32_t PasteboardService::GetPasteData(int32_t userId, int &fd, int64_t &size, std::vector<uint8_t> &rawData,
    uint32_t pasteSeqId, int32_t &syncTime, int32_t &realErrCode)
{
    return dataHandler_->GetPasteData(userId, fd, size, rawData, pasteSeqId, syncTime, realErrCode);
}

int32_t PasteboardService::GetPasteDataInner(const AppInfo &appInfo, int &fd, int64_t &size,
    std::vector<uint8_t> &rawData, const std::string &pasteId, int32_t &syncTime, UeReportInfo &ueReportInfo)
{
    return dataHandler_->GetPasteDataInner(appInfo, fd, size, rawData, pasteId, syncTime, ueReportInfo);
}

void PasteboardService::HandleDelayDataAndFuse(const AppInfo &appInfo, const PasteData &data)
{
    dataHandler_->HandleDelayDataAndFuse(appInfo, data);
}

int32_t PasteboardService::DealData(int &fd, int64_t &size, std::vector<uint8_t> &rawData, PasteData &data)
{
    return dataHandler_->DealData(fd, size, rawData, data);
}

void PasteboardService::AddPermissionRecord(uint32_t tokenId, bool isReadGrant, bool isSecureGrant)
{
    if (AccessTokenKit::GetTokenTypeFlag(tokenId) != TOKEN_HAP) {
        return;
    }
    bool isGrant = isReadGrant || isSecureGrant;
    if (!isGrant) {
        return;
    }
    auto permUsedType = static_cast<PermissionUsedType>(AccessTokenKit::GetPermissionUsedType(
        tokenId, isSecureGrant ? SECURE_PASTE_PERMISSION : READ_PASTEBOARD_PERMISSION));
    AddPermParamInfo info;
    info.tokenId = tokenId;
    info.permissionName = READ_PASTEBOARD_PERMISSION;
    info.successCount = 1;
    info.failCount = 0;
    info.type = permUsedType;
    int32_t result = PrivacyKit::AddPermissionUsedRecord(info);
    if (result != RET_SUCCESS) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "add record failed, result is %{public}d", result);
    }
    return;
}

int32_t PasteboardService::CheckAndGrantRemoteUri(PasteData &data, const AppInfo &appInfo,
    const std::string &pasteId, std::shared_ptr<BlockObject<int32_t>> pasteBlock)
{
    return uriPermissionManager_->CheckAndGrantRemoteUri(data, appInfo, pasteId, pasteBlock);
}

int32_t PasteboardService::GetData(const AppInfo &appInfo, PasteData &data, int32_t &syncTime,
    bool &isPeerOnline, std::string &peerNetId, std::string &peerUdid)
{
    return remoteDataManager_->GetData(appInfo, data, syncTime, isPeerOnline, peerNetId, peerUdid);
}

void PasteboardService::HandleNotificationsAndStatusChecks(const AppInfo &appInfo,
    const PasteData &data, const std::string &peerNetId, bool &isPeerOnline)
{
    remoteDataManager_->HandleNotificationsAndStatusChecks(appInfo, data, peerNetId, isPeerOnline);
}

void PasteboardService::PublishServiceState(const PasteData &data, int32_t syncTime,
    const std::string &peerNetId, std::shared_ptr<BlockObject<int32_t>> pasteBlock)
{
    remoteDataManager_->PublishServiceState(data, syncTime, peerNetId, pasteBlock);
}

void PasteboardService::HandleGetDataError(int32_t result, std::shared_ptr<BlockObject<int32_t>> pasteBlock,
    const std::string &deviceId, const std::string &pasteId)
{
    remoteDataManager_->HandleGetDataError(result, pasteBlock, deviceId, pasteId);
}

int32_t PasteboardService::GetRemoteData(int32_t userId, const Event &event, PasteData &data, int32_t &syncTime)
{
    return remoteDataManager_->GetRemoteData(userId, event, data, syncTime);
}

int32_t PasteboardService::GetRemotePasteData(int32_t userId, const Event &event, PasteData &data, int32_t &syncTime)
{
    return remoteDataManager_->GetRemotePasteData(userId, event, data, syncTime);
}

int32_t PasteboardService::GetLocalData(const AppInfo &appInfo, PasteData &data)
{
    return remoteDataManager_->GetLocalData(appInfo, data);
}

void PasteboardService::UpdateClipOnRead(int32_t userId, const PasteData &data,
    const std::string &originBundleName, uint64_t startTime, uint64_t curTime)
{
    remoteDataManager_->UpdateClipOnRead(userId, data, originBundleName, startTime, curTime);
}

void PasteboardService::GetDelayPasteData(int32_t userId, PasteData &data)
{
    PASTEBOARD_HILOGD(PASTEBOARD_MODULE_SERVICE, "get delay data start");
    sptr<IPasteboardDelayGetter> delayGetter;
    sptr<DelayGetterDeathRecipient> deathRecipient;
    bool hasGetter = delayGetters_.ComputeIfPresent(userId,
        [&delayGetter, &deathRecipient](auto, auto &value) {
            delayGetter = value.first;
            deathRecipient = value.second;
            return false;
        });
    if (!hasGetter) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "delay getter not found, userId=%{public}d", userId);
        return;
    }
    PasteData delayData;
    if (delayGetter != nullptr) {
        delayGetter->GetPasteData("", delayData);
    }
    if (deathRecipient != nullptr && delayGetter != nullptr) {
        delayGetter->AsObject()->RemoveDeathRecipient(deathRecipient);
    }
    delayData.SetDelayData(false);
    delayData.SetBundleInfo(data.GetBundleName(), data.GetAppIndex());
    delayData.SetOriginAuthority(data.GetOriginAuthority());
    delayData.SetTime(data.GetTime());
    delayData.SetTokenId(data.GetTokenId());
    std::string bundleIndex = PasteBoardCommon::GetDirByAuthority(data.GetOriginAuthority());
    PasteboardWebController::GetInstance().SplitWebviewPasteData(delayData, bundleIndex, userId);
    PasteboardWebController::GetInstance().SetWebviewPasteData(delayData, bundleIndex);
    PasteboardWebController::GetInstance().CheckAppUriPermission(delayData);
    data = delayData;
}

int32_t PasteboardService::GetDelayPasteRecord(int32_t userId, PasteData &data)
{
    auto [hasGetter, getter] = entryGetters_.Find(userId);
    PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(hasGetter && getter.first,
        static_cast<int32_t>(PasteboardError::NO_DELAY_GETTER), PASTEBOARD_MODULE_SERVICE,
        "entry getter not find, userId=%{public}d, dataId=%{public}u", userId, data.GetDataId());

    std::vector<DelayEntryInfo> delayEntryInfos;
    {
        std::shared_lock<std::shared_mutex> read(pasteDataMutex_);
        delayEntryInfos = DelayManager::GetPrimaryDelayEntryInfo(data);
    }
    PASTEBOARD_CHECK_AND_RETURN_RET_LOGI(!delayEntryInfos.empty(), static_cast<int32_t>(PasteboardError::E_OK),
        PASTEBOARD_MODULE_SERVICE, "no delay entry");
    DelayManager::GetLocalEntryValue(delayEntryInfos, getter.first, data);
    {
        std::unique_lock<std::shared_mutex> write(pasteDataMutex_);
        std::string bundleIndex = PasteBoardCommon::GetDirByAuthority(data.GetOriginAuthority());
        PasteboardWebController::GetInstance().SplitWebviewPasteData(data, bundleIndex, userId);
        PasteboardWebController::GetInstance().SetWebviewPasteData(data, bundleIndex);
        PasteboardWebController::GetInstance().CheckAppUriPermission(data);
    }
    return static_cast<int32_t>(PasteboardError::E_OK);
}

void PasteboardService::EstablishP2PLink(const std::string &networkId, const std::string &pasteId)
{
    remoteDataManager_->EstablishP2PLink(networkId, pasteId);
}

bool PasteboardService::IsContainUri(const Event &evt)
{
    return remoteDataManager_->IsContainUri(evt);
}

std::shared_ptr<BlockObject<int32_t>> PasteboardService::EstablishP2PLinkTask(
    const std::string &pasteId, const ClipPlugin::GlobalEvent &event)
{
    return remoteDataManager_->EstablishP2PLinkTask(pasteId, event);
}

void PasteboardService::CloseP2PLink(const std::string &networkId)
{
    remoteDataManager_->CloseP2PLink(networkId);
}

int32_t PasteboardService::PasteStart(const std::string &pasteId)
{
    return remoteDataManager_->PasteStart(pasteId);
}

int32_t PasteboardService::PasteComplete(const std::string &deviceId, const std::string &pasteId)
{
    return remoteDataManager_->PasteComplete(deviceId, pasteId);
}

int32_t PasteboardService::GetRemoteDeviceName(std::string &deviceName, bool &isRemote)
{
    return remoteDataManager_->GetRemoteDeviceName(deviceName, isRemote);
}

void PasteboardService::RemoveInvalidRemoteUri(std::vector<Uri> &grantUris)
{
    uriPermissionManager_->RemoveInvalidRemoteUri(grantUris);
}

bool PasteboardService::IsFileManagerApp(const std::string &bundleName)
{
    return uriPermissionManager_->IsFileManagerApp(bundleName);
}

bool PasteboardService::StartWith(const std::string &str, const std::string &prefix)
{
    return uriPermissionManager_->StartWith(str, prefix);
}

int32_t PasteboardService::CheckRemoteFileDocsUriLimit(const std::vector<Uri> &grantUris, const std::string &bundleName)
{
    return uriPermissionManager_->CheckRemoteFileDocsUriLimit(grantUris, bundleName);
}

int32_t PasteboardService::GrantPermission(const std::vector<Uri> &grantUris, uint32_t permFlag, bool isRemoteData,
    uint32_t targetTokenId)
{
    return uriPermissionManager_->GrantPermission(grantUris, permFlag, isRemoteData, targetTokenId);
}

int32_t PasteboardService::GrantUriPermission(std::map<uint32_t, std::vector<Uri>> &grantUris,
    uint32_t targetTokenId, bool isRemoteData)
{
    return uriPermissionManager_->GrantUriPermission(grantUris, targetTokenId, isRemoteData);
}

std::map<uint32_t, std::vector<Uri>> PasteboardService::CheckUriPermission(PasteData &data,
    const std::pair<std::string, int32_t> &targetBundleAndIndex)
{
    return uriPermissionManager_->CheckUriPermission(data, targetBundleAndIndex);
}

bool PasteboardService::IsBundleOwnUriPermission(const std::string &bundleName, Uri &uri)
{
    return uriPermissionManager_->IsBundleOwnUriPermission(bundleName, uri);
}

int32_t PasteboardService::HasPasteData(bool &funcResult)
{
    return remoteDataManager_->HasPasteData(funcResult);
}

bool PasteboardService::HasPasteData()
{
    return remoteDataManager_->HasPasteData();
}

bool PasteboardService::HasRemoteUri(std::shared_ptr<PasteData> data)
{
    return remoteDataManager_->HasRemoteUri(data);
}

int32_t PasteboardService::HasRemoteData(bool &funcResult)
{
    return remoteDataManager_->HasRemoteData(funcResult);
}

bool PasteboardService::HasRemoteData()
{
    return remoteDataManager_->HasRemoteData();
}

int32_t PasteboardService::GetDataTokenId(PasteData &pasteData)
{
    return dataHandler_->GetDataTokenId(pasteData);
}

void PasteboardService::ReportSetPasteDataRadar(const AppInfo &appInfo, PasteData &pasteData, int64_t dataSize)
{
    dfxManager_->ReportSetPasteDataRadar(appInfo, pasteData, dataSize);
}

int32_t PasteboardService::SaveData(const AppInfo &appInfo, PasteData &pasteData, int64_t dataSize,
    const sptr<IPasteboardDelayGetter> delayGetter, const sptr<IPasteboardEntryGetter> entryGetter)
{
    return dataHandler_->SaveData(appInfo, pasteData, dataSize, delayGetter, entryGetter);
}

void PasteboardService::ClearAgedData(int32_t userId)
{
    dataHandler_->ClearAgedData(userId);
}

void PasteboardService::SetDataExpirationTimer(int32_t userId)
{
    dataHandler_->SetDataExpirationTimer(userId);
}

void PasteboardService::SetPasteDataInfo(PasteData &pasteData, const AppInfo &appInfo)
{
    dataHandler_->SetPasteDataInfo(pasteData, appInfo);
}

void PasteboardService::HandleDelayDataAndRecord(PasteData &pasteData,
    const sptr<IPasteboardDelayGetter> delayGetter,
    const sptr<IPasteboardEntryGetter> entryGetter, const AppInfo &appInfo)
{
    dataHandler_->HandleDelayDataAndRecord(pasteData, delayGetter, entryGetter, appInfo);
}

bool PasteboardService::IsBasicType(const std::string &mimeType)
{
    return dataHandler_->IsBasicType(mimeType);
}

int32_t PasteboardService::GetMimeTypes(std::vector<std::string> &funcResult)
{
    return dataHandler_->GetMimeTypes(funcResult);
}

int32_t PasteboardService::GetPasteDataInfo(PasteDataInfo &pasteDataInfo)
{
    return dataHandler_->GetPasteDataInfo(pasteDataInfo);
}

int32_t PasteboardService::HasDataType(const std::string &mimeType, bool &funcResult)
{
    return dataHandler_->HasDataType(mimeType, funcResult);
}

bool PasteboardService::HasDataType(const std::string &mimeType)
{
    return dataHandler_->HasDataType(mimeType);
}

int32_t PasteboardService::HasUtdType(const std::string &utdType, bool &funcResult)
{
    return dataHandler_->HasUtdType(utdType, funcResult);
}

bool PasteboardService::HasUtdType(const std::string &utdType)
{
    return dataHandler_->HasUtdType(utdType);
}

int32_t PasteboardService::DetectPatterns(const std::vector<Pattern> &patternsToCheck,
    std::vector<Pattern> &funcResult)
{
    return dataHandler_->DetectPatterns(patternsToCheck, funcResult);
}

std::pair<int32_t, ClipPlugin::GlobalEvent> PasteboardService::GetValidDistributeEvent(int32_t user)
{
    return distributedManager_->GetValidDistributeEvent(user);
}

int32_t PasteboardService::GetRemoteMimeTypes(std::vector<std::string> &mimeTypes, const Event &event)
{
    return distributedManager_->GetRemoteMimeTypes(mimeTypes, event);
}

bool PasteboardService::HasRemoteDataType(const std::string &mimeType, const Event &event)
{
    return distributedManager_->HasRemoteDataType(mimeType, event);
}

std::vector<std::string> PasteboardService::GetLocalMimeTypes()
{
    return distributedManager_->GetLocalMimeTypes();
}

bool PasteboardService::HasLocalDataType(const std::string &mimeType, uint32_t tokenId, int32_t userId)
{
    return distributedManager_->HasLocalDataType(mimeType, tokenId, userId);
}

int32_t PasteboardService::IsRemoteData(bool &funcResult)
{
    return remoteDataManager_->IsRemoteData(funcResult);
}

bool PasteboardService::IsRemoteData()
{
    return remoteDataManager_->IsRemoteData();
}

int32_t PasteboardService::GetDataSource(std::string &bundleName)
{
    return dataHandler_->GetDataSource(bundleName);
}

void PasteboardService::CloseSharedMemFd(int fd)
{
    dataHandler_->CloseSharedMemFd(fd);
}

int32_t PasteboardService::WritePasteData(
    int fd, int64_t rawDataSize, const std::vector<uint8_t> &buffer, PasteData &pasteData, bool &hasData)
{
    return dataHandler_->WritePasteData(fd, rawDataSize, buffer, pasteData, hasData);
}

int32_t PasteboardService::SubscribeDisposableObserver(const sptr<IPasteboardDisposableObserver> &observer,
    int32_t targetWindowId, DisposableType type, uint32_t maxLength)
{
    return observerManager_->SubscribeDisposableObserver(observer, targetWindowId, type, maxLength);
}

int32_t PasteboardService::SetPasteDataInner(const AppInfo &appInfo, int fd, int64_t rawDataSize,
    const std::vector<uint8_t> &buffer, const sptr<IPasteboardDelayGetter> &delayGetter,
    const sptr<IPasteboardEntryGetter> &entryGetter)
{
    return dataHandler_->SetPasteDataInner(appInfo, fd, rawDataSize, buffer, delayGetter, entryGetter);
}

int32_t PasteboardService::SetPasteDataOnlyInner(const AppInfo &appInfo, int fd, int64_t rawDataSize,
    const std::vector<uint8_t> &buffer)
{
    return dataHandler_->SetPasteDataOnlyInner(appInfo, fd, rawDataSize, buffer);
}

int32_t PasteboardService::SetPasteDataDelayDataInner(const AppInfo &appInfo, int fd,
    int64_t rawDataSize, const std::vector<uint8_t> &buffer, const sptr<IPasteboardDelayGetter> &delayGetter)
{
    return dataHandler_->SetPasteDataDelayDataInner(appInfo, fd, rawDataSize, buffer, delayGetter);
}

int32_t PasteboardService::SetPasteDataEntryDataInner(const AppInfo &appInfo, int fd,
    int64_t rawDataSize, const std::vector<uint8_t> &buffer, const sptr<IPasteboardEntryGetter> &entryGetter)
{
    return dataHandler_->SetPasteDataEntryDataInner(appInfo, fd, rawDataSize, buffer, entryGetter);
}

int32_t PasteboardService::SetPasteData(int32_t userId, int fd, int64_t memSize,
    const std::vector<uint8_t> &buffer, const sptr<IPasteboardDelayGetter> &delayGetter,
    const sptr<IPasteboardEntryGetter> &entryGetter)
{
    return dataHandler_->SetPasteData(userId, fd, memSize, buffer, delayGetter, entryGetter);
}

int32_t PasteboardService::SetPasteDataDelayData(int32_t userId, int fd, int64_t memSize,
    const std::vector<uint8_t> &buffer, const sptr<IPasteboardDelayGetter> &delayGetter)
{
    return dataHandler_->SetPasteDataDelayData(userId, fd, memSize, buffer, delayGetter);
}

int32_t PasteboardService::SetPasteDataEntryData(int32_t userId, int fd, int64_t memSize,
    const std::vector<uint8_t> &buffer, const sptr<IPasteboardEntryGetter> &entryGetter)
{
    return dataHandler_->SetPasteDataEntryData(userId, fd, memSize, buffer, entryGetter);
}

int32_t PasteboardService::SetPasteDataOnly(int32_t userId, int fd, int64_t memSize,
    const std::vector<uint8_t> &buffer)
{
    return dataHandler_->SetPasteDataOnly(userId, fd, memSize, buffer);
}

void PasteboardService::RemovePasteData(int32_t userId)
{
    dataHandler_->RemovePasteData(userId);
}

int32_t PasteboardService::SetPasteDataVirtualFile(int32_t userId, int fd, int64_t memSize,
    const std::vector<uint8_t> &buffer, const sptr<IPasteboardFuseGetter> &fuseGetter)
{
    return dataHandler_->SetPasteDataVirtualFile(userId, fd, memSize, buffer, fuseGetter);
}

bool PasteboardService::ProcessVirtualFileEntries(PasteDataRecord &record, uint32_t dataId,
    size_t &virtualFileCount, bool &limitReached)
{
    return dataHandler_->ProcessVirtualFileEntries(record, dataId, virtualFileCount, limitReached);
}

void PasteboardService::HandleVirtualFile(PasteData &pasteData,
    const sptr<IPasteboardFuseGetter> &fuseGetter, const AppInfo &appInfo, pid_t copierPid)
{
    dataHandler_->HandleVirtualFile(pasteData, fuseGetter, appInfo, copierPid);
}

std::vector<FuseNode> PasteboardService::CollectFuseNodeTrees(const PasteData &pasteData,
    const sptr<IPasteboardFuseGetter> &fuseGetter, const AppInfo &appInfo, uint32_t dataId,
    size_t virtualFileCount, pid_t copierPid)
{
    return dataHandler_->CollectFuseNodeTrees(pasteData, fuseGetter, appInfo, dataId, virtualFileCount, copierPid);
}

std::shared_ptr<FuseNode> PasteboardService::BuildFuseNodeTree(const std::shared_ptr<PasteDataEntry> &entry,
    const sptr<IPasteboardFuseGetter> &fuseGetter, const AppInfo &appInfo,
    uint32_t dataId, uint32_t recordId)
{
    return dataHandler_->BuildFuseNodeTree(entry, fuseGetter, appInfo, dataId, recordId);
}

std::string PasteboardService::GenerateVirtualUri(uint32_t dataId, uint32_t recordId, const std::string &fileName)
{
    return dataHandler_->GenerateVirtualUri(dataId, recordId, fileName);
}

bool PasteboardService::HasVirtualFileData()
{
    return dataHandler_->HasVirtualFileData();
}

PasteboardService::FuseGetterDeathRecipient::FuseGetterDeathRecipient(
    int32_t userId, PasteboardService &service) : userId_(userId), service_(service)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE,
        "Construct FuseGetterDeathRecipient, userId:%{public}d", userId);
}

void PasteboardService::FuseGetterDeathRecipient::OnRemoteDied(const wptr<IRemoteObject> &remote)
{
    auto dying = remote.promote();
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "virtual file provider died, userId:%{public}d", userId_);
    bool matches = false;
    service_.fuseGetters_.ComputeIfPresent(userId_, [&dying, &matches](auto, auto &value) {
        matches = (value.first != nullptr && value.first->AsObject() == dying);
        if (matches && value.second != nullptr) {
            value.first->AsObject()->RemoveDeathRecipient(value.second);
        }
        return false;
    });
    if (matches) {
        service_.fuse_->OnProviderDied(userId_);
    } else {
        PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE,
            "stale death recipient fired, ignoring userId:%{public}d", userId_);
    }
}

int32_t PasteboardService::GetCurrentAccountId() const
{
    return userContextManager_->GetCurrentAccountId();
}

UserContext PasteboardService::ResolveEventUser(const EventFwk::CommonEventData &data) const
{
    return userContextManager_->ResolveEventUser(data);
}

UserContext PasteboardService::ResolveUserIdFromWant(const AAFwk::Want &want) const
{
    return userContextManager_->ResolveUserIdFromWant(want);
}

std::vector<UserContext> PasteboardService::ResolveForegroundUsers() const
{
    return userContextManager_->ResolveForegroundUsers();
}

int32_t PasteboardService::ResolveMainDisplayUserId() const
{
    return userContextManager_->ResolveMainDisplayUserId();
}

int32_t PasteboardService::ClearByEventUser(int32_t userId)
{
    return userContextManager_->ClearByEventUser(userId);
}

void PasteboardService::ClearByResolvedUser(int32_t userId)
{
    userContextManager_->ClearByResolvedUser(userId);
}

ScreenEvent PasteboardService::GetScreenStatus(int32_t userId)
{
    return userContextManager_->GetScreenStatus(userId);
}

bool PasteboardService::IsCopyable(uint32_t tokenId) const
{
#ifdef WITH_DLP
    bool copyable = false;
    auto ret = Security::DlpPermission::DlpPermissionKit::QueryDlpFileCopyableByTokenId(copyable, tokenId);
    if (ret != Security::DlpPermission::DLP_OK || !copyable) {
        PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "tokenId = 0x%{public}x ret = %{public}d, copyable = %{public}d.",
            tokenId, ret, copyable);
        return false;
    }
#endif
    return true;
}

void PasteboardService::SetInputMethodPid(int32_t userId, pid_t callPid)
{
    userContextManager_->SetInputMethodPid(userId, callPid);
}

void PasteboardService::ClearInputMethodPidByPid(int32_t userId, pid_t callPid)
{
    userContextManager_->ClearInputMethodPidByPid(userId, callPid);
}

int32_t PasteboardService::SubscribeObserver(PasteboardObserverType type,
    const sptr<IPasteboardChangedObserver> &observer)
{
    return observerManager_->SubscribeObserver(type, observer);
}

int32_t PasteboardService::ResubscribeObserver(
    PasteboardObserverType type, const sptr<IPasteboardChangedObserver> &observer)
{
    return observerManager_->ResubscribeObserver(type, observer);
}

int32_t PasteboardService::UnsubscribeObserver(
    PasteboardObserverType type, const sptr<IPasteboardChangedObserver> &observer)
{
    return observerManager_->UnsubscribeObserver(type, observer);
}

int32_t PasteboardService::UnsubscribeAllObserver(PasteboardObserverType type)
{
    return observerManager_->UnsubscribeAllObserver(type);
}

uint32_t PasteboardService::GetAllObserversSize(int32_t userId, pid_t pid)
{
    return observerManager_->GetAllObserversSize(userId, pid);
}

uint32_t PasteboardService::GetObserversSize(int32_t userId, pid_t pid, ObserverMap &observerMap)
{
    return observerManager_->GetObserversSize(userId, pid, observerMap);
}

bool PasteboardService::AddObserver(
    int32_t userId, const sptr<IPasteboardChangedObserver> &observer, ObserverMap &observerMap)
{
    return observerManager_->AddObserver(userId, observer, observerMap);
}

void PasteboardService::RemoveSingleObserver(
    int32_t userId, const sptr<IPasteboardChangedObserver> &observer, ObserverMap &observerMap)
{
    observerManager_->RemoveSingleObserver(userId, observer, observerMap);
}

void PasteboardService::RemoveAllObserver(int32_t userId, ObserverMap &observerMap)
{
    observerManager_->RemoveAllObserver(userId, observerMap);
}

int32_t PasteboardService::SetGlobalShareOption(const std::unordered_map<uint32_t, int32_t> &globalShareOptions)
{
    if (!IsCallerUidValid()) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "No Permission");
        return static_cast<int32_t>(PasteboardError::PERMISSION_VERIFICATION_ERROR);
    }
    std::map<uint32_t, ShareOption> shareOptions;
    for (const auto& pair : globalShareOptions) {
        uint32_t key = pair.first;
        int32_t value = pair.second;
        if (value >= InApp && value <= CrossDevice) {
            shareOptions[key] = static_cast<ShareOption>(value);
        }
    }
    for (const auto &[tokenId, shareOption] : shareOptions) {
        GlobalShareOption option = {.source = MDM, .shareOption = shareOption};
        globalShareOptions_.InsertOrAssign(tokenId, option);
    }
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "Set %{public}zu global shareOption.", globalShareOptions.size());
    return ERR_OK;
}

int32_t PasteboardService::RemoveGlobalShareOption(const std::vector<uint32_t> &tokenIds)
{
    if (!IsCallerUidValid()) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "No Permission");
        return static_cast<int32_t>(PasteboardError::PERMISSION_VERIFICATION_ERROR);
    }
    int32_t count = 0;
    for (const uint32_t &tokenId : tokenIds) {
        globalShareOptions_.ComputeIfPresent(tokenId, [&count](const uint32_t &key, GlobalShareOption &value) {
            count++;
            return false;
        });
    }
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "Remove %{public}d global shareOption.", count);
    return ERR_OK;
}

int32_t PasteboardService::GetGlobalShareOption(const std::vector<uint32_t> &tokenIds,
    std::unordered_map<uint32_t, int32_t>& funcResult)
{
    if (!IsCallerUidValid()) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "No Permission");
        funcResult = {};
        return static_cast<int32_t>(PasteboardError::PERMISSION_VERIFICATION_ERROR);
    }
    std::map<uint32_t, ShareOption> result;
    if (tokenIds.empty()) {
        globalShareOptions_.ForEach([&result](const uint32_t &key, GlobalShareOption &value) {
            result[key] = value.shareOption;
            return false;
        });
        for (const auto &pair : result) {
            funcResult[pair.first] = static_cast<int32_t>(pair.second);
        }
        return ERR_OK;
    }
    for (const uint32_t &tokenId : tokenIds) {
        globalShareOptions_.ComputeIfPresent(tokenId, [&result](const uint32_t &key, GlobalShareOption &value) {
            result[key] = value.shareOption;
            return true;
        });
    }
    for (const auto &pair : result) {
        funcResult[pair.first] = static_cast<int32_t>(pair.second);
    }
    return ERR_OK;
}

bool PasteboardService::IsSystemAppByFullTokenID(uint64_t tokenId)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "called token id: %{public}" PRIu64, tokenId);
    return (tokenId & SYSTEM_APP_MASK) == SYSTEM_APP_MASK;
}

int32_t PasteboardService::SetAppShareOptions(int32_t shareOptions)
{
    PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(PasteData::IsValidShareOption(shareOptions),
        static_cast<int32_t>(PasteboardError::INVALID_PARAM_ERROR), PASTEBOARD_MODULE_SERVICE,
        "shareOptions invalid, shareOptions=%{public}d", shareOptions);
    auto fullTokenId = IPCSkeleton::GetCallingFullTokenID();
    auto tokenId = IPCSkeleton::GetCallingTokenID();
    if (!IsSystemAppByFullTokenID(fullTokenId)) {
        if (shareOptions != ShareOption::InApp) {
            PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "param is invalid");
            return static_cast<int32_t>(PasteboardError::INVALID_PARAM_ERROR);
        }
        auto isManageGrant = PermissionUtils::IsPermissionGranted(MANAGE_PASTEBOARD_APP_SHARE_OPTION_PERMISSION,
            tokenId);
        if (!isManageGrant) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "No permission, token id: 0x%{public}x.", tokenId);
            return static_cast<int32_t>(PasteboardError::PERMISSION_VERIFICATION_ERROR);
        }
    }
    GlobalShareOption option = {.source = APP, .shareOption = static_cast<ShareOption>(shareOptions)};
    auto isAbsent = globalShareOptions_.ComputeIfAbsent(tokenId, [&option](const uint32_t &tokenId) {
        return option;
    });
    if (!isAbsent) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "Settings already exist, token id: 0x%{public}x.", tokenId);
        return static_cast<int32_t>(PasteboardError::INVALID_OPERATION_ERROR);
    }
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "Set token id: 0x%{public}x share options: %{public}d success.",
        tokenId, shareOptions);
    return 0;
}

int32_t PasteboardService::RemoveAppShareOptions()
{
    auto fullTokenId = IPCSkeleton::GetCallingFullTokenID();
    auto tokenId = IPCSkeleton::GetCallingTokenID();
    if (!IsSystemAppByFullTokenID(fullTokenId)) {
        auto isManageGrant = PermissionUtils::IsPermissionGranted(MANAGE_PASTEBOARD_APP_SHARE_OPTION_PERMISSION,
            tokenId);
        if (!isManageGrant) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "No permission, token id: 0x%{public}x.", tokenId);
            return static_cast<int32_t>(PasteboardError::PERMISSION_VERIFICATION_ERROR);
        }
    }
    std::map<uint32_t, GlobalShareOption> result;
    globalShareOptions_.ComputeIfPresent(tokenId, [&result](const uint32_t &key, GlobalShareOption &value) {
        result[key] = value;
        return true;
    });
    if (!result.empty()) {
        if (result[tokenId].source == APP) {
            globalShareOptions_.Erase(tokenId);
            PASTEBOARD_HILOGI(
                PASTEBOARD_MODULE_SERVICE, "Remove token id: 0x%{public}x share options success.", tokenId);
            return 0;
        } else {
            PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "Can not remove token id: 0x%{public}x.", tokenId);
            return 0;
        }
    }
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "This token id: 0x%{public}x not set.", tokenId);
    return 0;
}

void PasteboardService::UpdateShareOption(PasteData &pasteData)
{
    globalShareOptions_.ComputeIfPresent(
        pasteData.GetTokenId(), [&pasteData](const uint32_t &tokenId, GlobalShareOption &option) {
            pasteData.SetShareOption(option.shareOption);
            return true;
        });
}

bool PasteboardService::CheckMdmShareOption(PasteData &pasteData)
{
    bool result = false;
    globalShareOptions_.ComputeIfPresent(
        pasteData.GetTokenId(), [&result](const uint32_t &tokenId, GlobalShareOption &option) {
            if (option.source == MDM) {
                result = true;
            }
            return true;
        });
    return result;
}

bool PasteboardService::IsCallerUidValid()
{
    pid_t callingUid = IPCSkeleton::GetCallingUid();
    if (callingUid == EDM_UID || (uid_ != -1 && callingUid == uid_) || callingUid == RSS_UID) {
        return true;
    }
    PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "callingUid error: %{public}d.", callingUid);
    return false;
}

void PasteboardService::ThawInputMethod(pid_t imePid)
{
    userContextManager_->ThawInputMethod(imePid);
}

bool PasteboardService::IsNeedThaw(PasteboardEventStatus status)
{
    return userContextManager_->IsNeedThaw(status);
}

void PasteboardService::NotifyObservers(std::string bundleName, int32_t userId, PasteboardEventStatus status)
{
    observerManager_->NotifyObservers(bundleName, userId, status);
}

bool PasteboardService::SetPasteboardHistory(HistoryInfo &info)
{
    return dfxManager_->SetPasteboardHistory(info);
}

int PasteboardService::Dump(int fd, const std::vector<std::u16string> &args)
{
    return dfxManager_->Dump(fd, args);
}

std::string PasteboardService::GetTime()
{
    return PasteboardDfxManager::GetTime();
}

std::string PasteboardService::DumpUserHistory(int32_t userId) const
{
    return dfxManager_->DumpUserHistory(userId);
}

std::string PasteboardService::DumpHistory() const
{
    return dfxManager_->DumpHistory();
}

std::string PasteboardService::DumpUserData(int32_t userId)
{
    return dfxManager_->DumpUserData(userId);
}

std::string PasteboardService::DumpData()
{
    return dfxManager_->DumpData();
}

bool PasteboardService::IsFocusedApp(uint32_t tokenId)
{
    return userContextManager_->IsFocusedApp(tokenId);
}

void PasteboardService::InitPlugin(std::shared_ptr<ClipPlugin> clipPlugin)
{
    if (!clipPlugin) {
        return;
    }
    clipPlugin->RegisterPreSyncCallback(std::bind(&PasteboardService::PreEstablishP2PLinkCallback,
        this, std::placeholders::_1, std::placeholders::_2));
    clipPlugin->RegisterPreSyncMonitorCallback(std::bind(&PasteboardService::PreSyncSwitchMonitorCallback, this));
    clipPlugin->SetMaxLocalCapacity(maxLocalCapacity_.load() / SIZE_K / SIZE_K);
    int32_t mainDisplayUserId = ResolveMainDisplayUserId();
    if (mainDisplayUserId != ERROR_USERID) {
        clipPlugin->RegisterListeners(mainDisplayUserId);
    }
}

void PasteboardService::OnAccountSwitching(int32_t osAccountId)
{
    userContextManager_->OnAccountSwitching(osAccountId);
}

void PasteboardService::OnAccountSwitched(int32_t osAccountId)
{
    userContextManager_->OnAccountSwitched(osAccountId);
}

#ifdef PB_COCKPIT_PLATFORM_ENABLE
void PasteboardService::HandleSubProfileEvent(int32_t type, int32_t osAccountId)
{
    userContextManager_->HandleSubProfileEvent(type, osAccountId);
}
#endif

void PasteboardService::PreEstablishP2PLinkCallback(const std::string &networkId, ClipPlugin *clipPlugin)
{
    remoteDataManager_->PreEstablishP2PLinkCallback(networkId, clipPlugin);
}

void PasteboardService::PreSyncRemotePasteboardData()
{
    remoteDataManager_->PreSyncRemotePasteboardData();
}

void PasteboardService::PreSyncSwitchMonitorCallback()
{
    remoteDataManager_->PreSyncSwitchMonitorCallback();
}

void PasteboardService::RegisterPreSyncMonitor()
{
    remoteDataManager_->RegisterPreSyncMonitor();
}

void PasteboardService::UnRegisterPreSyncMonitor()
{
    remoteDataManager_->UnRegisterPreSyncMonitor();
}

FocusedAppInfo PasteboardService::GetFocusedAppInfo() const
{
    return userContextManager_->GetFocusedAppInfo();
}

void PasteboardService::SetPasteDataDot(PasteData &pasteData, const int32_t &userId)
{
    dfxManager_->SetPasteDataDot(pasteData, userId);
}

void PasteboardService::GetPasteDataDot(PasteData &pasteData, const std::string &bundleName, const int32_t &userId)
{
    dfxManager_->GetPasteDataDot(pasteData, bundleName, userId);
}

std::pair<std::shared_ptr<PasteData>, PasteDateResult> PasteboardService::GetDistributedData(
    const Event &event, int32_t user)
{
    return distributedManager_->GetDistributedData(event, user);
}

bool PasteboardService::IsConstraintEnabled(int32_t user)
{
    return distributedManager_->IsConstraintEnabled(user);
}

bool PasteboardService::IsDisallowDistributed()
{
    return distributedManager_->IsDisallowDistributed();
}

bool PasteboardService::IsNeedLink(PasteData &data)
{
    return distributedManager_->IsNeedLink(data);
}

bool PasteboardService::SetDistributedData(int32_t user, PasteData &data)
{
    return distributedManager_->SetDistributedData(user, data);
}

bool PasteboardService::SetCurrentDistributedData(PasteData &data, Event event)
{
    return distributedManager_->SetCurrentDistributedData(data, event);
}

bool PasteboardService::SetCurrentData()
{
    return distributedManager_->SetCurrentData();
}

int32_t PasteboardService::GetDistributedDelayEntry(const Event &evt, uint32_t recordId, const std::string &utdId,
    std::vector<uint8_t> &rawData)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "dataId:%{public}u, seqId:%{public}hu, expiration:%{public}" PRIu64
        ", recordId:%{public}u, type:%{public}s", evt.dataId, evt.seqId, evt.expiration, recordId, utdId.c_str());
    auto [hasData, data] = clips_.Find(evt.user);
    PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(hasData && data, static_cast<int32_t>(PasteboardError::NO_DATA_ERROR),
        PASTEBOARD_MODULE_SERVICE, "data not find, userId=%{public}u", evt.user);
    PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(evt.dataId == data->GetDataId(),
        static_cast<int32_t>(PasteboardError::INVALID_DATA_ID), PASTEBOARD_MODULE_SERVICE,
        "dataId=%{public}u mismatch, local=%{public}u", evt.dataId, data->GetDataId());

    std::shared_ptr<PasteDataRecord> record;
    {
        std::shared_lock<std::shared_mutex> read(pasteDataMutex_);
        record = data->GetRecordById(recordId);
        PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(record != nullptr,
            static_cast<int32_t>(PasteboardError::INVALID_RECORD_ID), PASTEBOARD_MODULE_SERVICE,
            "recordId=%{public}u invalid, max=%{public}zu",
            recordId, data->GetRecordCount());
    }

    PasteDataEntry entry;
    entry.SetUtdId(utdId);
    int32_t ret = GetLocalEntryValue(evt.user, *data, *record, entry);
    PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(ret == static_cast<int32_t>(PasteboardError::E_OK), ret,
        PASTEBOARD_MODULE_SERVICE, "get local entry failed, seqId=%{public}hu, dataId=%{public}u, recordId=%{public}u"
        ", type=%{public}s, ret=%{public}d", evt.seqId, evt.dataId, recordId, utdId.c_str(), ret);

    std::string mimeType = entry.GetMimeType();
    if (mimeType == MIMETYPE_TEXT_URI) {
        ret = ProcessDistributedDelayUri(evt.user, *data, entry, recordId, rawData);
    } else if (mimeType == MIMETYPE_TEXT_HTML) {
        ret = ProcessDistributedDelayHtml(*data, entry, rawData);
    } else {
        ret = ProcessDistributedDelayEntry(entry, rawData);
    }
    PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(ret == static_cast<int32_t>(PasteboardError::E_OK), ret,
        PASTEBOARD_MODULE_SERVICE, "process distributed entry failed, seqId=%{public}hu, dataId=%{public}u, "
        "recordId=%{public}u, type=%{public}s, ret=%{public}d", evt.seqId, evt.dataId, recordId, utdId.c_str(), ret);

    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "type=%{public}s, size=%{public}zu", utdId.c_str(), rawData.size());
    return static_cast<int32_t>(PasteboardError::E_OK);
}

int32_t PasteboardService::ProcessDistributedDelayUri(int32_t userId, PasteData &data, PasteDataEntry &entry,
    uint32_t recordId, std::vector<uint8_t> &rawData)
{
    auto uri = entry.ConvertToUri();
    PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(uri != nullptr, static_cast<int32_t>(PasteboardError::GET_ENTRY_VALUE_FAILED),
        PASTEBOARD_MODULE_SERVICE, "convert entry to uri failed");

    {
        std::unique_lock<std::shared_mutex> write(pasteDataMutex_);
        PasteboardWebController::GetInstance().CheckAppUriPermission(data);
        auto item = data.GetRecordById(recordId);
        PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(item != nullptr, static_cast<int32_t>(PasteboardError::INVALID_RECORD_ID),
            PASTEBOARD_MODULE_SERVICE, "record[%{public}u]invalid, max=%{public}zu", recordId, data.GetRecordCount());
        bool hasUriPerm = item->HasGrantUriPermission();
        PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(hasUriPerm, static_cast<int32_t>(PasteboardError::INVALID_URI_ERROR),
            PASTEBOARD_MODULE_SERVICE, "no permission, uri=%{private}s", uri->ToString().c_str());
    }
    std::string localUri = uri->ToString();
    std::vector<std::string> localUris = { localUri };
    std::unordered_map<std::string, HmdfsUriInfo> dfsUris;
    int32_t ret = Storage::DistributedFile::FileMountManager::GetDfsUrisDirFromLocal(localUris, userId, dfsUris);
    PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(ret == 0, ret, PASTEBOARD_MODULE_SERVICE,
        "generate distributed uri failed, uri=%{private}s", localUri.c_str());

    auto dfsUri = dfsUris.find(localUri);
    PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(dfsUri != dfsUris.end(), static_cast<int32_t>(PasteboardError::NO_DATA_ERROR),
        PASTEBOARD_MODULE_SERVICE, "dfsUris is null");
    std::string distributedUri = dfsUri->second.uriStr;
    size_t fileSize = dfsUri->second.fileSize;
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "uri: %{private}s -> %{private}s, fileSize=%{public}zu",
        localUri.c_str(), distributedUri.c_str(), fileSize);

    auto entryValue = entry.GetValue();
    if (std::holds_alternative<std::string>(entryValue)) {
        entry.SetValue(distributedUri);
    } else if (std::holds_alternative<std::shared_ptr<Object>>(entryValue)) {
        auto object = std::get<std::shared_ptr<Object>>(entryValue);
        auto newObject = std::make_shared<Object>();
        newObject->value_ = object->value_;
        newObject->value_[UDMF::FILE_URI_PARAM] = distributedUri;
        entry.SetValue(newObject);
        entry.SetFileSize(static_cast<int64_t>(fileSize));
    }

    bool encodeSucc = entry.Encode(rawData, true);
    PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(encodeSucc, static_cast<int32_t>(PasteboardError::DATA_ENCODE_ERROR),
        PASTEBOARD_MODULE_SERVICE, "encode uri failed");
    return static_cast<int32_t>(PasteboardError::E_OK);
}

int32_t PasteboardService::ProcessDistributedDelayHtml(PasteData &data, PasteDataEntry &entry,
    std::vector<uint8_t> &rawData)
{
    {
        std::unique_lock<std::shared_mutex> write(pasteDataMutex_);
        std::string bundleIndex = PasteBoardCommon::GetDirByAuthority(data.GetOriginAuthority());
        if (PasteboardWebController::GetInstance().SplitWebviewPasteData(data, bundleIndex, data.userId_)) {
            PasteboardWebController::GetInstance().SetWebviewPasteData(data, bundleIndex);
            PasteboardWebController::GetInstance().CheckAppUriPermission(data);
        }
    }

    PasteData tmp;

    auto entryValue = entry.GetValue();
    if (std::holds_alternative<std::shared_ptr<Object>>(entryValue)) {
        auto object = std::get<std::shared_ptr<Object>>(entryValue);
        auto newObject = std::make_shared<Object>();
        newObject->value_ = object->value_;
        auto newEntry = std::make_shared<PasteDataEntry>(entry.GetUtdId(), entry.GetMimeType(), EntryValue(newObject));
        auto record = std::make_shared<PasteDataRecord>();
        record->AddEntryByMimeType(MIMETYPE_TEXT_HTML, newEntry);
        tmp.AddRecord(record);
    } else {
        std::shared_ptr<std::string> html = entry.ConvertToHtml();
        PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(html != nullptr,
            static_cast<int32_t>(PasteboardError::GET_ENTRY_VALUE_FAILED),
            PASTEBOARD_MODULE_SERVICE, "convert to html failed");
        tmp.AddHtmlRecord(*html);
    }
    tmp.SetBundleInfo(data.GetBundleName(), data.GetAppIndex());
    tmp.SetOriginAuthority(data.GetOriginAuthority());
    tmp.SetTokenId(data.GetTokenId());
    std::string bundleIndex = PasteBoardCommon::GetDirByAuthority(data.GetOriginAuthority());
    if (PasteboardWebController::GetInstance().SplitWebviewPasteData(tmp, bundleIndex, data.userId_)) {
        PasteboardWebController::GetInstance().SetWebviewPasteData(tmp, bundleIndex);
        PasteboardWebController::GetInstance().CheckAppUriPermission(tmp);
        GenerateDistributedUri(tmp);
    }

    auto remoteVersionMin = moduleConfig_.GetRemoteDeviceMinVersion();
    bool encodeSucc = tmp.Encode(rawData, remoteVersionMin <= DistributedModuleConfig::Version::VERSION_FIVE);
    PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(encodeSucc, static_cast<int32_t>(PasteboardError::DATA_ENCODE_ERROR),
        PASTEBOARD_MODULE_SERVICE, "encode html failed");
    return static_cast<int32_t>(PasteboardError::E_OK);
}

int32_t PasteboardService::ProcessDistributedDelayEntry(PasteDataEntry &entry, std::vector<uint8_t> &rawData)
{
    bool encodeSucc = entry.Encode(rawData, true);
    PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(encodeSucc, static_cast<int32_t>(PasteboardError::DATA_ENCODE_ERROR),
        PASTEBOARD_MODULE_SERVICE, "encode entry failed, type=%{public}s", entry.GetUtdId().c_str());
    return static_cast<int32_t>(PasteboardError::E_OK);
}

int32_t PasteboardService::GetDistributedDelayData(const Event &evt, uint8_t version, std::vector<uint8_t> &rawData)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "dataId:%{public}u, seqId:%{public}hu, expiration:%{public}" PRIu64,
        evt.dataId, evt.seqId, evt.expiration);
    auto [hasData, data] = clips_.Find(evt.user);
    PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(hasData && data, static_cast<int32_t>(PasteboardError::NO_DATA_ERROR),
        PASTEBOARD_MODULE_SERVICE, "data not find, userId=%{public}u", evt.user);
    PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(evt.dataId == data->GetDataId(),
        static_cast<int32_t>(PasteboardError::INVALID_DATA_ID), PASTEBOARD_MODULE_SERVICE,
        "dataId=%{public}u mismatch, local=%{public}u", evt.dataId, data->GetDataId());

    int32_t ret = static_cast<int32_t>(PasteboardError::E_OK);
    if (version == 0) {
        ret = GetFullDelayPasteData(evt.user, *data);
    } else if (version == 1) {
        ret = GetDelayPasteRecord(evt.user, *data);
    }
    PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(ret == static_cast<int32_t>(PasteboardError::E_OK), ret,
        PASTEBOARD_MODULE_SERVICE, "get delay data failed, version=%{public}hhu", version);

    {
        std::unique_lock<std::shared_mutex> write(pasteDataMutex_);
        auto authorityInfo = data->GetOriginAuthority();
        data->SetBundleInfo(authorityInfo.first, authorityInfo.second);
        std::string bundleIndex = PasteBoardCommon::GetDirByAuthority(authorityInfo);
        PasteboardWebController::GetInstance().SplitWebviewPasteData(*data, bundleIndex, evt.user);
        PasteboardWebController::GetInstance().SetWebviewPasteData(*data, bundleIndex);
        PasteboardWebController::GetInstance().CheckAppUriPermission(*data);
    }
    GenerateDistributedUri(*data);

    auto remoteVersionMin = moduleConfig_.GetRemoteDeviceMinVersion();
    std::shared_lock<std::shared_mutex> read(pasteDataMutex_);
    bool encodeSucc = data->Encode(rawData, remoteVersionMin <= DistributedModuleConfig::Version::VERSION_FIVE);
    PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(encodeSucc, static_cast<int32_t>(PasteboardError::DATA_ENCODE_ERROR),
        PASTEBOARD_MODULE_SERVICE, "encode data failed, dataId:%{public}u, seqId:%{public}hu", evt.dataId, evt.seqId);

    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "size=%{public}zu", rawData.size());
    return static_cast<int32_t>(PasteboardError::E_OK);
}

int32_t PasteboardService::GetLocalEntryValue(int32_t userId, PasteData &data, PasteDataRecord &record,
    PasteDataEntry &value)
{
    std::string utdId = value.GetUtdId();
    {
        std::shared_lock<std::shared_mutex> read(pasteDataMutex_);
        auto entry = record.GetEntry(utdId);
        PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(entry != nullptr, static_cast<int32_t>(PasteboardError::INVALID_MIMETYPE),
            PASTEBOARD_MODULE_SERVICE, "entry is null, recordId=%{public}u, type=%{public}s", record.GetRecordId(),
            utdId.c_str());

        std::string mimeType = entry->GetMimeType();
        value.SetMimeType(mimeType);
        if (entry->HasContent(utdId)) {
            value.SetValue(entry->GetValue());
            return static_cast<int32_t>(PasteboardError::E_OK);
        }
    }

    auto [hasGetter, getter] = entryGetters_.Find(userId);
    PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(hasGetter && getter.first,
        static_cast<int32_t>(PasteboardError::NO_DELAY_GETTER), PASTEBOARD_MODULE_SERVICE,
        "entry getter not find, userId=%{public}d, dataId=%{public}u", userId, data.GetDataId());

    {
        std::shared_lock<std::shared_mutex> read(pasteDataMutex_);
        value.maxDataSize_ = maxLocalCapacity_.load() - data.rawDataSize_;
    }
    int32_t ret = getter.first->GetRecordValueByType(record.GetRecordId(), value);
    PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(ret == static_cast<int32_t>(PasteboardError::E_OK), ret,
        PASTEBOARD_MODULE_SERVICE, "get local entry failed, type=%{public}s, ret=%{public}d", utdId.c_str(), ret);

    {
        std::unique_lock<std::shared_mutex> write(pasteDataMutex_);
        if (data.rawDataSize_ + value.rawDataSize_ < maxLocalCapacity_.load()) {
            record.AddEntry(utdId, std::make_shared<PasteDataEntry>(value));
            data.rawDataSize_ += value.rawDataSize_;
            PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "add entry, dataSize=%{public}" PRId64
                ", entrySize=%{public}" PRId64, data.rawDataSize_, value.rawDataSize_);
        } else {
            PASTEBOARD_HILOGW(PASTEBOARD_MODULE_SERVICE, "no space, dataSize=%{public}" PRId64
                ", entrySize=%{public}" PRId64, data.rawDataSize_, value.rawDataSize_);
            return static_cast<int32_t>(PasteboardError::INVALID_DATA_SIZE);
        }
    }
    return static_cast<int32_t>(PasteboardError::E_OK);
}

int32_t PasteboardService::GetRemoteEntryValue(const AppInfo &appInfo, PasteData &data, PasteDataRecord &record,
    PasteDataEntry &entry)
{
    if (!IsCallerOnMainDisplay(appInfo.userId)) {
        return static_cast<int32_t>(PasteboardError::PLUGIN_IS_NULL);
    }
    auto clipPlugin = GetClipPlugin();
    PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(clipPlugin != nullptr, static_cast<int32_t>(PasteboardError::PLUGIN_IS_NULL),
        PASTEBOARD_MODULE_SERVICE, "plugin is null");

    auto [distRet, distEvt] = GetValidDistributeEvent(appInfo.userId);
    PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(distRet == static_cast<int32_t>(PasteboardError::E_OK) ||
        distRet == static_cast<int32_t>(PasteboardError::GET_SAME_REMOTE_DATA), distRet,
        PASTEBOARD_MODULE_SERVICE, "get distribute event failed, ret=%{public}d", distRet);

    std::vector<uint8_t> rawData;
    std::string utdId = entry.GetUtdId();
    int32_t ret = clipPlugin->GetPasteDataEntry(distEvt, record.GetRecordId(), utdId, rawData);
    PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(ret == 0, ret, PASTEBOARD_MODULE_SERVICE, "get remote raw data failed");

    std::string mimeType = entry.GetMimeType();
    if (mimeType == MIMETYPE_TEXT_HTML) {
        ret = ProcessRemoteDelayHtml(distEvt.deviceId, appInfo, rawData, data, record, entry);
        PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(ret == static_cast<int32_t>(PasteboardError::E_OK), ret,
            PASTEBOARD_MODULE_SERVICE, "process remote delay html failed");
        return static_cast<int32_t>(PasteboardError::E_OK);
    }

    PasteDataEntry tmpEntry;
    tmpEntry.Decode(rawData);
    entry.SetValue(tmpEntry.GetValue());
    entry.rawDataSize_ = static_cast<int64_t>(rawData.size());
    {
        std::unique_lock<std::shared_mutex> write(pasteDataMutex_);
        if (data.rawDataSize_ + entry.rawDataSize_ < maxLocalCapacity_.load()) {
            record.AddEntry(utdId, std::make_shared<PasteDataEntry>(entry));
            data.rawDataSize_ += entry.rawDataSize_;
            PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "add entry, dataSize=%{public}" PRId64
                ", entrySize=%{public}" PRId64, data.rawDataSize_, entry.rawDataSize_);
        } else {
            PASTEBOARD_HILOGW(PASTEBOARD_MODULE_SERVICE, "no space, dataSize=%{public}" PRId64
                ", entrySize=%{public}" PRId64, data.rawDataSize_, entry.rawDataSize_);
        }
    }

    if (mimeType != MIMETYPE_TEXT_URI) {
        return static_cast<int32_t>(PasteboardError::E_OK);
    }

    return ProcessRemoteDelayUri(distEvt.deviceId, appInfo, data, record, entry);
}

int32_t PasteboardService::ProcessRemoteDelayUri(const std::string &deviceId, const AppInfo &appInfo,
    PasteData &data, PasteDataRecord &record, PasteDataEntry &entry)
{
    auto uri = entry.ConvertToUri();
    PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(uri != nullptr, static_cast<int32_t>(PasteboardError::GET_ENTRY_VALUE_FAILED),
        PASTEBOARD_MODULE_SERVICE, "convert entry to uri failed");
    std::string distributedUri = uri->ToString();
    record.SetConvertUri(distributedUri);
    record.isConvertUriFromRemote = true;
    record.SetGrantUriPermission(true);

    int64_t uriFileSize = entry.GetFileSize();
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "uri=%{private}s, fileSize=%{public}" PRId64,
        distributedUri.c_str(), uriFileSize);
    if (uriFileSize > 0) {
        int64_t dataFileSize = data.GetFileSize();
        int64_t fileSize = (uriFileSize > INT64_MAX - dataFileSize) ? INT64_MAX : uriFileSize + dataFileSize;
        data.SetFileSize(fileSize);
    }
    std::map<uint32_t, std::vector<Uri>> grantUris = CheckUriPermission(
        data, std::make_pair(appInfo.bundleName, appInfo.appIndex));
    if (!grantUris.empty()) {
        EstablishP2PLink(deviceId, data.GetPasteId());
        int32_t ret = GrantUriPermission(grantUris, appInfo.tokenId, data.IsRemote());
        PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(ret == static_cast<int32_t>(PasteboardError::E_OK), ret,
            PASTEBOARD_MODULE_SERVICE, "grant remote uri failed, uri=%{private}s, ret=%{public}d",
            distributedUri.c_str(), ret);
    }
    return static_cast<int32_t>(PasteboardError::E_OK);
}

int32_t PasteboardService::ProcessRemoteDelayHtml(const std::string &remoteDeviceId, const AppInfo &appInfo,
    const std::vector<uint8_t> &rawData, PasteData &data, PasteDataRecord &record, PasteDataEntry &entry)
{
    PasteData tmpData;
    tmpData.Decode(rawData);
    auto htmlRecord = tmpData.GetRecordById(1);
    PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(htmlRecord != nullptr,
        static_cast<int32_t>(PasteboardError::GET_ENTRY_VALUE_FAILED), PASTEBOARD_MODULE_SERVICE, "record is null");
    auto htmlEntry = htmlRecord->GetEntryByMimeType(MIMETYPE_TEXT_HTML);
    PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(htmlEntry != nullptr,
        static_cast<int32_t>(PasteboardError::GET_ENTRY_VALUE_FAILED), PASTEBOARD_MODULE_SERVICE, "htmlEntry is null");
    entry.SetValue(htmlEntry->GetValue());
    entry.rawDataSize_ = static_cast<int64_t>(rawData.size());
    {
        std::unique_lock<std::shared_mutex> write(pasteDataMutex_);
        if (data.rawDataSize_ + entry.rawDataSize_ < maxLocalCapacity_.load()) {
            record.AddEntry(entry.GetUtdId(), std::make_shared<PasteDataEntry>(entry));
            data.rawDataSize_ += entry.rawDataSize_;
            PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "add entry, dataSize=%{public}" PRId64
                ", entrySize=%{public}" PRId64, data.rawDataSize_, entry.rawDataSize_);
        } else {
            PASTEBOARD_HILOGW(PASTEBOARD_MODULE_SERVICE, "no space, dataSize=%{public}" PRId64
                ", entrySize=%{public}" PRId64, data.rawDataSize_, entry.rawDataSize_);
        }

        PASTEBOARD_CHECK_AND_RETURN_RET_LOGD(htmlRecord->GetFrom() != 0, static_cast<int32_t>(PasteboardError::E_OK),
            PASTEBOARD_MODULE_SERVICE, "no uri");

        data.SetTag(PasteData::WEBVIEW_PASTEDATA_TAG);
        uint32_t htmlRecordId = record.GetRecordId();
        record.SetFrom(htmlRecordId);
        for (auto &recordItem : tmpData.AllRecords()) {
            if (recordItem == nullptr) {
                continue;
            }
            if (!recordItem->GetConvertUri().empty()) {
                recordItem->isConvertUriFromRemote = true;
            }
            if (recordItem->GetFrom() > 0 && recordItem->GetRecordId() != recordItem->GetFrom()) {
                recordItem->SetFrom(htmlRecordId);
                data.AddRecord(*recordItem);
            }
        }
    }
    return ProcessRemoteDelayHtmlInner(remoteDeviceId, appInfo, tmpData, data, entry);
}

int32_t PasteboardService::ProcessRemoteDelayHtmlInner(const std::string &remoteDeviceId, const AppInfo &appInfo,
    PasteData &tmpData, PasteData &data, PasteDataEntry &entry)
{
    int64_t htmlFileSize = tmpData.GetFileSize();
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "htmlFileSize=%{public}" PRId64, htmlFileSize);
    if (htmlFileSize > 0) {
        int64_t dataFileSize = data.GetFileSize();
        int64_t fileSize = (htmlFileSize > INT64_MAX - dataFileSize) ? INT64_MAX : htmlFileSize + dataFileSize;
        data.SetFileSize(fileSize);
    }

    bool isInvalid = PasteboardWebController::GetInstance().RemoveInvalidUri(entry);
    PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(!isInvalid, static_cast<int32_t>(PasteboardError::INVALID_URI_ERROR),
        PASTEBOARD_MODULE_SERVICE, "uri invalid");

    std::map<uint32_t, std::vector<Uri>> grantUris = CheckUriPermission(
        data, std::make_pair(appInfo.bundleName, appInfo.appIndex));
    if (!grantUris.empty()) {
        EstablishP2PLink(remoteDeviceId, data.GetPasteId());
        int32_t ret = GrantUriPermission(grantUris, appInfo.tokenId, data.IsRemote());
        PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(ret == static_cast<int32_t>(PasteboardError::E_OK), ret,
            PASTEBOARD_MODULE_SERVICE, "grant to %{public}s failed, ret=%{public}d", appInfo.bundleName.c_str(), ret);
    }

    tmpData.SetOriginAuthority(data.GetOriginAuthority());
    tmpData.SetTokenId(data.GetTokenId());
    tmpData.SetRemote(data.IsRemote());
    SetLocalPasteFlag(tmpData.IsRemote(), appInfo.tokenId, tmpData);
    int32_t ret = PostProcessDelayHtmlEntry(tmpData, appInfo, entry);
    PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(ret == static_cast<int32_t>(PasteboardError::E_OK), ret,
        PASTEBOARD_MODULE_SERVICE, "post process remote html failed, ret=%{public}d", ret);
    return static_cast<int32_t>(PasteboardError::E_OK);
}

int32_t PasteboardService::GetFullDelayPasteData(int32_t userId, PasteData &data)
{
    auto [hasGetter, getter] = entryGetters_.Find(userId);
    PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(hasGetter && getter.first,
        static_cast<int32_t>(PasteboardError::NO_DELAY_GETTER), PASTEBOARD_MODULE_SERVICE,
        "entry getter not find, userId=%{public}d, dataId=%{public}u", userId, data.GetDataId());

    std::vector<DelayEntryInfo> delayEntryInfos;
    {
        std::shared_lock<std::shared_mutex> read(pasteDataMutex_);
        delayEntryInfos = DelayManager::GetAllDelayEntryInfo(data);
    }
    PASTEBOARD_CHECK_AND_RETURN_RET_LOGI(!delayEntryInfos.empty(), static_cast<int32_t>(PasteboardError::E_OK),
        PASTEBOARD_MODULE_SERVICE, "no delay entry");
    DelayManager::GetLocalEntryValue(delayEntryInfos, getter.first, data);
    {
        std::unique_lock<std::shared_mutex> write(pasteDataMutex_);
        std::string bundleIndex = PasteBoardCommon::GetDirByAuthority(data.GetOriginAuthority());
        PasteboardWebController::GetInstance().SplitWebviewPasteData(data, bundleIndex, userId);
        PasteboardWebController::GetInstance().SetWebviewPasteData(data, bundleIndex);
        PasteboardWebController::GetInstance().CheckAppUriPermission(data);
    }
    {
        std::shared_lock<std::shared_mutex> read(pasteDataMutex_);
        clips_.ComputeIfPresent(userId, [&data](auto, auto &value) {
            if (data.GetDataId() != value->GetDataId()) {
                PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE,
                    "set data fail, data is out time, pre dataId is %{public}d, cur dataId is %{public}d",
                    data.GetDataId(), value->GetDataId());
                return true;
            }
            value = std::make_shared<PasteData>(data);
            return true;
        });
    }
    return static_cast<int32_t>(PasteboardError::E_OK);
}

int32_t PasteboardService::SyncDelayedData()
{
    auto tokenId = IPCSkeleton::GetCallingTokenID();
    auto appInfo = GetAppInfo(tokenId);
    auto [hasData, data] = clips_.Find(appInfo.userId);
    PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(hasData && data, static_cast<int32_t>(PasteboardError::NO_DATA_ERROR),
        PASTEBOARD_MODULE_SERVICE, "data not find, userId=%{public}u", appInfo.userId);
    PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(tokenId == data->GetTokenId(),
        static_cast<int32_t>(PasteboardError::INVALID_TOKEN_ID), PASTEBOARD_MODULE_SERVICE,
        "tokenId=%{public}u mismatch, local=%{public}u", tokenId, data->GetTokenId());

    int32_t ret = GetFullDelayPasteData(appInfo.userId, *data);
    PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(ret == static_cast<int32_t>(PasteboardError::E_OK), ret,
        PASTEBOARD_MODULE_SERVICE, "get full delay failed, ret=%{public}d", ret);

    std::thread thread([=, userId = appInfo.userId, data = data] {
        std::unique_lock<std::shared_mutex> write(pasteDataMutex_);
        PASTEBOARD_CHECK_AND_RETURN_LOGE(data != nullptr, PASTEBOARD_MODULE_SERVICE, "sync delayed data is null");
        data->RemoveEmptyEntry();
        clips_.ComputeIfPresent(userId, [=](auto, auto &value) {
            if (data->GetDataId() == value->GetDataId()) {
                value = std::move(data);
            }
            return true;
        });
    });
    PasteBoardCommonUtils::SetThreadTaskName(thread, "SyncDelayedData");
    thread.detach();
    return ERR_OK;
}

void PasteboardService::GenerateDistributedUri(PasteData &data)
{
    uriPermissionManager_->GenerateDistributedUri(data);
}

std::shared_ptr<ClipPlugin> PasteboardService::GetClipPlugin()
{
    return distributedManager_->GetClipPlugin();
}

bool PasteboardService::IsCallerOnMainDisplay(int32_t userId)
{
    return userContextManager_->IsCallerOnMainDisplay(userId);
}

void PasteboardService::CleanDistributedData(int32_t user)
{
    distributedManager_->CleanDistributedData(user);
}

bool PasteboardService::IsValidCurrentEvent()
{
    return distributedManager_->IsValidCurrentEvent();
}

void PasteboardService::CloseDistributedStore(int32_t user, bool isNeedClear)
{
    distributedManager_->CloseDistributedStore(user, isNeedClear);
}

void PasteboardService::OnConfigChange(bool isOn)
{
    distributedManager_->OnConfigChange(isOn);
}

void PasteboardService::OnConfigChangeInner(bool isOn)
{
    distributedManager_->OnConfigChangeInner(isOn);
}

std::string PasteboardService::GetAppLabel(uint32_t tokenId)
{
    return userContextManager_->GetAppLabel(tokenId);
}

bool PasteboardService::IsDefaultIME(const AppInfo &appInfo)
{
    return PasteboardUserContextManager::IsDefaultIME(appInfo);
}

void PasteboardService::ShowHintToast(const AppInfo &appInfo, PasteData &pasteData)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE,
        "[TOAST_DBG] ShowHintToast begin, tokenId=%{public}u", appInfo.tokenId);
    if (ShouldSkipToast(appInfo, pasteData)) {
        return;
    }
    if (CheckAndRecordHint(appInfo.tokenId, appInfo.userId)) {
        return;
    }
    auto appName = GetAppLabel(appInfo.tokenId);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE,
        "[TOAST_DBG] GetAppLabel returned appName=%{public}s", appName.c_str());
    uint64_t displayId = 0;
    AccountSA::OsAccountManager::GetForegroundOsAccountDisplayId(appInfo.userId, displayId);
    PasteboardDialog::ToastMessageInfo message;
    message.appName = appName;
    message.displayId = static_cast<int32_t>(displayId);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE,
        "[TOAST_DBG] starting thread to call ShowToast, appName=%{public}s",
        message.appName.c_str());
    std::thread thread([message]() {
        PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE,
            "[TOAST_DBG] in thread, calling PasteboardDialog::ShowToast");
        PasteboardDialog::ShowToast(message);
        PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE,
            "[TOAST_DBG] in thread, PasteboardDialog::ShowToast returned");
    });
    thread.detach();
}

bool PasteboardService::ShouldSkipToast(const AppInfo &appInfo, PasteData &pasteData)
{
    PASTEBOARD_CHECK_AND_RETURN_RET_LOGI(!pasteData.IsDraggedData(), true,
        PASTEBOARD_MODULE_SERVICE, "[TOAST_DBG] skip, dragged data");
    auto dataTokenId = pasteData.GetTokenId();
    PASTEBOARD_CHECK_AND_RETURN_RET_LOGI(dataTokenId != appInfo.tokenId, true,
        PASTEBOARD_MODULE_SERVICE, "[TOAST_DBG] skip, self read");
    PASTEBOARD_CHECK_AND_RETURN_RET_LOGI(appInfo.tokenType == ATokenTypeEnum::TOKEN_HAP, true,
        PASTEBOARD_MODULE_SERVICE, "[TOAST_DBG] skip, not HAP");
    PASTEBOARD_CHECK_AND_RETURN_RET_LOGI(appInfo.userId != ERROR_USERID, true,
        PASTEBOARD_MODULE_SERVICE, "[TOAST_DBG] skip, userId invalid");
    PASTEBOARD_CHECK_AND_RETURN_RET_LOGI(!IsDefaultIME(appInfo), true,
        PASTEBOARD_MODULE_SERVICE, "[TOAST_DBG] skip, default IME");
    PASTEBOARD_CHECK_AND_RETURN_RET_LOGI(switch_.GetAccessToastSwitch(appInfo.userId), true,
        PASTEBOARD_MODULE_SERVICE, "[TOAST_DBG] skip, switch off");
    return false;
}

bool PasteboardService::CheckAndRecordHint(uint32_t tokenId, int32_t userId)
{
    std::lock_guard<std::mutex> lck(hintMutex_);
    auto hintItem = hints_.find(userId);
    if (hintItem != hints_.end()) {
        if (std::find(hintItem->second.begin(), hintItem->second.end(), tokenId)
            != hintItem->second.end()) {
            PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE,
                "[TOAST_DBG] skip, already hinted for tokenId=%{public}u", tokenId);
            return true;
        }
    }
    hints_[userId].emplace_back(tokenId);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE,
        "[TOAST_DBG] hints_ added tokenId=%{public}u for userId=%{public}d", tokenId, userId);
    return false;
}

sptr<AppExecFwk::IBundleMgr> PasteboardService::GetAppBundleManager()
{
    return userContextManager_->GetAppBundleManager();
}

void PasteboardService::ChangeStoreStatus(int32_t userId)
{
    distributedManager_->ChangeStoreStatus(userId);
}

ClipPlugin::GlobalEvent PasteboardService::GetCurrentEvent() const
{
    std::lock_guard<std::mutex> lock(currentEventMutex_);
    return currentEvent_;
}

void PasteboardService::SetCurrentEvent(ClipPlugin::GlobalEvent event)
{
    std::lock_guard<std::mutex> lock(currentEventMutex_);
    currentEvent_ = std::move(event);
}

void PasteboardService::ClearUriOnUninstall(int32_t userId, int32_t tokenId)
{
    uriPermissionManager_->ClearUriOnUninstall(userId, tokenId);
}

void PasteboardService::ClearUriOnUninstall(std::shared_ptr<PasteData> pasteData)
{
    uriPermissionManager_->ClearUriOnUninstall(pasteData);
}

bool PasteboardService::SubscribeKeyboardEvent()
{
    return userContextManager_->SubscribeKeyboardEvent();
}

void PasteboardService::PasteboardEventSubscriber()
{
    userContextManager_->PasteboardEventSubscriber();
}

void PasteboardService::CommonEventSubscriber()
{
    userContextManager_->CommonEventSubscriber();
}

void PasteboardService::AccountStateSubscriber()
{
    userContextManager_->AccountStateSubscriber();
}

#ifdef PB_COCKPIT_PLATFORM_ENABLE
void PasteboardService::SubProfileSubscriber()
{
    userContextManager_->SubProfileSubscriber();
}

void PasteboardService::SubProfileUnsubscriber()
{
    userContextManager_->SubProfileUnsubscriber();
}
#endif // PB_COCKPIT_PLATFORM_ENABLE

void PasteboardService::RemoveObserverByPid(int32_t userId, pid_t pid, ObserverMap &observerMap)
{
    observerManager_->RemoveObserverByPid(userId, pid, observerMap);
}

int32_t PasteboardService::AppExit(pid_t pid, int32_t userId)
{
    fuse_->OnAppExit(pid, userId);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "pid %{public}d exit, userId %{public}d.", pid, userId);
    PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(userId != ERROR_USERID,
        static_cast<int32_t>(PasteboardError::INVALID_USERID_ERROR), PASTEBOARD_MODULE_SERVICE, "invalid userId");
    RemoveObserverByPid(userId, pid, observerLocalChangedMap_);
    RemoveObserverByPid(userId, pid, observerRemoteChangedMap_);
    RemoveObserverByPid(COMMON_USERID, pid, observerEventMap_);
    entityObserverMap_.Erase(pid);
    DisposableManager::GetInstance().RemoveDisposableInfo(pid, false);
    ClearInputMethodPidByPid(userId, pid);
    std::vector<std::string> networkIds;
    {
        std::lock_guard<std::mutex> tmpMutex(pasteSessionsMutex_);
        pasteSessions_.EraseIf([pid, &networkIds, this](auto &networkId, auto &pidMap) {
            pidMap.EraseIf([pid, this, networkId](const auto &key, const auto &value) {
                if (value.callPid == pid) {
                    PasteStart(networkId);
                    return true;
                }
                return false;
            });
            if (pidMap.Empty()) {
                networkIds.emplace_back(networkId);
                return true;
            }
            return false;
        });
    }
    for (const auto &id : networkIds) {
        p2pLinkManager_.Release(id);
    }
    bool isExist = clients_.ComputeIfPresent(pid, [pid](auto, auto &value) {
        PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "find client death recipient succeed, pid=%{public}d", pid);
        PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(value.first != nullptr && value.second != nullptr, false,
            PASTEBOARD_MODULE_SERVICE, "client death recipient is null");
        value.first->RemoveDeathRecipient(value.second);
        return false;
    });
    PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(isExist, static_cast<int32_t>(PasteboardError::NO_DATA_ERROR),
        PASTEBOARD_MODULE_SERVICE, "find client death recipient failed, pid=%{public}d", pid);
    return ERR_OK;
}

void PasteboardService::PasteboardDeathRecipient::OnRemoteDied(const wptr<IRemoteObject> &remote)
{
    (void)remote;
    service_.AppExit(pid_, userId_);
}

PasteboardService::PasteboardDeathRecipient::PasteboardDeathRecipient(
    PasteboardService &service, pid_t pid, int32_t userId) : service_(service), pid_(pid), userId_(userId)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE,
        "Construct Pasteboard Client Death Recipient, pid: %{public}d, userId: %{public}d", pid, userId);
}

int32_t PasteboardService::RegisterClientDeathObserver(const sptr<IRemoteObject> &observer)
{
    pid_t pid = IPCSkeleton::GetCallingPid();
    int32_t userId = GetAppInfo(IPCSkeleton::GetCallingTokenID()).userId;
    PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(userId != ERROR_USERID,
        static_cast<int32_t>(PasteboardError::INVALID_USERID_ERROR), PASTEBOARD_MODULE_SERVICE, "invalid userId");
    bool isAbsent = clients_.ComputeIfAbsent(pid, [this, &observer, pid, userId](auto) {
        sptr<PasteboardDeathRecipient> deathRecipient = sptr<PasteboardDeathRecipient>::MakeSptr(*this, pid, userId);
        observer->AddDeathRecipient(deathRecipient);
        return std::make_pair(observer, deathRecipient);
    });
    if (!isAbsent) {
        PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "client death observer already registered, pid: %{public}d", pid);
    }
    return ERR_OK;
}

int32_t PasteboardService::DetachPasteboard()
{
    pid_t pid = IPCSkeleton::GetCallingPid();
    return AppExit(pid, GetAppInfo(IPCSkeleton::GetCallingTokenID()).userId);
}

std::function<void(const OHOS::MiscServices::Event &)> PasteboardService::RemotePasteboardChange()
{
    return distributedManager_->RemotePasteboardChange();
}

int32_t PasteboardService::CallbackEnter(uint32_t code)
{
    if (!IPCSkeleton::IsLocalCalling()) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "invalid request, only support local, cmd:%{public}u", code);
        return ERR_TRANSACTION_FAILED;
    }
    if (code == static_cast<uint32_t>(IPasteboardServiceIpcCode::COMMAND_HAS_PASTE_DATA)) {
        return ERR_NONE;
    }
    pid_t pid = IPCSkeleton::GetCallingPid();
    pid_t uid = IPCSkeleton::GetCallingUid();
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "pid:%{public}d, uid:%{public}d, cmd:%{public}u", pid, uid, code);
    return ERR_NONE;
}

int32_t PasteboardService::CallbackExit(uint32_t code, int32_t result)
{
    if (code == static_cast<uint32_t>(IPasteboardServiceIpcCode::COMMAND_HAS_PASTE_DATA)) {
        return ERR_NONE;
    }
    pid_t pid = IPCSkeleton::GetCallingPid();
    pid_t uid = IPCSkeleton::GetCallingUid();
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "pid:%{public}d, uid:%{public}d, cmd:%{public}u, ret:%{public}d",
        pid, uid, code, result);
    return ERR_NONE;
}

std::vector<uint8_t> PasteboardService::EncodeMimeTypes(const std::vector<std::string> &mimeTypes)
{
    return distributedManager_->EncodeMimeTypes(mimeTypes);
}

std::vector<std::string> PasteboardService::DecodeMimeTypes(const std::vector<uint8_t> &rawData)
{
    return distributedManager_->DecodeMimeTypes(rawData);
}
} // namespace MiscServices
} // namespace OHOS