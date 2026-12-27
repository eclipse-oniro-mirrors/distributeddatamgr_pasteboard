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

#include "pasteboard_user_context_manager.h"

#include "pasteboard_service.h"

#include "accesstoken_kit.h"
#include "common_event_manager.h"
#include "input_method_controller.h"
#include "ipc_skeleton.h"
#include "iservice_registry.h"
#include "os_account_manager.h"
#include "pasteboard_ability_manager.h"
#include "pasteboard_common.h"
#include "pasteboard_dialog.h"
#include "pasteboard_error.h"
#include "pasteboard_hilog.h"
#include "res_sched_client.h"
#include "eventcenter/pasteboard_event.h"
#ifdef SCENE_BOARD_ENABLE
#include "window_manager_lite.h"
#else
#include "window_manager.h"
#endif
#ifdef PB_COCKPIT_PLATFORM_ENABLE
#include "os_account_subprofile_client.h"
#endif

namespace OHOS::MiscServices {
namespace {
constexpr const char *PASTEBOARD_SERVICE_SA_NAME = "pasteboard_service";
constexpr const char *PASTEBOARD_SERVICE_NAME = "PasteboardService";
} // namespace

PasteboardUserContextManager::PasteboardUserContextManager(PasteboardService &service) : service_(service) {}

AppInfo PasteboardUserContextManager::GetAppInfo(uint32_t tokenId, int32_t userId) const
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "GetAppInfo: tokenId=%{public}u, userId=%{public}d", tokenId, userId);
    AppInfo info;
    info.tokenId = tokenId;
    info.tokenType = AccessTokenKit::GetTokenTypeFlag(tokenId);
    if (info.tokenType == ATokenTypeEnum::TOKEN_HAP) {
        FillHapAppInfo(tokenId, info);
        PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE,
            "GetAppInfo complete: bundleName=%{public}s, userId=%{public}d, tokenType=%{public}d",
            info.bundleName.c_str(), info.userId, info.tokenType);
        return info;
    }
    info.userId = (userId > 0) ? userId : ResolveMainDisplayUserId();
    if (info.tokenType == ATokenTypeEnum::TOKEN_NATIVE || info.tokenType == ATokenTypeEnum::TOKEN_SHELL) {
        FillNativeAppInfo(tokenId, info);
    }
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE,
        "GetAppInfo complete: bundleName=%{public}s, userId=%{public}d, tokenType=%{public}d",
        info.bundleName.c_str(), info.userId, info.tokenType);
    return info;
}

int32_t PasteboardUserContextManager::GetAndCheckByUserAppInfo(AppInfo &outAppInfo, int32_t userId) const
{
    outAppInfo = GetAppInfo(IPCSkeleton::GetCallingTokenID(), userId);
    PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(outAppInfo.tokenType == ATokenTypeEnum::TOKEN_NATIVE,
        static_cast<int32_t>(PasteboardError::INVALID_USERID_ERROR), PASTEBOARD_MODULE_SERVICE,
        "ByUser caller not TOKEN_NATIVE, userId=%{public}d", userId);
    PASTEBOARD_CHECK_AND_RETURN_RET_LOGE(IsValidUserId(outAppInfo.userId),
        static_cast<int32_t>(PasteboardError::INVALID_USERID_ERROR), PASTEBOARD_MODULE_SERVICE,
        "ByUser invalid userId=%{public}d", userId);
    return ERR_OK;
}

void PasteboardUserContextManager::FillHapAppInfo(uint32_t tokenId, AppInfo &info) const
{
    HapTokenInfo hapInfo;
    if (AccessTokenKit::GetHapTokenInfo(tokenId, hapInfo) != 0) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "get hap token info fail.");
        info.userId = -1;
        return;
    }
    info.bundleName = hapInfo.bundleName;
    info.appIndex = hapInfo.instIndex;
    info.userId = hapInfo.userID;
}

void PasteboardUserContextManager::FillNativeAppInfo(uint32_t tokenId, AppInfo &info) const
{
    NativeTokenInfo tokenInfo;
    if (AccessTokenKit::GetNativeTokenInfo(tokenId, tokenInfo) != 0) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "get native token info fail.");
        return;
    }
    info.bundleName = tokenInfo.processName;
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE,
        "GetAppInfo Native: bundleName=%{public}s, userId=%{public}d", info.bundleName.c_str(), info.userId);
}

