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

#ifndef PASTEBOARD_USER_CONTEXT_MANAGER_H
#define PASTEBOARD_USER_CONTEXT_MANAGER_H

#include "pasteboard_service.h"

namespace OHOS::MiscServices {
class PasteboardUserContextManager {
public:
    explicit PasteboardUserContextManager(PasteboardService &service);
    ~PasteboardUserContextManager() = default;

    int32_t GetCurrentAccountId() const;
    UserContext ResolveEventUser(const EventFwk::CommonEventData &data) const;
    UserContext ResolveUserIdFromWant(const AAFwk::Want &want) const;
    std::vector<UserContext> ResolveForegroundUsers() const;
    int32_t ResolveMainDisplayUserId() const;
    int32_t ClearByEventUser(int32_t userId);
    void ClearByResolvedUser(int32_t userId);
    ScreenEvent GetScreenStatus(int32_t userId);
    void OnAccountSwitching(int32_t osAccountId);
    void OnAccountSwitched(int32_t osAccountId);
#ifdef PB_COCKPIT_PLATFORM_ENABLE
    void HandleSubProfileEvent(int32_t type, int32_t osAccountId);
#endif
    AppInfo GetAppInfo(uint32_t tokenId, int32_t userId = ERROR_USERID) const;
    int32_t GetAndCheckByUserAppInfo(AppInfo &outAppInfo, int32_t userId) const;
    void FillHapAppInfo(uint32_t tokenId, AppInfo &info) const;
    void FillNativeAppInfo(uint32_t tokenId, AppInfo &info) const;
    static std::string GetAppBundleName(const AppInfo &appInfo);
    std::string GetAppLabel(uint32_t tokenId);
    static bool IsDefaultIME(const AppInfo &appInfo);
    bool IsFocusedApp(uint32_t tokenId);
    FocusedAppInfo GetFocusedAppInfo() const;
    bool IsCallerOnMainDisplay(int32_t userId);
    sptr<AppExecFwk::IBundleMgr> GetAppBundleManager();
    void PasteboardEventSubscriber();
    void CommonEventSubscriber();
    void AccountStateSubscriber();
#ifdef PB_COCKPIT_PLATFORM_ENABLE
    void SubProfileSubscriber();
    void SubProfileUnsubscriber();
#endif
    void SetInputMethodPid(int32_t userId, pid_t callPid);
    void ClearInputMethodPidByPid(int32_t userId, pid_t callPid);
    void ThawInputMethod(pid_t imePid);
    bool IsNeedThaw(PasteboardEventStatus status);
    bool SubscribeKeyboardEvent();

private:
    PasteboardService &service_;
};
} // namespace OHOS::MiscServices
#endif // PASTEBOARD_USER_CONTEXT_MANAGER_H
