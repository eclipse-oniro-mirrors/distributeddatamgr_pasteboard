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

#ifndef PASTEBOARD_OBSERVER_MANAGER_H
#define PASTEBOARD_OBSERVER_MANAGER_H

#include "pasteboard_service.h"

namespace OHOS::MiscServices {
class PasteboardObserverManager {
public:
    explicit PasteboardObserverManager(PasteboardService &service);
    ~PasteboardObserverManager() = default;

    void NotifyEntityObservers(std::string &entity, EntityType entityType, uint32_t dataLength);
    int32_t GetAllEntryPlainText(uint32_t dataId, uint32_t recordId,
        std::vector<std::shared_ptr<PasteDataEntry>> &entries, std::string &primaryText);
    std::string GetAllPrimaryText(const PasteData &pasteData);
    int32_t ExtractEntity(const std::string &entity, std::string &location);
    void OnRecognizePasteData(const std::string &primaryText);
    void OnRecognizePasteDataInner(const std::string &primaryText, void *nulHandle);
    void RecognizePasteData(PasteData &pasteData);
    int32_t SubscribeEntityObserver(
        EntityType entityType, uint32_t expectedDataLength, const sptr<IEntityRecognitionObserver> &observer);
    int32_t UnsubscribeEntityObserver(
        EntityType entityType, uint32_t expectedDataLength, const sptr<IEntityRecognitionObserver> &observer);
    void UnsubscribeAllEntityObserver();
    int32_t SubscribeDisposableObserver(const sptr<IPasteboardDisposableObserver> &observer,
        int32_t targetWindowId, DisposableType type, uint32_t maxLength);
    int32_t SubscribeObserver(
        PasteboardObserverType type, const sptr<IPasteboardChangedObserver> &observer);
    int32_t ResubscribeObserver(
        PasteboardObserverType type, const sptr<IPasteboardChangedObserver> &observer);
    int32_t UnsubscribeObserver(
        PasteboardObserverType type, const sptr<IPasteboardChangedObserver> &observer);
    int32_t UnsubscribeAllObserver(PasteboardObserverType type);
    uint32_t GetAllObserversSize(int32_t userId, pid_t pid);
    uint32_t GetObserversSize(int32_t userId, pid_t pid, ObserverMap &observerMap);
    bool AddObserver(
        int32_t userId, const sptr<IPasteboardChangedObserver> &observer, ObserverMap &observerMap);
    void RemoveSingleObserver(
        int32_t userId, const sptr<IPasteboardChangedObserver> &observer, ObserverMap &observerMap);
    void RemoveAllObserver(int32_t userId, ObserverMap &observerMap);
    void NotifyObservers(std::string bundleName, int32_t userId, PasteboardEventStatus status);
    void RemoveObserverByPid(int32_t userId, pid_t pid, ObserverMap &observerMap);

private:
    PasteboardService &service_;
};
} // namespace OHOS::MiscServices
#endif // PASTEBOARD_OBSERVER_MANAGER_H
