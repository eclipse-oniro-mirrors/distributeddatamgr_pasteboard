# Split pasteboard_service.cpp Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Split the 6067-line `pasteboard_service.cpp` into 10 focused Manager classes, reducing the service file to ~500 lines of orchestration code.

**Architecture:** Each Manager holds a `PasteboardService&` reference and is declared as `friend class` in `PasteboardService`, accessing private members directly. Public IPC methods stay as delegation stubs in `PasteboardService`. All new files compile into the same `libpasteboard_service.so`.

**Tech Stack:** C++17, OpenHarmony GN build system, GTest

**Compilation verification MUST use openharmony-build skill commands:**
```bash
bash build/prebuilts_config.sh --download-sdk
hb build pasteboard -i
hb build pasteboard -t
```

**Design spec:** `docs/superpowers/specs/2026-12-27-split-pasteboard-service-design.md`

---

## General Pattern for Each Task

Each task follows this pattern:

1. Create new Manager header (`services/core/include/pasteboard_<name>_manager.h`)
2. Create new Manager implementation (`services/core/src/pasteboard_<name>_manager.cpp`)
3. Move method implementations from `pasteboard_service.cpp` to new `.cpp`
4. Add `friend class` declaration + `unique_ptr` member to `pasteboard_service.h`
5. Replace public method bodies in `pasteboard_service.cpp` with delegation stubs
6. Remove private method implementations from `pasteboard_service.cpp`
7. Add new `.cpp` to `services/BUILD.gn` sources list
8. Update copyright year in modified files (right side of range → 2026)
9. Build verification
10. DCO-compliant commit

**Delegation stub pattern:**
```cpp
// In pasteboard_service.cpp - public IPC method becomes a stub:
int32_t PasteboardService::SomePublicMethod(int32_t userId)
{
    return dfxManager_->SomePublicMethod(userId);
}
```

**Manager class skeleton:**
```cpp
// pasteboard_<name>_manager.h
#ifndef PASTEBOARD_<NAME>_MANAGER_H
#define PASTEBOARD_<NAME>_MANAGER_H
#include <...>
namespace OHOS::MiscServices {
class PasteboardService;
class Pasteboard<Name>Manager {
public:
    explicit Pasteboard<Name>Manager(PasteboardService &service);
    ~Pasteboard<Name>Manager() = default;
    // Method declarations moved from PasteboardService
private:
    PasteboardService &service_;
};
} // namespace OHOS::MiscServices
#endif // PASTEBOARD_<NAME>_MANAGER_H
```

**Copyright header for new files:**
```cpp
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
```

**BUILD.gn edit location:** Add new source files to the `sources` list in `ohos_shared_library("pasteboard_service")` at `services/BUILD.gn:80-117`, alphabetically sorted with existing `core/src/` entries.

**Commit message format (DCO-compliant):**
```bash
git commit -s -m "refactor: extract <ManagerName> from pasteboard_service" -m "Move <N> methods (~<M> lines) from pasteboard_service.cpp to pasteboard_<name>_manager.cpp. No logic changes." -m "Co-Authored-By: Agent"
```

---

### Task 1: Move 3 Non-Service Classes to Separate Files

**Files:**
- Create: `services/core/include/input_event_callback.h`
- Create: `services/core/src/pasteboard_common_event_subscriber.cpp`
- Create: `services/core/src/pasteboard_account_state_subscriber.cpp`
- Create: `services/core/src/input_event_callback.cpp`
- Modify: `services/core/include/pasteboard_service.h:102-127` (remove `InputEventCallback` class, add include)
- Modify: `services/core/src/pasteboard_service.cpp` (remove 3 class implementations, ~233 lines)
- Modify: `services/BUILD.gn:80-117` (add 3 new source files)

**Note:** `PasteBoardCommonEventSubscriber` and `PasteBoardAccountStateSubscriber` already have their own headers (`services/core/include/pasteboard_common_event_subscriber.h` and `pasteboard_account_state_subscriber.h`). `InputEventCallback` is currently declared inline in `pasteboard_service.h:103-127` and needs a new header.

- [ ] **Step 1: Create `input_event_callback.h`**

Move the `InputEventCallback` class declaration (lines 103-127 of `pasteboard_service.h`) to a new file `services/core/include/input_event_callback.h`. Include necessary headers (`mmi_event_handler.h` for `MMI::IInputEventConsumer`, forward-declare `PasteboardService`). Add include guard and copyright header.