std::string PasteboardUserContextManager::GetAppBundleName(const AppInfo &appInfo)
{
    std::string bundleName;
    if (appInfo.userId != ERROR_USERID) {
        bundleName = appInfo.bundleName;
    } else {
        bundleName = "error";
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "GetAppInfo error");
    }
    return bundleName;
}

int32_t PasteboardUserContextManager::GetCurrentAccountId() const
{
    if (service_.userContextResolver_ == nullptr) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "resolver is null.");
        return ERROR_USERID;
    }
    auto context = service_.userContextResolver_->ResolveCallingUser();
    int32_t userId = context.isValid ? context.userId : ERROR_USERID;
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "GetCurrentAccountId: return userId=%{public}d, isValid=%{public}d",
        userId, context.isValid);
    return userId;
}

UserContext PasteboardUserContextManager::ResolveEventUser(const EventFwk::CommonEventData &data) const
{
    if (service_.userContextResolver_ == nullptr) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "resolver is null.");
        return {};
    }
    return service_.userContextResolver_->ResolveEventUser(data);
}

UserContext PasteboardUserContextManager::ResolveUserIdFromWant(const AAFwk::Want &want) const
{
    if (service_.userContextResolver_ == nullptr) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "resolver is null.");
        return {};
    }
    return service_.userContextResolver_->ResolveUserIdFromWant(want);
}

std::vector<UserContext> PasteboardUserContextManager::ResolveForegroundUsers() const
{
    if (service_.userContextResolver_ == nullptr) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "resolver is null.");
        return {};
    }
    return service_.userContextResolver_->ResolveForegroundUsers();
}

int32_t PasteboardUserContextManager::ResolveMainDisplayUserId() const
{
    if (service_.userContextResolver_ == nullptr) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "resolver is null.");
        return ERROR_USERID;
    }
    auto context = service_.userContextResolver_->ResolveMainDisplayUser();
    int32_t userId = context.isValid ? context.userId : ERROR_USERID;
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE,
        "ResolveMainDisplayUserId: return userId=%{public}d, isValid=%{public}d", userId, context.isValid);
    return userId;
}

int32_t PasteboardUserContextManager::ClearByEventUser(int32_t userId)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "enter, clips_.Size=%{public}zu, userId=%{public}d",
        service_.clips_.Size(), userId);
    if (userId == ERROR_USERID) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "userId invalid.");
        return static_cast<int32_t>(PasteboardError::INVALID_USERID_ERROR);
    }
    AppInfo appInfo;
    appInfo.bundleName = PASTEBOARD_SERVICE_NAME;
    appInfo.tokenType = ATokenTypeEnum::TOKEN_NATIVE;
    appInfo.userId = userId;
    appInfo.tokenId = IPCSkeleton::GetSelfTokenID();
    return service_.ClearInner(appInfo);
}

void PasteboardUserContextManager::ClearByResolvedUser(int32_t userId)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "ClearByResolvedUser: userId=%{public}d", userId);
    if (userId == ERROR_USERID) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "clear resolved user failed, userId invalid");
        return;
    }
    AppInfo appInfo;
    appInfo.userId = userId;
    appInfo.bundleName = PASTEBOARD_SERVICE_NAME;
    appInfo.tokenType = ATokenTypeEnum::TOKEN_NATIVE;
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "ClearByResolvedUser: calling ClearInner for userId=%{public}d",
        userId);
    service_.ClearInner(appInfo);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "ClearByResolvedUser completed: userId=%{public}d", userId);
}

ScreenEvent PasteboardUserContextManager::GetScreenStatus(int32_t userId)
{
    auto [found, status] = service_.screenStatusMap_.Find(userId);
    if (found) {
        return status;
    }
    PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "screen status not found for userId=%{public}d", userId);
    return ScreenEvent::Default;
}

void PasteboardUserContextManager::SetInputMethodPid(int32_t userId, pid_t callPid)
{
    auto imc = InputMethodController::GetInstance();
    if (imc == nullptr) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "InputMethodController is nullptr!");
        return;
    }
    auto isImePid = imc->IsCurrentImeByPid(callPid, userId);
    if (isImePid) {
        service_.imeMap_.InsertOrAssign(userId, callPid);
        PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "set inputMethod userId = %{public}d, pid = %{public}d",
            userId, callPid);
    }
}

