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

#ifndef PASTEBOARD_GETTER_RESPONSE_STUB_H
#define PASTEBOARD_GETTER_RESPONSE_STUB_H

#include <atomic>
#include <chrono>
#include <cinttypes>
#include <condition_variable>
#include <map>
#include <memory>
#include <mutex>
#include <random>
#include <vector>

#include "ipasteboard_getter_response.h"
#include "ipc_skeleton.h"
#include "iremote_stub.h"
#include "message_parcel_warp.h"
#include "pasteboard_error.h"
#include "pasteboard_hilog.h"
#include "pasteboard_serv_ipc_interface_code.h"

namespace OHOS {
namespace MiscServices {
constexpr int64_t GETTER_RESPONSE_TIMEOUT_MS = 10000;
constexpr int64_t MAX_WAITING_GETTER_SESSIONS = 12;

enum class GetterWaitStatus {
    COMPLETED,
    TIMEOUT,
    BUSY,
};

struct GetterResponse {
    int32_t result = static_cast<int32_t>(PasteboardError::OTHER_ERROR);
    std::vector<uint8_t> tlv;
};

class PasteboardGetterResponseStub : public IRemoteStub<IPasteboardGetterResponse> {
public:
    static sptr<PasteboardGetterResponseStub> GetInstance()
    {
        static sptr<PasteboardGetterResponseStub> instance = sptr<PasteboardGetterResponseStub>::MakeSptr();
        return instance;
    }

    static void SetWaitTimeout(int64_t timeoutMs)
    {
        waitTimeoutMs_.store(timeoutMs);
    }

    static void SetMaxWaitingSessions(int64_t maxSessions)
    {
        maxWaitingSessions_.store(maxSessions);
    }

    uint64_t CreateSession(const sptr<IRemoteObject> &requestTarget, uint32_t expectedTokenId)
    {
        std::lock_guard<std::mutex> lock(sessionsMutex_);
        uint64_t sessionId = GenerateSessionId();
        auto waiter = std::make_shared<Waiter>();
        waiter->expectedTokenId = expectedTokenId;
        waiters_[sessionId] = waiter;
        return sessionId;
    }

    void RemoveSession(uint64_t sessionId)
    {
        std::lock_guard<std::mutex> lock(sessionsMutex_);
        waiters_.erase(sessionId);
    }

    GetterWaitStatus WaitForResponse(uint64_t sessionId, int64_t timeoutMs, std::shared_ptr<GetterResponse> &response)
    {
        response = nullptr;
        std::shared_ptr<Waiter> waiter = nullptr;
        {
            std::lock_guard<std::mutex> lock(sessionsMutex_);
            auto it = waiters_.find(sessionId);
            if (it == waiters_.end() || it->second == nullptr) {
                return GetterWaitStatus::TIMEOUT;
            }
            waiter = it->second;
        }
        if (waitingCount_.fetch_add(1) >= maxWaitingSessions_.load()) {
            waitingCount_.fetch_sub(1);
            PASTEBOARD_HILOGW(PASTEBOARD_MODULE_SERVICE, "too many waiting getter sessions");
            return GetterWaitStatus::BUSY;
        }
        int64_t waitMs = timeoutMs;
        if (waitMs <= 0) {
            waitMs = waitTimeoutMs_.load();
        }
        if (waitMs <= 0) {
            waitMs = GETTER_RESPONSE_TIMEOUT_MS;
        }
        std::unique_lock<std::mutex> lock(waiter->mutex);
        bool completed = waiter->condition.wait_for(
            lock, std::chrono::milliseconds(waitMs), [&waiter] { return waiter->done; });
        waitingCount_.fetch_sub(1);
        if (!completed) {
            return GetterWaitStatus::TIMEOUT;
        }
        response = waiter->response;
        return GetterWaitStatus::COMPLETED;
    }

    bool NotifySession(uint64_t sessionId, int32_t result, const std::vector<uint8_t> &tlv)
    {
        std::shared_ptr<Waiter> waiter = nullptr;
        {
            std::lock_guard<std::mutex> lock(sessionsMutex_);
            auto it = waiters_.find(sessionId);
            if (it == waiters_.end() || it->second == nullptr) {
                PASTEBOARD_HILOGW(PASTEBOARD_MODULE_SERVICE,
                    "unknown getter response session:%{public}" PRIu64 ", result:%{public}d", sessionId, result);
                return false;
            }
            waiter = it->second;
        }
        auto response = std::make_shared<GetterResponse>();
        response->result = result;
        response->tlv = tlv;
        std::lock_guard<std::mutex> lock(waiter->mutex);
        if (waiter->done) {
            PASTEBOARD_HILOGW(PASTEBOARD_MODULE_SERVICE,
                "getter response session already done, session:%{public}" PRIu64, sessionId);
            return false;
        }
        waiter->response = response;
        waiter->done = true;
        waiter->condition.notify_all();
        return true;
    }