- [ ] **Step 2: Create `pasteboard_common_event_subscriber.cpp`**

Cut the `PasteBoardCommonEventSubscriber` method implementations from `pasteboard_service.cpp` (lines 5499-5607, 8 methods: `OnReceiveEvent`, `OnReceiveEventInner`, `HandleUserSwitched`, `HandleUserStopping`, `HandleScreenLocked`, `HandleScreenUnlocked`, `HandlePackageRemoved`, `HandleWifiDisabled`). Paste into new file with copyright header and `#include "pasteboard_common_event_subscriber.h"` plus any needed includes from `pasteboard_service.cpp`.

- [ ] **Step 3: Create `pasteboard_account_state_subscriber.cpp`**

Cut the `PasteBoardAccountStateSubscriber` method implementations from `pasteboard_service.cpp` (lines 5671-5691, 2 methods: `OnStateChanged`, `OnStateChangedInner`). Paste into new file with copyright header and `#include "pasteboard_account_state_subscriber.h"` plus needed includes.

- [ ] **Step 4: Create `input_event_callback.cpp`**

Cut the `InputEventCallback` method implementations from `pasteboard_service.cpp` (lines 5973-6066, 6 methods: `OnKeyInputEventForPaste`, `OnInputEvent(KeyEvent)`, `OnInputEvent(PointerEvent)`, `OnInputEvent(AxisEvent)`, `IsCtrlVProcess`, `Clear`). Paste into new file with copyright header and `#include "input_event_callback.h"` plus needed includes.

- [ ] **Step 5: Update `pasteboard_service.h`**

Remove the `InputEventCallback` class declaration (lines 102-127). Add `#include "input_event_callback.h"` to the includes section. Update copyright year to 2026 (right side of range).

- [ ] **Step 6: Update `pasteboard_service.cpp`**

Remove the 3 classes' implementations (~233 lines total). Ensure remaining code still references the classes via their headers. Update copyright year.

- [ ] **Step 7: Update `services/BUILD.gn`**

Add 3 new source files to the `sources` list (after line 94, the existing `core/src/` entries):
```gn
    "core/src/input_event_callback.cpp",
    "core/src/pasteboard_account_state_subscriber.cpp",
    "core/src/pasteboard_common_event_subscriber.cpp",
```

- [ ] **Step 8: Build verification**

```bash
bash build/prebuilts_config.sh --download-sdk
hb build pasteboard -i
hb build pasteboard -t
```
Expected: All builds pass with no errors.

- [ ] **Step 9: Commit**

```bash
git add services/core/include/input_event_callback.h \
  services/core/src/pasteboard_common_event_subscriber.cpp \
  services/core/src/pasteboard_account_state_subscriber.cpp \
  services/core/src/input_event_callback.cpp \
  services/core/include/pasteboard_service.h \
  services/core/src/pasteboard_service.cpp \
  services/BUILD.gn
git commit -s -m "refactor: move non-service classes out of pasteboard_service" -m "Move PasteBoardCommonEventSubscriber, PasteBoardAccountStateSubscriber, and InputEventCallback implementations to separate .cpp files. Extract InputEventCallback class declaration to its own header. No logic changes." -m "Co-Authored-By: Agent"
```

---

### Task 2: Extract PasteboardDfxManager (~377 lines)

**Files:**
- Create: `services/core/include/pasteboard_dfx_manager.h`
- Create: `services/core/src/pasteboard_dfx_manager.cpp`
- Modify: `services/core/include/pasteboard_service.h` (add friend + member)
- Modify: `services/core/src/pasteboard_service.cpp` (replace 16 methods with stubs)
- Modify: `services/BUILD.gn` (add 1 source file)

**Methods to move (16 methods, ~327 lines implementation):**
`InitializeDumpCommands`, `IsBlockedBySecurityGuard`, `ReportUeCopyEvent`, `GetCommonState`, `SetRadarEvent`, `SetUeEvent`, `ReportSetPasteDataRadar`, `SetPasteDataDot`, `GetPasteDataDot`, `SetPasteboardHistory`, `GetTime`, `Dump`, `DumpUserHistory`, `DumpHistory`, `DumpUserData`, `DumpData`

- [ ] **Step 1: Create `pasteboard_dfx_manager.h`**

Declare `PasteboardDfxManager` class with constructor taking `PasteboardService&`. Declare all 16 methods. Include needed types. Add include guard and copyright.