void PasteboardUserContextManager::ClearInputMethodPidByPid(int32_t userId, pid_t callPid)
{
    auto [hasPid, pid] = service_.imeMap_.Find(userId);
    if (hasPid && callPid == pid) {
        service_.imeMap_.Erase(userId);
        PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "clear inputMethod userId = %{public}d, pid = %{public}d",
            userId, callPid);
    }
}

void PasteboardUserContextManager::ThawInputMethod(pid_t imePid)
{
    auto type = ResourceSchedule::ResType::RES_TYPE_SA_CONTROL_APP_EVENT;
    auto statusStart = ResourceSchedule::ResType::SaControlAppStatus::SA_START_APP;
    auto statusStop = ResourceSchedule::ResType::SaControlAppStatus::SA_STOP_APP;

    std::unordered_map<std::string, std::string> payload = {
        { "saId", std::to_string(PASTEBOARD_SERVICE_ID) },
        { "saName", PASTEBOARD_SERVICE_SA_NAME },
        { "extensionType", std::to_string(static_cast<int32_t>(AppExecFwk::ExtensionAbilityType::INPUTMETHOD)) },
        { "pid", std::to_string(imePid) } };
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "report RSS need thaw:pid = %{public}d", imePid);
    ResourceSchedule::ResSchedClient::GetInstance().ReportData(type, statusStart, payload);
    ResourceSchedule::ResSchedClient::GetInstance().ReportData(type, statusStop, payload); // will stop after 6s
}

bool PasteboardUserContextManager::IsNeedThaw(PasteboardEventStatus status)
{
    if (status == PasteboardEventStatus::PASTEBOARD_READ) {
        return false;
    }
    int32_t userId = GetAppInfo(IPCSkeleton::GetCallingTokenID()).userId;
    if (userId == ERROR_USERID) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "userId invalid.");
        return false;
    }
    auto imc = InputMethodController::GetInstance();
    if (imc == nullptr) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "InputMethodController is nullptr!");
        return false;
    }
    std::shared_ptr<Property> property;
    int32_t ret = imc->GetDefaultInputMethod(property, userId);
    if (ret != ErrorCode::NO_ERROR || property == nullptr) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "default input method is nullptr!");
        return false;
    }
    return true;
}

bool PasteboardUserContextManager::IsFocusedApp(uint32_t tokenId)
{
    if (AccessTokenKit::GetTokenTypeFlag(tokenId) != ATokenTypeEnum::TOKEN_HAP) {
        PASTEBOARD_HILOGD(PASTEBOARD_MODULE_SERVICE, "caller is not application");
        return true;
    }
    int32_t userId = GetAppInfo(tokenId).userId;
    if (userId == ERROR_USERID) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "userId invalid.");
        return false;
    }
    FocusChangeInfo info;
#ifdef SCENE_BOARD_ENABLE
    WindowManagerLite::GetInstance(userId).GetFocusWindowInfo(info);
#else
    WindowManager::GetInstance(userId).GetFocusWindowInfo(info);
#endif
    auto callPid = IPCSkeleton::GetCallingPid();
    if (callPid == info.pid_) {
        PASTEBOARD_HILOGD(PASTEBOARD_MODULE_SERVICE, "pid is same, it is focused app");
        return true;
    }
    uint64_t displayId = 0;
    auto dispRet = AccountSA::OsAccountManager::GetForegroundOsAccountDisplayId(userId, displayId);
    if (dispRet != ERR_OK) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "get foreground display id failed, ret=%{public}d", dispRet);
        return false;
    }
    bool isFocused = false;
    int32_t ret = PasteboardAbilityManager::CheckUIExtensionIsFocused(tokenId, displayId, isFocused);
    PASTEBOARD_HILOGD(PASTEBOARD_MODULE_SERVICE, "check result:%{public}d, isFocused:%{public}d", ret, isFocused);
    return ret == NO_ERROR && isFocused;
}

