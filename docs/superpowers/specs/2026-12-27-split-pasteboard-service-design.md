# Design: Split pasteboard_service.cpp into Manager Classes

**Date:** 2026-12-27
**Author:** Agent
**Status:** Approved

## Problem

`services/core/src/pasteboard_service.cpp` is 6067 lines, containing ~257 methods
of `PasteboardService` plus implementations of 3 non-service classes
(`PasteBoardCommonEventSubscriber`, `PasteBoardAccountStateSubscriber`,
`InputEventCallback`). This makes the file difficult to maintain and review.

## Goal

Split the file into 10 focused Manager classes, each holding a reference to
`PasteboardService` and accessing its internals via `friend` declarations.
`PasteboardService` becomes a ~500-line orchestrator that delegates to Managers.

Each commit must add no more than 2000 lines of new code (AGENTS.md requirement).

## Architecture

```
PasteboardService (SA entry, ~500 lines)
  - Holds unique_ptr to 10 Managers
  - Retains HIGH-RISK methods: VerifyPermission, IsDataValid, lifecycle, IPC
  - OnStart() creates Managers and calls Init()

Managers (each holds PasteboardService& via friend):
  PasteboardDfxManager          -> DFX/Dump/History
  PasteboardObserverManager     -> Observer/Entity recognition
  PasteboardUriPermissionManager -> Remote URI grant/check
  PasteboardUserContextManager   -> Account/Screen/AppInfo/IME
  PasteboardDistributedManager   -> Distributed data sync/config
  PasteboardRemoteDataManager    -> Remote data/P2P/PreSync
  PasteboardDataHandler          -> Core Set/Get/Clear/Has + serialization
  PasteboardDelayHandler         -> Delay data processing
  PasteboardShareOptionManager   -> Share options
```

### Manager Access Pattern

- Each Manager holds `PasteboardService& service_`
- PasteboardService declares each Manager as `friend class`
- Managers access private members (locks, ConcurrentMaps, atomics) directly
- State ownership stays in PasteboardService (no state migration)
- Consistent with existing `PasteboardFuseManager` / `P2PLinkManager` pattern

### Method Transfer Principle

1. Method body moves entirely to Manager `.cpp`
2. PasteboardService keeps public IPC method as a delegation stub
3. Private methods move to Manager without Service stub
4. Nested classes (e.g. `RemoteDataTaskManager`) move with their functional domain

## Commit Plan

### Commit 1: Move 3 non-service classes (~233 lines)

Move class implementations already declared in separate headers:

| Class | Lines | Destination |
|-------|-------|-------------|
| `PasteBoardCommonEventSubscriber` (8 methods) | 109 | `services/core/src/pasteboard_common_event_subscriber.cpp` |
| `PasteBoardAccountStateSubscriber` (2 methods) | 21 | `services/core/src/pasteboard_account_state_subscriber.cpp` |
| `InputEventCallback` (6 methods) | 94 | `services/core/src/input_event_callback.cpp` |

### Commit 2: PasteboardDfxManager (~377 lines)

New files:
- `services/core/include/pasteboard_dfx_manager.h`
- `services/core/src/pasteboard_dfx_manager.cpp`

Methods:
- InitializeDumpCommands, IsBlockedBySecurityGuard
- ReportUeCopyEvent, ReportSetPasteDataRadar
- SetRadarEvent, SetUeEvent, GetCommonState
- SetPasteDataDot, GetPasteDataDot
- SetPasteboardHistory, GetTime
- Dump, DumpUserHistory, DumpHistory, DumpUserData, DumpData

### Commit 3: PasteboardObserverManager (~590 lines)

New files:
- `services/core/include/pasteboard_observer_manager.h`
- `services/core/src/pasteboard_observer_manager.cpp`

Methods:
- SubscribeObserver, ResubscribeObserver, UnsubscribeObserver, UnsubscribeAllObserver
- GetAllObserversSize, GetObserversSize
- AddObserver, RemoveSingleObserver, RemoveAllObserver, RemoveObserverByPid
- NotifyObservers
- SubscribeDisposableObserver
- SubscribeEntityObserver, UnsubscribeEntityObserver, UnsubscribeAllEntityObserver
- NotifyEntityObservers, GetAllEntryPlainText, GetAllPrimaryText
- ExtractEntity, OnRecognizePasteData, OnRecognizePasteDataInner, RecognizePasteData