- [ ] **Step 2: Create `pasteboard_dfx_manager.cpp`**

Move all 16 method implementations from `pasteboard_service.cpp`. Include `pasteboard_dfx_manager.h`, `pasteboard_service.h`, and all includes the moved methods need. Use `service_` to access PasteboardService members.

- [ ] **Step 3: Update `pasteboard_service.h`**

Add `friend class PasteboardDfxManager;` to PasteboardService class. Add `std::unique_ptr<PasteboardDfxManager> dfxManager_;` member. Add `#include "pasteboard_dfx_manager.h"` (or forward declare). Update copyright.

- [ ] **Step 4: Update `pasteboard_service.cpp`**

In constructor or `Init()`, create the Manager: `dfxManager_ = std::make_unique<PasteboardDfxManager>(*this);`

Replace each public method body with delegation stub:
```cpp
int PasteboardService::Dump(int fd, const std::vector<std::u16string> &args) {
    return dfxManager_->Dump(fd, args);
}
```

Remove private method implementations entirely. Keep `#include "pasteboard_dfx_manager.h"`.

- [ ] **Step 5: Update `services/BUILD.gn`**

Add to sources list:
```gn
    "core/src/pasteboard_dfx_manager.cpp",
```

- [ ] **Step 6: Build verification**

```bash
bash build/prebuilts_config.sh --download-sdk
hb build pasteboard -i
hb build pasteboard -t
```

- [ ] **Step 7: Commit**

```bash
git add services/core/include/pasteboard_dfx_manager.h \
  services/core/src/pasteboard_dfx_manager.cpp \
  services/core/include/pasteboard_service.h \
  services/core/src/pasteboard_service.cpp \
  services/BUILD.gn
git commit -s -m "refactor: extract PasteboardDfxManager from pasteboard_service" -m "Move 16 DFX/Dump methods (~327 lines) to PasteboardDfxManager. No logic changes." -m "Co-Authored-By: Agent"
```

---

### Task 3: Extract PasteboardObserverManager (~590 lines)

**Files:**
- Create: `services/core/include/pasteboard_observer_manager.h`
- Create: `services/core/src/pasteboard_observer_manager.cpp`
- Modify: `services/core/include/pasteboard_service.h`
- Modify: `services/core/src/pasteboard_service.cpp`
- Modify: `services/BUILD.gn`

**Methods to move (22 methods, ~510 lines):**
`NotifyEntityObservers`, `GetAllEntryPlainText`, `GetAllPrimaryText`, `ExtractEntity`, `OnRecognizePasteData`, `OnRecognizePasteDataInner`, `RecognizePasteData`, `SubscribeEntityObserver`, `UnsubscribeEntityObserver`, `UnsubscribeAllEntityObserver`, `SubscribeDisposableObserver`, `SubscribeObserver`, `ResubscribeObserver`, `UnsubscribeObserver`, `UnsubscribeAllObserver`, `GetAllObserversSize`, `GetObserversSize`, `AddObserver`, `RemoveSingleObserver`, `RemoveAllObserver`, `NotifyObservers`, `RemoveObserverByPid`

- [ ] **Step 1: Create `pasteboard_observer_manager.h`**

Declare `PasteboardObserverManager` class with all 22 method declarations.

- [ ] **Step 2: Create `pasteboard_observer_manager.cpp`**

Move all 22 method implementations. Include needed headers for observer types, entity recognition, etc.

- [ ] **Step 3: Update `pasteboard_service.h`**

Add `friend class PasteboardObserverManager;` and `std::unique_ptr<PasteboardObserverManager> observerManager_;`.

- [ ] **Step 4: Update `pasteboard_service.cpp`**

Create Manager in Init(). Replace public method bodies with delegation stubs. Remove private method implementations.

- [ ] **Step 5: Update `services/BUILD.gn`**

Add `"core/src/pasteboard_observer_manager.cpp"` to sources.

- [ ] **Step 6: Build verification**

```bash
bash build/prebuilts_config.sh --download-sdk
hb build pasteboard -i
hb build pasteboard -t
```

- [ ] **Step 7: Commit**

```bash
git add services/core/include/pasteboard_observer_manager.h \
  services/core/src/pasteboard_observer_manager.cpp \
  services/core/include/pasteboard_service.h \
  services/core/src/pasteboard_service.cpp \
  services/BUILD.gn
git commit -s -m "refactor: extract PasteboardObserverManager from pasteboard_service" -m "Move 22 observer/entity recognition methods (~510 lines) to PasteboardObserverManager. No logic changes." -m "Co-Authored-By: Agent"
```