FocusedAppInfo PasteboardUserContextManager::GetFocusedAppInfo() const
{
    FocusedAppInfo appInfo = { 0 };
    int32_t userId = GetAppInfo(IPCSkeleton::GetCallingTokenID()).userId;
    if (userId == ERROR_USERID) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "userId invalid.");
        return appInfo;
    }
    FocusChangeInfo info;
    std::vector<sptr<WindowVisibilityInfo>> windowVisibilityInfos;
    WMError result = WMError::WM_OK;
#ifdef SCENE_BOARD_ENABLE
    WindowManagerLite::GetInstance(userId).GetFocusWindowInfo(info);
    result = WindowManagerLite::GetInstance(userId).GetVisibilityWindowInfo(windowVisibilityInfos);
#else
    WindowManager::GetInstance(userId).GetFocusWindowInfo(info);
    result = WindowManager::GetInstance(userId).GetVisibilityWindowInfo(windowVisibilityInfos);
#endif
    if (result == WMError::WM_OK) {
        for (const auto& windowInfo : windowVisibilityInfos) {
            if (windowInfo == nullptr) {
                continue;
            }
            if (windowInfo->windowId_ == static_cast<uint32_t>(info.windowId_)) {
                appInfo.left = windowInfo->rect_.posX_;
                appInfo.top = windowInfo->rect_.posY_;
                appInfo.width = windowInfo->rect_.width_;
                appInfo.height = windowInfo->rect_.height_;
                break;
            }
        }
    }
    appInfo.abilityToken = info.abilityToken_;
    return appInfo;
}

void PasteboardUserContextManager::OnAccountSwitching(int32_t osAccountId)
{
    std::shared_ptr<ClipPlugin> plugin;
    {
        std::lock_guard<decltype(service_.mutex)> lockGuard(service_.mutex);
        plugin = service_.clipPlugin_;
    }
    if (plugin) {
        plugin->UnregisterListeners(osAccountId);
    }
}

void PasteboardUserContextManager::OnAccountSwitched(int32_t osAccountId)
{
    std::shared_ptr<ClipPlugin> plugin;
    {
        std::lock_guard<decltype(service_.mutex)> lockGuard(service_.mutex);
        plugin = service_.clipPlugin_;
    }
    if (plugin) {
        plugin->RegisterListeners(osAccountId);
    }
}

#ifdef PB_COCKPIT_PLATFORM_ENABLE
void PasteboardUserContextManager::HandleSubProfileEvent(int32_t type, int32_t osAccountId)
{
    if (!IsCallerOnMainDisplay(osAccountId)) {
        return;   // 非主屏 userId：服务端判断，不触发插件监听注销/重注册
    }
    switch (static_cast<AccountSA::OsAccountSubProfileEventType>(type)) {
        case AccountSA::OsAccountSubProfileEventType::SWITCHING:
            OnAccountSwitching(osAccountId);
            break;
        case AccountSA::OsAccountSubProfileEventType::SWITCHED:
            OnAccountSwitched(osAccountId);
            break;
        case AccountSA::OsAccountSubProfileEventType::CREATED:
        case AccountSA::OsAccountSubProfileEventType::DELETED:
        default:
            break;
    }
    int32_t result = service_.Clear(osAccountId);
    if (result != ERR_OK) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "Clear failed, osAccountId=%{public}d, result=%{public}d",
            osAccountId, result);
    } else {
        PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "Clear successful, osAccountId=%{public}d", osAccountId);
    }
}
#endif

bool PasteboardUserContextManager::IsCallerOnMainDisplay(int32_t userId)
{
#ifndef PB_COCKPIT_PLATFORM_ENABLE
    return true;
#else
    uint64_t displayId = MAIN_DISPLAY_ID;
    auto ret = AccountSA::OsAccountManager::GetForegroundOsAccountDisplayId(userId, displayId);
    if (ret != ERR_OK) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "get foreground display id failed, ret=%{public}d", ret);
        return false;
    }
    return displayId == MAIN_DISPLAY_ID;
#endif
}

