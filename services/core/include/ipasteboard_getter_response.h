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

#ifndef I_PASTEBOARD_GETTER_RESPONSE_H
#define I_PASTEBOARD_GETTER_RESPONSE_H

#include <cinttypes>
#include <cstdint>
#include <vector>

#include "iremote_broker.h"
#include "message_option.h"
#include "message_parcel.h"
#include "message_parcel_warp.h"
#include "pasteboard_error.h"
#include "pasteboard_hilog.h"
#include "pasteboard_serv_ipc_interface_code.h"

namespace OHOS {
namespace MiscServices {
class IPasteboardGetterResponse : public IRemoteBroker {
public:
    virtual ~IPasteboardGetterResponse() = default;
    DECLARE_INTERFACE_DESCRIPTOR(u"ohos.miscservices.pasteboard.IPasteboardGetterResponse");
};

static inline int32_t SendGetterResponse(
    const sptr<IRemoteObject> &remote, uint64_t sessionId, int32_t result, const std::vector<uint8_t> &tlv)
{
    if (remote == nullptr) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_CLIENT, "response remote is null, sessionId:%{public}" PRIu64, sessionId);
        return static_cast<int32_t>(PasteboardError::INVALID_PARAM_ERROR);
    }
    MessageParcel response;
    if (!response.WriteInterfaceToken(IPasteboardGetterResponse::GetDescriptor())) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_CLIENT, "write descriptor failed, sessionId:%{public}" PRIu64, sessionId);
        return static_cast<int32_t>(PasteboardError::SERIALIZATION_ERROR);
    }
    if (!response.WriteUint64(sessionId) || !response.WriteInt32(result)) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_CLIENT, "write response failed, sessionId:%{public}" PRIu64, sessionId);
        return static_cast<int32_t>(PasteboardError::SERIALIZATION_ERROR);
    }
    if (result == static_cast<int32_t>(PasteboardError::E_OK)) {
        if (!response.WriteInt64(static_cast<int64_t>(tlv.size()))) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_CLIENT, "write tlv size failed, sessionId:%{public}" PRIu64, sessionId);
            return static_cast<int32_t>(PasteboardError::SERIALIZATION_ERROR);
        }
        if (!tlv.empty()) {
            MessageParcelWarp messageResponse;
            if (!messageResponse.WriteRawData(response, tlv.data(), tlv.size())) {
                PASTEBOARD_HILOGE(PASTEBOARD_MODULE_CLIENT, "write tlv failed, sessionId:%{public}" PRIu64, sessionId);
                return static_cast<int32_t>(PasteboardError::SERIALIZATION_ERROR);
            }
        }
    }
    MessageParcel reply;
    MessageOption option = { MessageOption::TF_ASYNC };
    return remote->SendRequest(
        static_cast<int>(OHOS::Security::PasteboardServ::PasteboardGetterResponseInterfaceCode::ON_GETTER_RESPONSE),
        response, reply, option);
}
} // namespace MiscServices
} // namespace OHOS
#endif // I_PASTEBOARD_GETTER_RESPONSE_H