---

### Task 4: Extract PasteboardUriPermissionManager (~394 lines)

**Files:**
- Create: `services/core/include/pasteboard_uri_permission_manager.h`
- Create: `services/core/src/pasteboard_uri_permission_manager.cpp`
- Modify: `services/core/include/pasteboard_service.h`
- Modify: `services/core/src/pasteboard_service.cpp`
- Modify: `services/BUILD.gn`

**Methods to move (12 methods, ~344 lines):**
`CheckAndGrantRemoteUri` (HIGH-RISK trust boundary - logic unchanged), `RemoveInvalidRemoteUri`, `IsFileManagerApp`, `StartWith`, `CheckRemoteFileDocsUriLimit`, `GrantPermission`, `GrantUriPermission`, `CheckUriPermission`, `IsBundleOwnUriPermission`, `GenerateDistributedUri`, `ClearUriOnUninstall(userId,tokenId)`, `ClearUriOnUninstall(pasteData)`

**Risk note:** `CheckAndGrantRemoteUri` is the isRemote TLV-forgery trust boundary. Moving it does NOT change logic or call site. PasteboardService still delegates at the same point.

- [ ] **Step 1: Create `pasteboard_uri_permission_manager.h`**

Declare `PasteboardUriPermissionManager` class with all 12 method declarations.

- [ ] **Step 2: Create `pasteboard_uri_permission_manager.cpp`**

Move all 12 method implementations. Include headers for URI permission, bundle manager, etc.

- [ ] **Step 3: Update `pasteboard_service.h`**

Add `friend class PasteboardUriPermissionManager;` and `std::unique_ptr<PasteboardUriPermissionManager> uriPermissionManager_;`.

- [ ] **Step 4: Update `pasteboard_service.cpp`**

Create Manager in Init(). Replace public method bodies with delegation stubs. Remove private method implementations.

- [ ] **Step 5: Update `services/BUILD.gn`**

Add `"core/src/pasteboard_uri_permission_manager.cpp"` to sources.

- [ ] **Step 6: Build verification**

```bash
bash build/prebuilts_config.sh --download-sdk
hb build pasteboard -i
hb build pasteboard -t
```

- [ ] **Step 7: Commit**

```bash
git add services/core/include/pasteboard_uri_permission_manager.h \
  services/core/src/pasteboard_uri_permission_manager.cpp \
  services/core/include/pasteboard_service.h \
  services/core/src/pasteboard_service.cpp \
  services/BUILD.gn
git commit -s -m "refactor: extract PasteboardUriPermissionManager from pasteboard_service" -m "Move 12 URI permission/grant methods (~344 lines) to PasteboardUriPermissionManager. CheckAndGrantRemoteUri trust boundary logic unchanged. No logic changes." -m "Co-Authored-By: Agent"
```

---

### Task 5: Extract PasteboardUserContextManager (~520 lines)

**Files:**
- Create: `services/core/include/pasteboard_user_context_manager.h`
- Create: `services/core/src/pasteboard_user_context_manager.cpp`
- Modify: `services/core/include/pasteboard_service.h`
- Modify: `services/core/src/pasteboard_service.cpp`
- Modify: `services/BUILD.gn`

**Methods to move (32 methods, ~520 lines):**
- User resolution: `GetCurrentAccountId`, `ResolveEventUser`, `ResolveUserIdFromWant`, `ResolveForegroundUsers`, `ResolveMainDisplayUserId`, `ClearByEventUser`, `ClearByResolvedUser`, `GetScreenStatus`
- Account: `OnAccountSwitching`, `OnAccountSwitched`, `HandleSubProfileEvent` (conditional)
- AppInfo: `GetAppInfo`, `GetAndCheckByUserAppInfo`, `FillHapAppInfo`, `FillNativeAppInfo`, `GetAppBundleName`, `GetAppBundleManager`, `GetAppLabel`
- Focus/IME: `IsDefaultIME`, `IsFocusedApp`, `GetFocusedAppInfo`, `IsCallerOnMainDisplay`
- Event subscribers: `PasteboardEventSubscriber`, `CommonEventSubscriber`, `AccountStateSubscriber`, `SubProfileSubscriber`, `SubProfileUnsubscriber`
- Input method: `SetInputMethodPid`, `ClearInputMethodPidByPid`, `ThawInputMethod`, `IsNeedThaw`, `SubscribeKeyboardEvent`