### Commit 4: PasteboardUriPermissionManager (~394 lines)

New files:
- `services/core/include/pasteboard_uri_permission_manager.h`
- `services/core/src/pasteboard_uri_permission_manager.cpp`

Methods:
- CheckAndGrantRemoteUri (HIGH-RISK: trust boundary, logic unchanged)
- RemoveInvalidRemoteUri, IsFileManagerApp, StartWith
- CheckRemoteFileDocsUriLimit
- GrantPermission, GrantUriPermission, CheckUriPermission
- IsBundleOwnUriPermission
- GenerateDistributedUri
- ClearUriOnUninstall (2 overloads)

**Risk note:** `CheckAndGrantRemoteUri` is the trust boundary attacked by the
isRemote TLV-forgery incident. Moving it to a Manager does not change the logic
or call site; PasteboardService still delegates at the same point in the flow.

### Commit 5: PasteboardUserContextManager (~520 lines)

New files:
- `services/core/include/pasteboard_user_context_manager.h`
- `services/core/src/pasteboard_user_context_manager.cpp`

Methods:
- GetCurrentAccountId, ResolveEventUser, ResolveUserIdFromWant
- ResolveForegroundUsers, ResolveMainDisplayUserId
- ClearByEventUser, ClearByResolvedUser, GetScreenStatus
- OnAccountSwitching, OnAccountSwitched, HandleSubProfileEvent
- GetAppInfo, GetAndCheckByUserAppInfo, FillHapAppInfo, FillNativeAppInfo
- GetAppBundleName, GetAppBundleManager, GetAppLabel
- IsDefaultIME, IsFocusedApp, GetFocusedAppInfo, IsCallerOnMainDisplay
- PasteboardEventSubscriber, CommonEventSubscriber
- AccountStateSubscriber, SubProfileSubscriber, SubProfileUnsubscriber
- SetInputMethodPid, ClearInputMethodPidByPid
- ThawInputMethod, IsNeedThaw, SubscribeKeyboardEvent

### Commit 6: PasteboardDistributedManager (~630 lines)

New files:
- `services/core/include/pasteboard_distributed_manager.h`
- `services/core/src/pasteboard_distributed_manager.cpp`

Methods:
- GetDistributedData, IsConstraintEnabled, IsDisallowDistributed, IsNeedLink
- SetDistributedData, SetCurrentDistributedData, SetCurrentData
- GetValidDistributeEvent
- GetRemoteMimeTypes, HasRemoteDataType, GetLocalMimeTypes, HasLocalDataType
- CleanDistributedData, CloseDistributedStore, ChangeStoreStatus
- HandleWifiOffAndClearDistributedEvent
- IsValidCurrentEvent, GetClipPlugin, RemotePasteboardChange
- OnConfigChange, OnConfigChangeInner
- EncodeMimeTypes, DecodeMimeTypes

### Commit 7: PasteboardRemoteDataManager (~653 lines)

New files:
- `services/core/include/pasteboard_remote_data_manager.h`
- `services/core/src/pasteboard_remote_data_manager.cpp`

Methods:
- RemoteDataTaskManager (nested class, 6 methods, ~85 lines)
- GetData, HandleNotificationsAndStatusChecks, PublishServiceState
- HandleGetDataError
- GetRemoteData, GetRemotePasteData, GetLocalData, UpdateClipOnRead
- EstablishP2PLink, IsContainUri, EstablishP2PLinkTask, CloseP2PLink
- PasteStart, PasteComplete, GetRemoteDeviceName
- HasPasteData, HasRemoteUri, HasRemoteData, IsRemoteData
- PreEstablishP2PLinkCallback
- PreSyncRemotePasteboardData, PreSyncSwitchMonitorCallback
- RegisterPreSyncMonitor, UnRegisterPreSyncMonitor

### Commit 8: PasteboardDataHandler (~1073 lines)

New files:
- `services/core/include/pasteboard_data_handler.h`
- `services/core/src/pasteboard_data_handler.cpp`