std::string PasteboardUserContextManager::GetAppLabel(uint32_t tokenId)
{
    auto iBundleMgr = GetAppBundleManager();
    if (iBundleMgr == nullptr) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, " Failed to cast bundle mgr service.");
        return PasteboardDialog::DEFAULT_LABEL;
    }
    AppInfo info = GetAppInfo(tokenId);
    AppExecFwk::ApplicationInfo appInfo;
    auto result = iBundleMgr->GetApplicationInfo(info.bundleName, 0, info.userId, appInfo);
    if (!result) {
        return PasteboardDialog::DEFAULT_LABEL;
    }
    auto &resource = appInfo.labelResource;
    auto label = iBundleMgr->GetStringById(resource.bundleName, resource.moduleName, resource.id, info.userId);
    return label.empty() ? PasteboardDialog::DEFAULT_LABEL : label;
}

bool PasteboardUserContextManager::IsDefaultIME(const AppInfo &appInfo)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE,
        "[TOAST_DBG] IsDefaultIME begin, tokenType=%{public}d, bundleName=%{public}s, userId=%{public}d",
        appInfo.tokenType, appInfo.bundleName.c_str(), appInfo.userId);
    if (appInfo.tokenType != ATokenTypeEnum::TOKEN_HAP) {
        PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE,
            "[TOAST_DBG] IsDefaultIME: not HAP, return true (skip toast)");
        return true;
    }
    auto imc = InputMethodController::GetInstance();
    if (imc == nullptr) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE,
            "[TOAST_DBG] IsDefaultIME: InputMethodController is nullptr, return false");
        return false;
    }
    std::shared_ptr<Property> property;
    int32_t ret = imc->GetDefaultInputMethod(property, appInfo.userId);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE,
        "[TOAST_DBG] IsDefaultIME: GetDefaultInputMethod ret=%{public}d, property=%{public}d",
        ret, property != nullptr);
    if (ret != ErrorCode::NO_ERROR || property == nullptr) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE,
            "[TOAST_DBG] IsDefaultIME: default input method is null, return false");
        return false;
    }
    bool isIME = property->name == appInfo.bundleName;
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE,
        "[TOAST_DBG] IsDefaultIME: imeName=%{public}s, bundleName=%{public}s, isIME=%{public}d",
        property->name.c_str(), appInfo.bundleName.c_str(), isIME);
    return isIME;
}

sptr<AppExecFwk::IBundleMgr> PasteboardUserContextManager::GetAppBundleManager()
{
    auto systemAbilityManager = OHOS::SystemAbilityManagerClient::GetInstance().GetSystemAbilityManager();
    if (systemAbilityManager == nullptr) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, " Failed to get SystemAbilityManager.");
        return nullptr;
    }
    auto remoteObject = systemAbilityManager->GetSystemAbility(BUNDLE_MGR_SERVICE_SYS_ABILITY_ID);
    if (remoteObject == nullptr) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, " Failed to get bundle mgr service.");
        return nullptr;
    }
    return OHOS::iface_cast<AppExecFwk::IBundleMgr>(remoteObject);
}

bool PasteboardUserContextManager::SubscribeKeyboardEvent()
{
    std::lock_guard<std::mutex> lock(service_.eventMutex_);
    if (service_.inputEventCallback_ != nullptr) {
        return true;
    }
    service_.inputEventCallback_ = std::make_shared<InputEventCallback>();
    int32_t monitorId = MMI::InputManager::GetInstance()->AddMonitor(
        std::static_pointer_cast<MMI::IInputEventConsumer>(service_.inputEventCallback_), MMI::HANDLE_EVENT_TYPE_KEY);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "add monitor ret is: %{public}d", monitorId);
    return monitorId >= 0;
}

void PasteboardUserContextManager::PasteboardEventSubscriber()
{
    EventCenter::GetInstance().Subscribe(PasteboardEvent::DISCONNECT, [this](const OHOS::MiscServices::Event &event) {
        auto &evt = static_cast<const PasteboardEvent &>(event);
        auto networkId = evt.GetNetworkId();
        if (networkId.empty()) {
            PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "networkId is empty.");
            return;
        }
        service_.p2pLinkManager_.RemoveLink(networkId);
        std::lock_guard<std::mutex> tmpMutex(service_.pasteSessionsMutex_);
        service_.pasteSessions_.Erase(networkId);
    });
}