- [ ] **Step 1: Create `pasteboard_user_context_manager.h`**

Declare `PasteboardUserContextManager` class with all 32 method declarations.

- [ ] **Step 2: Create `pasteboard_user_context_manager.cpp`**

Move all 32 method implementations. Include headers for account, bundle, screenlock, input method, window manager, etc.

- [ ] **Step 3: Update `pasteboard_service.h`**

Add `friend class PasteboardUserContextManager;` and `std::unique_ptr<PasteboardUserContextManager> userContextManager_;`.

- [ ] **Step 4: Update `pasteboard_service.cpp`**

Create Manager in Init(). Replace public method bodies with delegation stubs. Remove private method implementations.

- [ ] **Step 5: Update `services/BUILD.gn`**

Add `"core/src/pasteboard_user_context_manager.cpp"` to sources.

- [ ] **Step 6: Build verification**

```bash
bash build/prebuilts_config.sh --download-sdk
hb build pasteboard -i
hb build pasteboard -t
```

- [ ] **Step 7: Commit**

```bash
git add services/core/include/pasteboard_user_context_manager.h \
  services/core/src/pasteboard_user_context_manager.cpp \
  services/core/include/pasteboard_service.h \
  services/core/src/pasteboard_service.cpp \
  services/BUILD.gn
git commit -s -m "refactor: extract PasteboardUserContextManager from pasteboard_service" -m "Move 32 user/account/AppInfo/input method methods (~520 lines) to PasteboardUserContextManager. No logic changes." -m "Co-Authored-By: Agent"
```

---

### Task 6: Extract PasteboardDistributedManager (~630 lines)

**Files:**
- Create: `services/core/include/pasteboard_distributed_manager.h`
- Create: `services/core/src/pasteboard_distributed_manager.cpp`
- Modify: `services/core/include/pasteboard_service.h`
- Modify: `services/core/src/pasteboard_service.cpp`
- Modify: `services/BUILD.gn`

**Methods to move (23 methods, ~630 lines):**
`GetDistributedData`, `IsConstraintEnabled`, `IsDisallowDistributed`, `IsNeedLink`, `SetDistributedData`, `SetCurrentDistributedData`, `SetCurrentData`, `GetValidDistributeEvent`, `GetRemoteMimeTypes`, `HasRemoteDataType`, `GetLocalMimeTypes`, `HasLocalDataType`, `CleanDistributedData`, `CloseDistributedStore`, `ChangeStoreStatus`, `HandleWifiOffAndClearDistributedEvent`, `IsValidCurrentEvent`, `GetClipPlugin`, `RemotePasteboardChange`, `OnConfigChange`, `OnConfigChangeInner`, `EncodeMimeTypes`, `DecodeMimeTypes`

- [ ] **Step 1: Create `pasteboard_distributed_manager.h`**

Declare `PasteboardDistributedManager` class with all 23 method declarations.

- [ ] **Step 2: Create `pasteboard_distributed_manager.cpp`**

Move all 23 method implementations. Include headers for distributed data, clip plugin, config, etc.

- [ ] **Step 3: Update `pasteboard_service.h`**

Add `friend class PasteboardDistributedManager;` and `std::unique_ptr<PasteboardDistributedManager> distributedManager_;`.

- [ ] **Step 4: Update `pasteboard_service.cpp`**

Create Manager in Init(). Replace public method bodies with delegation stubs. Remove private method implementations.

- [ ] **Step 5: Update `services/BUILD.gn`**

Add `"core/src/pasteboard_distributed_manager.cpp"` to sources.

- [ ] **Step 6: Build verification**

```bash
bash build/prebuilts_config.sh --download-sdk
hb build pasteboard -i
hb build pasteboard -t
```

- [ ] **Step 7: Commit**

```bash
git add services/core/include/pasteboard_distributed_manager.h \
  services/core/src/pasteboard_distributed_manager.cpp \
  services/core/include/pasteboard_service.h \
  services/core/src/pasteboard_service.cpp \
  services/BUILD.gn
git commit -s -m "refactor: extract PasteboardDistributedManager from pasteboard_service" -m "Move 23 distributed data sync/config/mime methods (~630 lines) to PasteboardDistributedManager. No logic changes." -m "Co-Authored-By: Agent"
```

---

### Task 7: Extract PasteboardRemoteDataManager (~653 lines)