    int OnRemoteRequest(uint32_t code, MessageParcel &data, MessageParcel &reply, MessageOption &option) override
    {
        std::u16string localDescriptor = PasteboardGetterResponseStub::GetDescriptor();
        std::u16string remoteDescriptor = data.ReadInterfaceToken();
        if (remoteDescriptor != localDescriptor) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "remote descriptor is not equal to local descriptor");
            return ERR_INVALID_VALUE;
        }
        if (code != static_cast<uint32_t>(
                OHOS::Security::PasteboardServ::PasteboardGetterResponseInterfaceCode::ON_GETTER_RESPONSE)) {
            return IPCObjectStub::OnRemoteRequest(code, data, reply, option);
        }
        uint64_t sessionId = data.ReadUint64();
        int32_t result = data.ReadInt32();
        if (!CheckSession(sessionId)) {
            return ERR_OK;
        }
        std::vector<uint8_t> tlv;
        if (result == static_cast<int32_t>(PasteboardError::E_OK)) {
            int64_t rawDataSize = data.ReadInt64();
            if (rawDataSize < 0 || rawDataSize > MessageParcelWarp::GetRawDataSize()) {
                PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "invalid response raw data size, session:%{public}" PRIu64,
                    sessionId);
                NotifySession(sessionId, static_cast<int32_t>(PasteboardError::DESERIALIZATION_ERROR), tlv);
                return ERR_OK;
            }
            if (rawDataSize > 0) {
                MessageParcelWarp messageData;
                const uint8_t *rawData = reinterpret_cast<const uint8_t *>(
                    messageData.ReadRawData(data, static_cast<size_t>(rawDataSize)));
                if (rawData == nullptr) {
                    PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "read response tlv failed, session:%{public}" PRIu64,
                        sessionId);
                    NotifySession(sessionId, static_cast<int32_t>(PasteboardError::DESERIALIZATION_ERROR), tlv);
                    return ERR_OK;
                }
                tlv.assign(rawData, rawData + rawDataSize);
            }
        }
        NotifySession(sessionId, result, tlv);
        return ERR_OK;
    }

private:
    struct Waiter {
        std::mutex mutex;
        std::condition_variable condition;
        bool done = false;
        uint32_t expectedTokenId = 0;
        std::shared_ptr<GetterResponse> response;
    };

    uint64_t GenerateSessionId()
    {
        static std::mt19937_64 engine { std::random_device {}() };
        uint64_t sessionId = engine();
        while (sessionId == 0 || waiters_.find(sessionId) != waiters_.end()) {
            sessionId = engine();
        }
        return sessionId;
    }

    bool CheckSession(uint64_t sessionId)
    {
        std::lock_guard<std::mutex> lock(sessionsMutex_);
        auto it = waiters_.find(sessionId);
        if (it == waiters_.end() || it->second == nullptr) {
            PASTEBOARD_HILOGW(PASTEBOARD_MODULE_SERVICE, "unknown getter response session:%{public}" PRIu64, sessionId);
            return false;
        }
        auto waiter = it->second;
        auto callingTokenId = IPCSkeleton::GetCallingTokenID();
        if (callingTokenId != waiter->expectedTokenId) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE,
                "caller is not the expected getter owner, session:%{public}" PRIu64
                ", callingTokenId:%{public}u, expectedTokenId:%{public}u",
                sessionId, callingTokenId, waiter->expectedTokenId);
            return false;
        }
        if (waiter->done) {
            PASTEBOARD_HILOGW(PASTEBOARD_MODULE_SERVICE,
                "getter response session already done, session:%{public}" PRIu64, sessionId);
            return false;
        }
        return true;
    }

    static inline std::atomic<int64_t> waitTimeoutMs_ = GETTER_RESPONSE_TIMEOUT_MS;
    static inline std::atomic<int64_t> maxWaitingSessions_ = MAX_WAITING_GETTER_SESSIONS;
    static inline std::atomic<int64_t> waitingCount_ = 0;
    std::mutex sessionsMutex_;
    std::map<uint64_t, std::shared_ptr<Waiter>> waiters_;
};
} // namespace MiscServices
} // namespace OHOS
#endif // PASTEBOARD_GETTER_RESPONSE_STUB_H
