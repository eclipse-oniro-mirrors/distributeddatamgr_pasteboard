/*
 * Copyright (c) 2025 Huawei Device Co., Ltd.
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

#ifndef KVSTORE_OBSERVER_H
#define KVSTORE_OBSERVER_H

#include "gmock/gmock.h"

#include "types.h"

namespace OHOS::DistributedKv {
class Blob;
using Key = OHOS::DistributedKv::Blob;
using Value = OHOS::DistributedKv::Blob;

class ChangeNotificationInterface {
public:
    ChangeNotificationInterface() {}
    virtual ~ChangeNotificationInterface() {}
    virtual std::vector<Entry> &GetInsertEntries() = 0;
    virtual std::vector<Entry> &GetUpdateEntries() = 0;
};

class ChangeNotificationMock : public ChangeNotificationInterface {
public:
    static ChangeNotificationMock* GetChangeNotificationInterface()
    {
        return mock.load();
    }
    ChangeNotificationMock()
    {
        mock = this;
    }
    ~ChangeNotificationMock() {}

    MOCK_METHOD(std::vector<Entry>&, GetInsertEntries, (), (override));
    MOCK_METHOD(std::vector<Entry>&, GetUpdateEntries, (), (override));
private:
    static inline std::atomic<ChangeNotificationMock*> mock = nullptr;
};

class ChangeNotification {
public:
    ChangeNotification() {}
    ~ChangeNotification() {}
    const std::vector<Entry> &GetInsertEntries() const
    {
        auto changeNotificationMock = ChangeNotificationMock::GetChangeNotificationInterface();
        if (changeNotificationMock == nullptr) {
            return {};
        }
        return changeNotificationMock->GetInsertEntries();
    }
    const std::vector<Entry> &GetUpdateEntries() const
    {
        auto changeNotificationMock = ChangeNotificationMock::GetChangeNotificationInterface();
        if (changeNotificationMock == nullptr) {
            return {};
        }
        return changeNotificationMock->GetUpdateEntries();
    }
};
class KvStoreObserver {
public:
    enum ChangeOp : int32_t {
        OP_INSERT,
        OP_UPDATE,
        OP_DELETE,
        OP_BUTT,
    };
    using Keys = std::vector<std::string>[OP_BUTT];
    KvStoreObserver() = default;
    virtual ~KvStoreObserver() {}
    virtual void OnChange(const ChangeNotification &changeNotification) {}
    virtual void OnChange(const DataOrigin &origin, Keys &&keys) {}
    virtual void OnSwitchChange(const SwitchNotification &notification) {}
};
} // namespace DistributedKv
#endif  // KVSTORE_OBSERVER_H