**Files:**
- Create: `services/core/include/pasteboard_remote_data_manager.h`
- Create: `services/core/src/pasteboard_remote_data_manager.cpp`
- Modify: `services/core/include/pasteboard_service.h`
- Modify: `services/core/src/pasteboard_service.cpp`
- Modify: `services/BUILD.gn`

**Methods to move (31 methods, ~653 lines):**
- `RemoteDataTaskManager` nested class (6 methods, ~85 lines): `IsRemoteDataPasting`, `HasRunningTask`, `GetRemoteDataTask`, `Notify`, `WaitRemoteData`, `ClearRemoteDataTask`
- Data orchestration: `GetData`, `HandleNotificationsAndStatusChecks`, `PublishServiceState`, `HandleGetDataError`
- Remote data: `GetRemoteData`, `GetRemotePasteData`, `GetLocalData`, `UpdateClipOnRead`
- P2P: `EstablishP2PLink`, `IsContainUri`, `EstablishP2PLinkTask`, `CloseP2PLink`
- Paste flow: `PasteStart`, `PasteComplete`, `GetRemoteDeviceName`
- Queries: `HasPasteData`, `HasRemoteUri`, `HasRemoteData`, `IsRemoteData`
- PreSync: `PreEstablishP2PLinkCallback`, `PreSyncRemotePasteboardData`, `PreSyncSwitchMonitorCallback`, `RegisterPreSyncMonitor`, `UnRegisterPreSyncMonitor`

**Note:** `RemoteDataTaskManager` is currently a nested class inside `PasteboardService`. It moves into `PasteboardRemoteDataManager` as a nested class or standalone helper class.

- [ ] **Step 1: Create `pasteboard_remote_data_manager.h`**

Declare `PasteboardRemoteDataManager` class with all method declarations. Include `RemoteDataTaskManager` as a nested class or member.

- [ ] **Step 2: Create `pasteboard_remote_data_manager.cpp`**

Move all 31 method implementations plus `RemoteDataTaskManager` class. Include headers for P2P, remote data, distributed file, etc.

- [ ] **Step 3: Update `pasteboard_service.h`**

Add `friend class PasteboardRemoteDataManager;` and `std::unique_ptr<PasteboardRemoteDataManager> remoteDataManager_;`. Remove `RemoteDataTaskManager` nested class declaration and `taskMgr_` member if it moves.

- [ ] **Step 4: Update `pasteboard_service.cpp`**

Create Manager in Init(). Replace public method bodies with delegation stubs. Remove private method implementations and `RemoteDataTaskManager` implementation.

- [ ] **Step 5: Update `services/BUILD.gn`**

Add `"core/src/pasteboard_remote_data_manager.cpp"` to sources.

- [ ] **Step 6: Build verification**

```bash
bash build/prebuilts_config.sh --download-sdk
hb build pasteboard -i
hb build pasteboard -t
```

- [ ] **Step 7: Commit**

```bash
git add services/core/include/pasteboard_remote_data_manager.h \
  services/core/src/pasteboard_remote_data_manager.cpp \
  services/core/include/pasteboard_service.h \
  services/core/src/pasteboard_service.cpp \
  services/BUILD.gn
git commit -s -m "refactor: extract PasteboardRemoteDataManager from pasteboard_service" -m "Move 31 remote data/P2P methods (~653 lines) including RemoteDataTaskManager nested class to PasteboardRemoteDataManager. No logic changes." -m "Co-Authored-By: Agent"
```

---

### Task 8: Extract PasteboardDataHandler (~1073 lines)

**Files:**
- Create: `services/core/include/pasteboard_data_handler.h`
- Create: `services/core/src/pasteboard_data_handler.cpp`
- Modify: `services/core/include/pasteboard_service.h`
- Modify: `services/core/src/pasteboard_service.cpp`
- Modify: `services/BUILD.gn`