void PasteboardUserContextManager::CommonEventSubscriber()
{
    if (service_.commonEventSubscriber_ != nullptr) {
        return;
    }
    EventFwk::MatchingSkills matchingSkills;
    matchingSkills.AddEvent(EventFwk::CommonEventSupport::COMMON_EVENT_USER_SWITCHED);
    matchingSkills.AddEvent(EventFwk::CommonEventSupport::COMMON_EVENT_USER_STOPPING);
    matchingSkills.AddEvent(EventFwk::CommonEventSupport::COMMON_EVENT_SCREEN_LOCKED);
    matchingSkills.AddEvent(EventFwk::CommonEventSupport::COMMON_EVENT_SCREEN_UNLOCKED);
    matchingSkills.AddEvent(EventFwk::CommonEventSupport::COMMON_EVENT_PACKAGE_REMOVED);
    matchingSkills.AddEvent(EventFwk::CommonEventSupport::COMMON_EVENT_WIFI_POWER_STATE);
    EventFwk::CommonEventSubscribeInfo subscribeInfo(matchingSkills);
    service_.commonEventSubscriber_ = std::make_shared<PasteBoardCommonEventSubscriber>(subscribeInfo, &service_);
    EventFwk::CommonEventManager::SubscribeCommonEvent(service_.commonEventSubscriber_);
}

void PasteboardUserContextManager::AccountStateSubscriber()
{
    if (service_.accountStateSubscriber_ != nullptr) {
        return;
    }
    std::set<AccountSA::OsAccountState> states = { AccountSA::OsAccountState::STOPPING,
        AccountSA::OsAccountState::CREATED, AccountSA::OsAccountState::SWITCHING,
        AccountSA::OsAccountState::SWITCHED, AccountSA::OsAccountState::UNLOCKED,
        AccountSA::OsAccountState::STOPPED, AccountSA::OsAccountState::REMOVED };
    AccountSA::OsAccountSubscribeInfo subscribeInfo(states, true);
    service_.accountStateSubscriber_ = std::make_shared<PasteBoardAccountStateSubscriber>(subscribeInfo, &service_);
    AccountSA::OsAccountManager::SubscribeOsAccount(service_.accountStateSubscriber_);
}

#ifdef PB_COCKPIT_PLATFORM_ENABLE
void PasteboardUserContextManager::SubProfileSubscriber()
{
    if (service_.subProfileSubscriber_ != nullptr) {
        PASTEBOARD_HILOGW(PASTEBOARD_MODULE_SERVICE, "subProfileSubscriber_ already exists, skip subscribe");
        return;
    }

    std::set<AccountSA::OsAccountSubProfileEventType> types = {
        AccountSA::OsAccountSubProfileEventType::CREATED,
        AccountSA::OsAccountSubProfileEventType::DELETED,
        AccountSA::OsAccountSubProfileEventType::SWITCHING,
        AccountSA::OsAccountSubProfileEventType::SWITCHED
    };

    service_.subProfileSubscriber_ = std::make_shared<PasteboardSubProfileSubscriber>(&service_);
    ErrCode err = AccountSA::OsAccountSubProfileClient::GetInstance().SubscribeOsAccountSubProfileEvents(
        types, service_.subProfileSubscriber_);
    if (err != ERR_OK) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "SubscribeOsAccountSubProfileEvents failed, err=%{public}d", err);
        service_.subProfileSubscriber_ = nullptr;
        return;
    }

    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "SubProfileSubscriber initialized successfully");
}

void PasteboardUserContextManager::SubProfileUnsubscriber()
{
    if (service_.subProfileSubscriber_ == nullptr) {
        PASTEBOARD_HILOGW(PASTEBOARD_MODULE_SERVICE, "subProfileSubscriber_ is nullptr, skip unsubscribe");
        return;
    }

    ErrCode err = AccountSA::OsAccountSubProfileClient::GetInstance().UnsubscribeOsAccountSubProfileEvents(
        service_.subProfileSubscriber_);
    if (err != ERR_OK) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE,
            "UnsubscribeOsAccountSubProfileEvents failed, err=%{public}d", err);
    }

    service_.subProfileSubscriber_ = nullptr;
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "Unsubscribed sub profile events");
}
#endif // PB_COCKPIT_PLATFORM_ENABLE
} // namespace OHOS::MiscServices
