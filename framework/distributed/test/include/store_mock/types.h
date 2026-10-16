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

#ifndef TYPES_H
#define TYPES_H

#include <string>
#include <cstdint>
#include <cstddef>
#include <memory>

#include "Blob.h"

namespace OHOS::DistributedKv {
using Key = OHOS::DistributedKv::Blob;
using Value = OHOS::DistributedKv::Blob;
enum SyncMode : int32_t {
    /**
     * Sync remote data to local.
    */
    PULL,
    /**
     * Sync local data to remote.
    */
    PUSH,
    /**
     * Both push and pull.
    */
    PUSH_PULL,
};

enum Area : int32_t {
    EL0,
    EL1,
    EL2,
    EL3,
    EL4
};

enum SecurityLevel : int32_t {
    INVALID_LABEL = -1,
    NO_LABEL,
    S0,
    S1,
    S2,
    S3_EX,
    S3,
    S4,
};

enum AuthType : uint32_t {
    DEFAULT = 0,
    IDENTICAL_ACCOUNT
};

enum KvStoreType : int32_t {
    DEVICE_COLLABORATION,
    SINGLE_VERSION,
    MULTI_VERSION,
    LOCAL_ONLY,
    INVALID_TYPE,
};

struct AppId {
    std::string appId;
    operator std::string &() noexcept
    {
        return appId;
    }
    operator const std::string &() const noexcept
    {
        return appId;
    }

private:
    static constexpr int MAX_APP_ID_LEN = 256;
};

struct StoreId {
    std::string storeId;
    operator std::string &() noexcept
    {
        return storeId;
    }
    operator const std::string &() const noexcept
    {
        return storeId;
    }
};

struct Options {
    bool backup = true;
    bool autoSync = false;
    bool rebuild = false;;
    int32_t securityLevel = INVALID_LABEL;
    int32_t area = EL1;
    std::string baseDir = "";
    KvStoreType kvStoreType = DEVICE_COLLABORATION;
    AuthType authType = AuthType::DEFAULT;
    int32_t subUser = 0;
};

struct Entry {
    Key key;
    Value value;
};
struct SwitchData {
    /**
     * The value of switch data, one bit represents a switch state.
    */
    uint32_t value;

    /**
     * The effective bit count from low bit to high bit, must be 8, 16 or 24, max is 24.
    */
    uint16_t length;
};

enum SwitchState: uint32_t {
    /**
     * INSERT: means insert data.
    */
    INSERT = 0,

    /**
     * UPDATE: means update data.
    */
    UPDATE,

    /**
     * DELETE: means delete data.
    */
    DELETE,
};

enum Status : int32_t {
    SUCCESS = 0,
    ERROR = -1,
    TIME_OUT = -2,
    DATA_CORRUPTED = 2,
    STORE_NOT_OPEN = 3,
    DB_CANT_OPEN = 4,
};

struct SwitchNotification {
    /**
     * Switch data.
    */
    SwitchData data;

    /**
     * The device networkId.
    */
    std::string deviceId;

    /**
     * Switch state.
    */
    SwitchState state = SwitchState::INSERT;
};

struct DataOrigin {
    enum OriginType : int32_t {
        ORIGIN_NEARBY,
        ORIGIN_CLOUD,
        ORIGIN_ALL,
        ORIGIN_BUTT,
    };
    int32_t origin = ORIGIN_ALL;
    std::vector<std::string> id;
    std::string store;
};

enum SubscribeType : uint32_t {
    SUBSCRIBE_TYPE_LOCAL = 1,
    SUBSCRIBE_TYPE_REMOTE = 2,
    SUBSCRIBE_TYPE_CLOUD = 4,
    SUBSCRIBE_TYPE_ALL = 7,
};
} // namespace DistributedKv
#endif  // TYPES_H