**Methods to move (~40 methods, ~1073 lines):**
- Core: `Clear`, `ClearInner`, `GetChangeCount`, `IncreaseChangeCount`
- Records: `GetRecordValueByType` (4 overloads), `GetRecordValueByTypeInner`, `FindRecordEntry`
- Delay HTML: `ProcessDelayHtmlEntry`, `PostProcessDelayHtmlEntry`
- UI: `ShowProgress`, `ShowToast`
- Data I/O: `WriteRawData`, `GetPasteData`, `GetPasteDataInner`, `HandleDelayDataAndFuse`, `DealData`
- Save: `GetDataTokenId`, `SaveData`, `ClearAgedData`, `SetDataExpirationTimer`, `SetPasteDataInfo`, `HandleDelayDataAndRecord`, `IsBasicType`
- Query: `GetMimeTypes`, `GetPasteDataInfo`, `HasDataType` (2), `HasUtdType` (2), `DetectPatterns`
- Source: `GetDataSource`, `CloseSharedMemFd`, `WritePasteData`
- Set: `SetPasteDataInner`, `SetPasteDataOnlyInner`, `SetPasteDataDelayDataInner`, `SetPasteDataEntryDataInner`, `SetPasteData`, `SetPasteDataDelayData`, `SetPasteDataEntryData`, `SetPasteDataOnly`, `RemovePasteData`
- Virtual file/Fuse: `SetPasteDataVirtualFile`, `ProcessVirtualFileEntries`, `HandleVirtualFile`, `CollectFuseNodeTrees`, `BuildFuseNodeTree`, `GenerateVirtualUri`, `HasVirtualFileData`
- Flag: `SetLocalPasteFlag`

**Note:** `ShowProgress` and `ShowToast` are IPC `override` methods; they stay as stubs in Service and delegate to DataHandler.

- [ ] **Step 1: Create `pasteboard_data_handler.h`**

Declare `PasteboardDataHandler` class with all method declarations.

- [ ] **Step 2: Create `pasteboard_data_handler.cpp`**

Move all ~40 method implementations. Include headers for paste data, TLV, fuse, shared memory, etc. This is the largest file - ensure all dependencies are included.

- [ ] **Step 3: Update `pasteboard_service.h`**

Add `friend class PasteboardDataHandler;` and `std::unique_ptr<PasteboardDataHandler> dataHandler_;`.

- [ ] **Step 4: Update `pasteboard_service.cpp`**

Create Manager in Init(). Replace public method bodies with delegation stubs. Remove private method implementations.

- [ ] **Step 5: Update `services/BUILD.gn`**

Add `"core/src/pasteboard_data_handler.cpp"` to sources.

- [ ] **Step 6: Build verification**

```bash
bash build/prebuilts_config.sh --download-sdk
hb build pasteboard -i
hb build pasteboard -t
```

- [ ] **Step 7: Commit**

```bash
git add services/core/include/pasteboard_data_handler.h \
  services/core/src/pasteboard_data_handler.cpp \
  services/core/include/pasteboard_service.h \
  services/core/src/pasteboard_service.cpp \
  services/BUILD.gn
git commit -s -m "refactor: extract PasteboardDataHandler from pasteboard_service" -m "Move ~40 core Set/Get/Clear/Has/serialization/virtual file methods (~1073 lines) to PasteboardDataHandler. No logic changes." -m "Co-Authored-By: Agent"
```

---

### Task 9: Extract PasteboardDelayHandler (~491 lines)

**Files:**
- Create: `services/core/include/pasteboard_delay_handler.h`
- Create: `services/core/src/pasteboard_delay_handler.cpp`
- Modify: `services/core/include/pasteboard_service.h`
- Modify: `services/core/src/pasteboard_service.cpp`
- Modify: `services/BUILD.gn`

**Methods to move (17 methods, ~491 lines):**
`NotifyDelayGetterDied`, `NotifyEntryGetterDied`, `GetDelayPasteData`, `GetDelayPasteRecord`, `GetFullDelayPasteData`, `SyncDelayedData`, `GetLocalEntryValue`, `GetRemoteEntryValue`, `ProcessRemoteDelayUri`, `ProcessRemoteDelayHtml`, `ProcessRemoteDelayHtmlInner`, `FuseGetterDeathRecipient::OnRemoteDied`, `GetDistributedDelayEntry`, `ProcessDistributedDelayUri`, `ProcessDistributedDelayHtml`, `ProcessDistributedDelayEntry`, `GetDistributedDelayData`

**Note:** `FuseGetterDeathRecipient` is currently a nested class in `PasteboardService`. Its `OnRemoteDied` method moves to `PasteboardDelayHandler` or becomes a helper.

- [ ] **Step 1: Create `pasteboard_delay_handler.h`**

Declare `PasteboardDelayHandler` class with all method declarations.

- [ ] **Step 2: Create `pasteboard_delay_handler.cpp`**

Move all 17 method implementations. Include headers for delay getter, distributed data, entry processing, etc.

