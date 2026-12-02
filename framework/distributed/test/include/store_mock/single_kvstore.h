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

#ifndef SINGLE_KVSTORE_H
#define SINGLE_KVSTORE_H

#include "gmock/gmock.h"
#include "types.h"


namespace OHOS::DistributedKv {
using Key = OHOS::DistributedKv::Blob;
using Value = OHOS::DistributedKv::Blob;

class KvStoreSyncCallback;
class KvStoreObserver;
class DataQuery;
class KvStoreResultSet;
class StoreMockInterface {
public:
    StoreMockInterface() {}
    virtual ~StoreMockInterface() {}

    virtual Status Put(const Key &key, const Value &value) = 0;
    virtual Status PutBatch(const std::vector<Entry> &entries) = 0;
    virtual Status Get(const Key &key, Value &value) = 0;
    virtual Status Sync(const std::vector<std::string> &devices, SyncMode mode, const DataQuery &query,
        bool isRetry, std::shared_ptr<KvStoreSyncCallback> syncCallback) = 0;
    virtual Status DeleteBatch(const std::vector<Key> &keys) = 0;
    virtual Status RemoveDeviceData(const std::string &device) = 0;
    virtual Status GetEntries(const DataQuery &query, std::vector<Entry> &entries) = 0;
    virtual Status GetResultSet(const Key &prefix, std::shared_ptr<KvStoreResultSet> &resultSet) = 0;
    virtual Status SubscribeKvStore(SubscribeType type, std::shared_ptr<KvStoreObserver> observer) = 0;
    virtual Status UnSubscribeKvStore(SubscribeType type, std::shared_ptr<KvStoreObserver> observer) = 0;
};

class SingleKvStore : public StoreMockInterface {
public:
    static SingleKvStore* GetStoreMockInterface()
    {
        return mock.load();
    }
    SingleKvStore() {}
    ~SingleKvStore() {}

    MOCK_METHOD(Status, Put, (const Key &key, const Value &value), (override));
    MOCK_METHOD(Status, PutBatch, (const std::vector<Entry> &entries), (override));
    MOCK_METHOD(Status, Get, (const Key &key, Value &value), (override));
    MOCK_METHOD(Status, Sync, (const std::vector<std::string> &devices, SyncMode mode, const DataQuery &query,
        bool isRetry, std::shared_ptr<KvStoreSyncCallback> syncCallback), (override));
    MOCK_METHOD(Status, DeleteBatch, (const std::vector<Key> &keys), (override));
    MOCK_METHOD(Status, RemoveDeviceData, ((const std::string &device)), (override));
    MOCK_METHOD(Status, GetEntries, (const DataQuery &query, std::vector<Entry> &entries), (override));
    MOCK_METHOD(Status, GetResultSet, (const Key &prefix, std::shared_ptr<KvStoreResultSet> &resultSet), (override));
    MOCK_METHOD(Status, SubscribeKvStore, (SubscribeType type, std::shared_ptr<KvStoreObserver> observer), (override));
    MOCK_METHOD(Status, UnSubscribeKvStore,
        (SubscribeType type, std::shared_ptr<KvStoreObserver> observer), (override));
private:
    static inline std::atomic<SingleKvStore*> mock = nullptr;
};

class KvStoreResultSetInterface {
public:
    KvStoreResultSetInterface() {}
    virtual ~KvStoreResultSetInterface() {}
    virtual Status GetEntry(Entry &entry) = 0;
    virtual bool MoveToNext() = 0;
};

class ResultSetMock : public KvStoreResultSetInterface {
public:
    static ResultSetMock* GetKvStoreResultSetInterface()
    {
        return mock.load();
    }
    ResultSetMock()
    {
        mock = this;
    }
    ~ResultSetMock() {}
    MOCK_METHOD(Status, GetEntry, (Entry &entry), (override));
    MOCK_METHOD(bool, MoveToNext, (), (override));
private:
    static inline std::atomic<ResultSetMock*> mock = nullptr;
};

class KvStoreResultSet {
public:
    Status GetEntry(Entry &entry)
    {
        auto resultSetMock = ResultSetMock::GetKvStoreResultSetInterface();
        if (resultSetMock == nullptr) {
            return Status::ERROR;
        }
        return resultSetMock->GetEntry(entry);
    }
    bool MoveToNext()
    {
        auto resultSetMock = ResultSetMock::GetKvStoreResultSetInterface();
        if (resultSetMock == nullptr) {
            return false;
        }
        return resultSetMock->MoveToNext();
    }
};

class DataQueryInterface {
public:
    DataQueryInterface() {};
    ~DataQueryInterface() = default;
    virtual DataQuery &KeyPrefix(const std::string &prefix) = 0;
    virtual std::string ToString() const = 0;
};

class DataQueryMock : public DataQueryInterface {
public:
    static DataQueryMock* GetDataQueryInterface()
    {
        return mock.load();
    }
    DataQueryMock()
    {
        mock = this;
    }
    ~DataQueryMock() {}
    MOCK_METHOD(DataQuery&, KeyPrefix, (const std::string &prefix), (override));
    MOCK_METHOD(std::string, ToString, (), (const));
private:
    static inline std::atomic<DataQueryMock*> mock = nullptr;
};
class DataQuery {
public:
    DataQuery &KeyPrefix(const std::string &prefix)
    {
        auto dataQueryMock = DataQueryMock::GetDataQueryInterface();
        if (dataQueryMock == nullptr) {
            return *this;
        }
        return dataQueryMock->KeyPrefix(prefix);
    }

    std::string ToString() const
    {
        auto dataQueryMock = DataQueryMock::GetDataQueryInterface();
        if (dataQueryMock == nullptr) {
            return "";
        }
        return dataQueryMock->ToString();
    }
private:
    static inline std::atomic<DataQuery*> mock = nullptr;
};
} // namespace OHOS::DistributedKv
# endif //SINGLE_KVSTORE_H