/*
 * Copyright (c) 2023 Huawei Device Co., Ltd.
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
#include "store.h"
#include <thread>
#include "os_account_manager.h"
#include "pasteboard_hilog.h"
#include "distributed_kv_data_manager.h"
#include "utils.h"

namespace OHOS::MiscServices {
Store::Store()
{
}

Store::~Store()
{
}

Status Store::RemoveDeviceData(const std::string &device)
{
    std::lock_guard<decltype(mutex)> lockGuard(mutex);
    if (store_ == nullptr && Initialize() != Status::SUCCESS) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "store_ is nullptr");
        return Status::ERROR;
    }
    auto res = store_->RemoveDeviceData("");
    if (res == DistributedKv::Status::DATA_CORRUPTED) {
        RebuildKvStore();
    }
    return res;
}

Status Store::PutBatch(const std::vector<Entry> &entries)
{
    std::string info;
    for (const auto &entry : entries) {
        info += entry.key.ToString() + "\n";
    }
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "size=%{public}zu, keys=%{private}s", entries.size(), info.c_str());
    std::lock_guard<decltype(mutex)> lockGuard(mutex);
    if (store_ == nullptr && Initialize() != Status::SUCCESS) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "store_ is nullptr");
        return Status::ERROR;
    }
    auto res = store_->PutBatch(entries);
    if (res == DistributedKv::Status::DATA_CORRUPTED && RebuildKvStore() == Status::SUCCESS) {
        res = store_->PutBatch(entries);
    }
    return res;
}

Status Store::GetEntries(const DataQuery &query, std::vector<Entry> &entries)
{
    std::lock_guard<decltype(mutex)> lockGuard(mutex);
    if (store_ == nullptr && Initialize() != Status::SUCCESS) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "store_ is nullptr");
        return Status::ERROR;
    }
    auto res = store_->GetEntries(query, entries);
    if (res == DistributedKv::Status::DATA_CORRUPTED) {
        RebuildKvStore();
    }
    std::string info;
    for (const auto &entry : entries) {
        info += entry.key.ToString() + "\n";
    }
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "query=%{private}s, size=%{public}zu, keys=%{private}s",
        query.ToString().c_str(), entries.size(), info.c_str());
    return res;
}

Status Store::Put(const Key &key, std::string &value)
{
    std::lock_guard<decltype(mutex)> lockGuard(mutex);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "key=%{private}s", key.ToString().c_str());
    if (store_ == nullptr && Initialize() != Status::SUCCESS) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "store_ is nullptr");
        return Status::ERROR;
    }
    auto res = store_->Put(key, value);
    if (res == DistributedKv::Status::DATA_CORRUPTED && RebuildKvStore() == Status::SUCCESS) {
        res = store_->Put(key, value);
    }
    return res;
}

Status Store::Get(const Key &key, Value &value)
{
    std::lock_guard<decltype(mutex)> lockGuard(mutex);
    if (store_ == nullptr && Initialize() != Status::SUCCESS) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "store_ is nullptr");
        return Status::ERROR;
    }
    auto res = store_->Get(key, value);
    if (res == DistributedKv::Status::DATA_CORRUPTED) {
        RebuildKvStore();
    }
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "key=%{private}s", key.ToString().c_str());
    return res;
}

Status Store::GetResultSet(const Key &prefix, std::shared_ptr<KvStoreResultSet> &resultSet)
{
    std::lock_guard<decltype(mutex)> lockGuard(mutex);
    if (store_ == nullptr && Initialize() != Status::SUCCESS) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "store_ is nullptr");
        return Status::ERROR;
    }
    auto res = store_->GetResultSet(prefix, resultSet);
    if (res == DistributedKv::Status::DATA_CORRUPTED) {
        RebuildKvStore();
    }
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "prefix=%{private}s", prefix.ToString().c_str());
    return res;
}

Status Store::DeleteBatch(const std::vector<Key> &deleteKeys)
{
    std::lock_guard<decltype(mutex)> lockGuard(mutex);
    if (store_ == nullptr && Initialize() != Status::SUCCESS) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "store_ is nullptr");
        return Status::ERROR;
    }
    auto res = store_->DeleteBatch(deleteKeys);
    if (res == DistributedKv::Status::DATA_CORRUPTED) {
        RebuildKvStore();
    }
    std::string info;
    for (const auto &key : deleteKeys) {
        info += key.ToString() + "\n";
    }
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "keys=%{private}s", info.c_str());
    return res;
}

Status Store::Sync(const std::vector<std::string> &devices, SyncMode mode, const DataQuery &query,
    bool isRetry, std::shared_ptr<KvStoreSyncCallback> callback)
{
    std::lock_guard<decltype(mutex)> lockGuard(mutex);
    if (store_ == nullptr && Initialize() != Status::SUCCESS) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "store_ is nullptr");
        return Status::ERROR;
    }
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "sync start, mode=%{public}d, query=%{private}s",
        static_cast<int32_t>(mode), query.ToString().c_str());
    auto res = store_->Sync(devices, mode, query, isRetry, callback);
    if (res == DistributedKv::Status::DATA_CORRUPTED && RebuildKvStore() == Status::SUCCESS) {
        res = store_->Sync(devices, mode, query, isRetry, callback);
    }
    return res;
}

Status Store::SubscribeKvStore(SubscribeType type, std::shared_ptr<KvStoreObserver> observer)
{
    std::lock_guard<decltype(mutex)> lockGuard(mutex);
    if (store_ == nullptr && Initialize() != Status::SUCCESS) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "store_ is nullptr");
        return Status::ERROR;
    }
    auto res = store_->SubscribeKvStore(type, observer);
    if (res == DistributedKv::Status::DATA_CORRUPTED && RebuildKvStore() == Status::SUCCESS) {
        res = store_->SubscribeKvStore(type, observer);
    }
    return res;
}

Status Store::UnSubscribeKvStore(SubscribeType type, std::shared_ptr<KvStoreObserver> observer)
{
    std::lock_guard<decltype(mutex)> lockGuard(mutex);
    if (store_ == nullptr && Initialize() != Status::SUCCESS) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "store_ is nullptr");
        return Status::ERROR;
    }
    auto res = store_->UnSubscribeKvStore(type, observer);
    if (res == DistributedKv::Status::DATA_CORRUPTED && RebuildKvStore() == Status::SUCCESS) {
        res = store_->UnSubscribeKvStore(type, observer);
    }
    return res;
}

static Options PackOption(int32_t userId, std::string dirPrefix, std::string dirSuffix)
{
    Options options;
    options.backup = false;
    options.autoSync = false;
    options.rebuild = true;
    options.baseDir = dirPrefix + std::to_string(userId) + dirSuffix;
    options.securityLevel = S3;
    options.area = EL2;
    options.kvStoreType = SINGLE_VERSION;
    options.authType = IDENTICAL_ACCOUNT;
    options.subUser = userId;
    return options;
}

Status Store::Initialize()
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "init start");
    DistributedKvDataManager manager;
    auto userId = Utils::GetCurrentAccountId();
    if (userId == Utils::ERROR_USERID) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "query active user fail");
        return Status::ERROR;
    }
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "query active user success userId=%{public}d", userId);
    Options options = PackOption(userId, BASE_DIR_PREFIX, BASE_DIR_SUFFIX);
    uint32_t retry = 0;
    Status status;
    std::lock_guard<decltype(mutex)> lockGuard(mutex);
    if (isNeedRemoveKvStore_) {
        status = manager.DeleteKvStore({ APP_ID }, { STORE_ID }, OLD_BASE_DIR);
        if (status != Status::SUCCESS) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "delete old kv store failed status: %{public}d", status);
        }
        isNeedRemoveKvStore_ = false;
    }
    while (store_ == nullptr && retry < MAX_RETRY_TIMES) {
        bool isDeactivating = false;
        auto ret = AccountSA::OsAccountManager::IsOsAccountDeactivating(userId, isDeactivating);
        if (ret != ERR_OK || isDeactivating) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE,
                "user deactivating, userId= %{public}d, ret=%{public}d", userId, ret);
            return Status::ERROR;
        }
        status = manager.GetSingleKvStore(options, { APP_ID }, { STORE_ID }, store_);
        PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "result is: %{public}d, retry: %{public}d", status, retry);
        if (status == Status::DB_CANT_OPEN) {
            status = manager.DeleteKvStore({ APP_ID }, { STORE_ID }, options.baseDir, userId);
            PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "delete kv store end, status:%{public}d", status);
        }
        if (store_ == nullptr) {
            std::this_thread::sleep_for(std::chrono::milliseconds(RETRY_INTERVAL));
        }
        retry++;
    }
    if (store_ == nullptr) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "Initialize failed, retry time:%{public}d, status:%{public}d",
            retry, status);
        status = (status == Status::SUCCESS) ? Status::ERROR : status;
    }
    return status;
}

Status Store::OpenKvStore(int32_t userId)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "open kv store userId=%{public}d", userId);
    std::lock_guard<decltype(mutex)> lockGuard(mutex);
    DistributedKvDataManager manager;
    Options options = PackOption(userId, BASE_DIR_PREFIX, BASE_DIR_SUFFIX);
    Status status;
    uint32_t retry = 0;
    store_ = nullptr;
    while (retry < MAX_RETRY_TIMES) {
        bool isDeactivating = false;
        auto ret = AccountSA::OsAccountManager::IsOsAccountDeactivating(userId, isDeactivating);
        if (ret != ERR_OK || isDeactivating) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE,
                "user deactivating, userId= %{public}d, ret=%{public}d", userId, ret);
            return Status::ERROR;
        }
        status = manager.GetSingleKvStore(options, { APP_ID }, { STORE_ID }, store_);
        PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "result is: %{public}d, retry: %{public}d", status, retry);
        if (status == Status::SUCCESS) {
            break;
        }
        if (status == Status::DB_CANT_OPEN) {
            status = manager.DeleteKvStore({ APP_ID }, { STORE_ID }, options.baseDir, userId);
            PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "delete kv store end, status:%{public}d", status);
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(RETRY_INTERVAL));
        retry++;
    }
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "open kv store end, status:%{public}d", status);
    return status;
}

Status Store::RebuildKvStore()
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "Re-build KvStore");
    std::lock_guard<decltype(mutex)> lockGuard(mutex);
    store_ = nullptr;
    Status status;
    DistributedKvDataManager manager;
    auto userId = Utils::GetCurrentAccountId();
    if (userId == Utils::ERROR_USERID) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "query active user fail");
        return Status::ERROR;
    }
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "query active user success userId=%{public}d", userId);
    auto baseDir = BASE_DIR_PREFIX + std::to_string(userId) + BASE_DIR_SUFFIX;
    status = manager.DeleteKvStore({ APP_ID }, { STORE_ID }, baseDir, userId);
    if (status != Status::SUCCESS) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "delete failed status: %{public}d", status);
    }
    isSubscibe_ = false;
    status = Initialize();
    if (status != Status::SUCCESS) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "rebuild failed, status: %{public}d", status);
    }
    return status;
}

bool Store::RemoveLocalData(const Key &prefix)
{
    return RemoveData(prefix, false);
}

bool Store::RemoveDirtyData(const Key &prefix, const Key &exceptPrefix)
{
    return RemoveData(prefix, true, exceptPrefix);
}

bool Store::RemoveData(const Key &prefix, bool isFilter, const Key &exceptPrefix)
{
    std::lock_guard<decltype(mutex)> lockGuard(mutex);
    std::shared_ptr<KvStoreResultSet> resultSet = nullptr;
    auto status = GetResultSet(prefix, resultSet);
    if (status != SUCCESS || resultSet == nullptr) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "GetResultSet failed");
        return false;
    }

    std::vector<Key> deleteKeys;
    while (resultSet->MoveToNext()) {
        Entry entry;
        resultSet->GetEntry(entry);
        if (!isFilter || !entry.key.StartsWith(exceptPrefix)) {
            deleteKeys.push_back(std::move(entry.key));
        }
    }
    resultSet = nullptr;
    DeleteBatch(deleteKeys);
    return status == SUCCESS;
}
} // namespace OHOS::MiscServices