- [ ] **Step 3: Update `pasteboard_service.h`**

Add `friend class PasteboardDelayHandler;` and `std::unique_ptr<PasteboardDelayHandler> delayHandler_;`.

- [ ] **Step 4: Update `pasteboard_service.cpp`**

Create Manager in Init(). Replace public method bodies with delegation stubs. Remove private method implementations.

- [ ] **Step 5: Update `services/BUILD.gn`**

Add `"core/src/pasteboard_delay_handler.cpp"` to sources.

- [ ] **Step 6: Build verification**

```bash
bash build/prebuilts_config.sh --download-sdk
hb build pasteboard -i
hb build pasteboard -t
```

- [ ] **Step 7: Commit**

```bash
git add services/core/include/pasteboard_delay_handler.h \
  services/core/src/pasteboard_delay_handler.cpp \
  services/core/include/pasteboard_service.h \
  services/core/src/pasteboard_service.cpp \
  services/BUILD.gn
git commit -s -m "refactor: extract PasteboardDelayHandler from pasteboard_service" -m "Move 17 delay data processing methods (~491 lines) to PasteboardDelayHandler. No logic changes." -m "Co-Authored-By: Agent"
```

---

### Task 10: Extract PasteboardShareOptionManager (~164 lines)

**Files:**
- Create: `services/core/include/pasteboard_share_option_manager.h`
- Create: `services/core/src/pasteboard_share_option_manager.cpp`
- Modify: `services/core/include/pasteboard_service.h`
- Modify: `services/core/src/pasteboard_service.cpp`
- Modify: `services/BUILD.gn`

**Methods to move (5 methods, ~134 lines):**
`SetGlobalShareOption`, `RemoveGlobalShareOption`, `GetGlobalShareOption`, `SetAppShareOptions`, `RemoveAppShareOptions`

- [ ] **Step 1: Create `pasteboard_share_option_manager.h`**

Declare `PasteboardShareOptionManager` class with all 5 method declarations.

- [ ] **Step 2: Create `pasteboard_share_option_manager.cpp`**

Move all 5 method implementations. Include headers for access token, permission, etc.

- [ ] **Step 3: Update `pasteboard_service.h`**

Add `friend class PasteboardShareOptionManager;` and `std::unique_ptr<PasteboardShareOptionManager> shareOptionManager_;`.

- [ ] **Step 4: Update `pasteboard_service.cpp`**

Create Manager in Init(). Replace public method bodies with delegation stubs. Remove private method implementations.

- [ ] **Step 5: Update `services/BUILD.gn`**

Add `"core/src/pasteboard_share_option_manager.cpp"` to sources.

- [ ] **Step 6: Build verification**

```bash
bash build/prebuilts_config.sh --download-sdk
hb build pasteboard -i
hb build pasteboard -t
```

- [ ] **Step 7: Commit**

```bash
git add services/core/include/pasteboard_share_option_manager.h \
  services/core/src/pasteboard_share_option_manager.cpp \
  services/core/include/pasteboard_service.h \
  services/core/src/pasteboard_service.cpp \
  services/BUILD.gn
git commit -s -m "refactor: extract PasteboardShareOptionManager from pasteboard_service" -m "Move 5 share option methods (~134 lines) to PasteboardShareOptionManager. No logic changes." -m "Co-Authored-By: Agent"
```

---

## Post-Implementation Verification

After all 10 tasks complete:

- [ ] **Verify pasteboard_service.cpp line count**

```bash
wc -l services/core/src/pasteboard_service.cpp
```
Expected: ~500-600 lines (lifecycle + permission + validation + client death + critical state + delegation stubs)

- [ ] **Verify all new files exist**

```bash
ls services/core/include/pasteboard_*_manager.h services/core/include/pasteboard_delay_handler.h services/core/include/input_event_callback.h
ls services/core/src/pasteboard_*_manager.cpp services/core/src/pasteboard_delay_handler.cpp services/core/src/input_event_callback.cpp services/core/src/pasteboard_common_event_subscriber.cpp services/core/src/pasteboard_account_state_subscriber.cpp
```

- [ ] **Full build verification**

```bash
bash build/prebuilts_config.sh --download-sdk
hb build pasteboard -i
hb build pasteboard -t
```

- [ ] **Verify no logic changes (diff should show only code movement)**

```bash
git diff --stat main...HEAD
```

- [ ] **Verify DCO compliance**

```bash
python scripts/dco_validator.py --last 10
```