Methods:
- Clear, ClearInner, GetChangeCount, IncreaseChangeCount
- GetRecordValueByType (4 overloads), GetRecordValueByTypeInner, FindRecordEntry
- ProcessDelayHtmlEntry, PostProcessDelayHtmlEntry
- ShowProgress, ShowToast
- WriteRawData, GetPasteData, GetPasteDataInner
- HandleDelayDataAndFuse, DealData
- GetDataTokenId, SaveData, ClearAgedData, SetDataExpirationTimer
- SetPasteDataInfo, HandleDelayDataAndRecord, IsBasicType
- GetMimeTypes, GetPasteDataInfo
- HasDataType (2 overloads), HasUtdType (2 overloads), DetectPatterns
- GetDataSource, CloseSharedMemFd, WritePasteData
- SetPasteDataInner, SetPasteDataOnlyInner, SetPasteDataDelayDataInner
- SetPasteDataEntryDataInner
- SetPasteData, SetPasteDataDelayData, SetPasteDataEntryData, SetPasteDataOnly
- RemovePasteData, SetPasteDataVirtualFile
- ProcessVirtualFileEntries, HandleVirtualFile
- CollectFuseNodeTrees, BuildFuseNodeTree
- GenerateVirtualUri, HasVirtualFileData
- SetLocalPasteFlag

### Commit 9: PasteboardDelayHandler (~491 lines)

New files:
- `services/core/include/pasteboard_delay_handler.h`
- `services/core/src/pasteboard_delay_handler.cpp`

Methods:
- NotifyDelayGetterDied, NotifyEntryGetterDied
- GetDelayPasteData, GetDelayPasteRecord
- GetFullDelayPasteData, SyncDelayedData
- GetLocalEntryValue, GetRemoteEntryValue
- ProcessRemoteDelayUri, ProcessRemoteDelayHtml, ProcessRemoteDelayHtmlInner
- FuseGetterDeathRecipient::OnRemoteDied
- GetDistributedDelayEntry, ProcessDistributedDelayUri
- ProcessDistributedDelayHtml, ProcessDistributedDelayEntry
- GetDistributedDelayData

### Commit 10: PasteboardShareOptionManager (~164 lines)

New files:
- `services/core/include/pasteboard_share_option_manager.h`
- `services/core/src/pasteboard_share_option_manager.cpp`

Methods:
- SetGlobalShareOption, RemoveGlobalShareOption, GetGlobalShareOption
- SetAppShareOptions, RemoveAppShareOptions

## What Stays in PasteboardService (~500 lines)

| Category | Methods |
|----------|---------|
| Lifecycle | Init, OnStart, OnStop, HandleInitFailure, AddSysAbilityListener, OnAddSystemAbility, OnRemoveSystemAbility, OnAddDeviceManager, OnAddMemoryManager, OnAddDeviceProfile, OnRemoveDeviceProfile, OnAddSecurityGuard, OnRemoveSecurityGuard, InitServiceHandler, InitPlugin |
| IPC Callbacks | CallbackEnter, CallbackExit |
| Permission (HIGH-RISK) | VerifyPermission, IsCallerUidValid, IsCopyable, IsSystemAppByFullTokenID, AddPermissionRecord |
| Data Validation (HIGH-RISK) | IsDataValid, IsDataAged, GetSdkVersion, CheckMdmShareOption, UpdateShareOption |
| Client Death | DelayGetterDeathRecipient, EntryGetterDeathRecipient, PasteboardDeathRecipient, RegisterClientDeathObserver, DetachPasteboard, AppExit |
| Critical State | UpdateAgedTime, CancelCriticalTimer, HasActivePasteboardWork, RefreshCriticalState, SetCriticalTimer |
| Dialog | ShowHintToast, ShouldSkipToast, CheckAndRecordHint |
| Event State | GetCurrentEvent, SetCurrentEvent |
| IPC Stubs | Delegation stubs for all moved public methods |

## Build Changes

For each commit, update `services/BUILD.gn`:
- Add new `.cpp` file to `pasteboard_service` target `sources`
- No new libraries; all code compiles into `libpasteboard_service.so`

## Verification

Each commit must pass:
```bash
bash build/prebuilts_config.sh --download-sdk
hb build pasteboard -i
hb build pasteboard -t
```

## Constraints

- No public API signature changes
- No permission/security logic changes
- No DFX/logging removal
- Copyright header: `Copyright (c) 2026 Huawei Device Co., Ltd.` for new files
- Namespace: `OHOS::MiscServices`
- C++ style: PascalCase classes, 4-space indent, Apache 2.0 headers
