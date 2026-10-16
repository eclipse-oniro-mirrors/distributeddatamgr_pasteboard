/*
 * Copyright (c) 2024 Huawei Device Co., Ltd.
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

#include "store_observer.h"

#include "pasteboard_hilog.h"
#include "utils.h"

namespace OHOS::MiscServices {
void StoreObserver::OnChange(const ChangeNotification &changeNotification)
{
    PASTEBOARD_HILOGD(PASTEBOARD_MODULE_SERVICE, "KvStoreObserverClient::OnChange enter");
    auto entries = changeNotification.GetInsertEntries();
    auto updateEntries = changeNotification.GetUpdateEntries();
    entries.insert(entries.end(), updateEntries.begin(), updateEntries.end());
    for (const auto &entry : entries) {
        PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "recv change event=%{private}s", entry.key.ToString().c_str());
        if (entry.key.ToString().find(Utils::REQUEST_PREFIX) == 0) {
            if (!handler_) {
                PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "request handler is null");
                continue;
            }
            RequestEvent requestEvt;
            requestEvt.Unmarshall(entry.value.ToString());
            handler_(requestEvt);
            return;
        }
        if (entry.key.ToString().find(Utils::RESPONSE_PREFIX) == 0) {
            ResponseEvent responseEvt;
            responseEvt.Unmarshall(entry.value.ToString());
            result_.SetValue(responseEvt);
            return;
        }
    }
}

void StoreObserver::InitRequestHandler(const RequestHandler &handler)
{
    handler_ = std::move(handler);
}

void StoreObserver::InitInterval(uint32_t interval)
{
    result_.SetInterval(interval);
}

StoreObserver::ResponseEvent StoreObserver::GetResponseEvent()
{
    return result_.GetValue();
}

bool StoreObserver::RequestEvent::Marshal(Serializable::json &node) const
{
    bool ret = true;
    ret = ret && SetValue(node, version, GET_NAME(version));
    ret = ret && SetValue(node, seqId, GET_NAME(seqId));
    ret = ret && SetValue(node, deviceId, GET_NAME(deviceId));
    ret = ret && SetValue(node, targetDeviceId, GET_NAME(targetDeviceId));
    ret = ret && SetValue(node, dataType, GET_NAME(dataType));
    ret = ret && SetValue(node, recordId, GET_NAME(recordId));
    return ret;
}

bool StoreObserver::RequestEvent::Unmarshal(const Serializable::json &node)
{
    bool ret = true;
    ret = ret && GetValue(node, GET_NAME(version), version);
    ret = ret && GetValue(node, GET_NAME(seqId), seqId);
    ret = ret && GetValue(node, GET_NAME(deviceId), deviceId);
    ret = ret && GetValue(node, GET_NAME(targetDeviceId), targetDeviceId);
    ret = ret && GetValue(node, GET_NAME(dataType), dataType);
    ret = ret && GetValue(node, GET_NAME(recordId), recordId);
    return ret;
}

std::string StoreObserver::RequestEvent::ToString() const
{
    std::string str;
    str += "version=" + std::to_string(version);
    str += ", seqId=" + std::to_string(seqId);
    str += ", recordId=" + std::to_string(recordId);
    str += ", dataType=" + dataType;
    str += ", deviceId=" + Utils::AnonymousDeviceId(deviceId);
    str += ", targetDeviceId=" + Utils::AnonymousDeviceId(targetDeviceId);
    return str;
}

bool StoreObserver::ResponseEvent::Marshal(Serializable::json &node) const
{
    bool ret = true;
    ret = ret && SetValue(node, seqId, GET_NAME(seqId));
    ret = ret && SetValue(node, result, GET_NAME(result));
    ret = ret && SetValue(node, version, GET_NAME(version));
    ret = ret && SetValue(node, recordId, GET_NAME(recordId));
    ret = ret && SetValue(node, dataType, GET_NAME(dataType));
    return ret;
}

bool StoreObserver::ResponseEvent::Unmarshal(const Serializable::json &node)
{
    bool ret = true;
    ret = ret && GetValue(node, GET_NAME(seqId), seqId);
    ret = ret && GetValue(node, GET_NAME(result), result);
    ret = ret && GetValue(node, GET_NAME(version), version);
    ret = ret && GetValue(node, GET_NAME(recordId), recordId);
    ret = ret && GetValue(node, GET_NAME(dataType), dataType);
    return ret;
}

std::string StoreObserver::ResponseEvent::ToString() const
{
    std::string str;
    str += "version=" + std::to_string(version);
    str += ", seqId=" + std::to_string(seqId);
    str += ", recordId=" + std::to_string(recordId);
    str += ", dataType=" + dataType;
    str += ", result=" + std::to_string(result);
    return str;
}
} // namespace OHOS::MiscServices
