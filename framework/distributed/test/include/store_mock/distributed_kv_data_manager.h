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

#ifndef DISTRIBUTED_KV_DATA_MANAGER_H
#define DISTRIBUTED_KV_DATA_MANAGER_H

#include "gmock/gmock.h"
#include "types.h"

namespace OHOS::DistributedKv {

class SingleKvStore;
class KvManagerMockInterface {
public:
    KvManagerMockInterface() {}
    virtual ~KvManagerMockInterface() {}

    virtual Status CloseKvStore() = 0;
    virtual Status DeleteKvStore() = 0;
    virtual Status GetSingleKvStore(const Options &options, const AppId &appId, const StoreId &storeId,
        std::shared_ptr<SingleKvStore> &singleKvStore) = 0;
};

class ManagerMock : public KvManagerMockInterface {
public:
    static ManagerMock* GetManagerMockInterface()
    {
        return mock.load();
    }
    ManagerMock()
    {
        mock = this;
    }
    ~ManagerMock() {}

    MOCK_METHOD(Status, CloseKvStore, (), (override));
    MOCK_METHOD(Status, DeleteKvStore, (), (override));
    MOCK_METHOD(Status, GetSingleKvStore, (const Options &options, const AppId &appId, const StoreId &storeId,
        std::shared_ptr<SingleKvStore> &singleKvStore), (override));
private:
    static inline std::atomic<ManagerMock*> mock = nullptr;
};
class DistributedKvDataManager {
public:
    Status CloseKvStore(const AppId &appId, const StoreId &storeId, int32_t subUser = 0)
    {
        auto managerInterface = ManagerMock::GetManagerMockInterface();
        if (managerInterface == nullptr) {
            return Status::ERROR;
        }
        return managerInterface->CloseKvStore();
    }
    Status DeleteKvStore(const AppId &appId, const StoreId &storeId, const std::string &path = "", int32_t subUser = 0)
    {
        auto managerInterface = ManagerMock::GetManagerMockInterface();
        if (managerInterface == nullptr) {
            return Status::ERROR;
        }
        return managerInterface->DeleteKvStore();
    }
    Status GetSingleKvStore(const Options &options, const AppId &appId, const StoreId &storeId,
        std::shared_ptr<SingleKvStore> &singleKvStore)
    {
        auto managerInterface = ManagerMock::GetManagerMockInterface();
        if (managerInterface == nullptr) {
            return Status::ERROR;
        }
        return managerInterface->GetSingleKvStore(options, appId, storeId, singleKvStore);
    }
};
} // namespace DistributedKv
# endif //DISTRIBUTED_KV_DATA_MANAGER_H