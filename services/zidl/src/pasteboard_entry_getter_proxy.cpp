/*
 * Copyright (c) 2024-2026 Huawei Device Co., Ltd.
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

#include "pasteboard_entry_getter_proxy.h"

#include "message_parcel_warp.h"
#include "pasteboard_error.h"
#include "pasteboard_getter_response_stub.h"
#include "pasteboard_hilog.h"
#include "pasteboard_serv_ipc_interface_code.h"

namespace OHOS {
namespace MiscServices {
using namespace OHOS::Security::PasteboardServ;
PasteboardEntryGetterProxy::PasteboardEntryGetterProxy(const sptr<IRemoteObject> &object)
    : IRemoteProxy<IPasteboardEntryGetter>(object)
{
}

int32_t PasteboardEntryGetterProxy::MakeRequest(uint32_t recordId, PasteDataEntry &value, MessageParcel &request)
{
    if (!request.WriteInterfaceToken(GetDescriptor())) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "write descriptor failed");
        return static_cast<int32_t>(PasteboardError::SERIALIZATION_ERROR);
    }
    if (!request.WriteUint32(recordId)) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "write recordId failed");
        return static_cast<int32_t>(PasteboardError::SERIALIZATION_ERROR);
    }
    std::vector<uint8_t> sendEntryTLV(0);
    if (!value.Encode(sendEntryTLV)) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "marshall entry value failed");
        return static_cast<int32_t>(PasteboardError::SERIALIZATION_ERROR);
    }
    if (!request.WriteInt64(sendEntryTLV.size())) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "write entry tlv raw data size failed");
        return static_cast<int32_t>(PasteboardError::SERIALIZATION_ERROR);
    }
    MessageParcelWarp messageRequest;
    size_t tlvSize = sendEntryTLV.size();
    if (!messageRequest.WriteRawData(request, sendEntryTLV.data(), tlvSize)) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "write entry tlv raw data failed size:%{public}zu", tlvSize);
        return static_cast<int32_t>(PasteboardError::SERIALIZATION_ERROR);
    }
    return static_cast<int32_t>(PasteboardError::E_OK);
}

int32_t PasteboardEntryGetterProxy::GetRecordValueByType(uint32_t recordId, PasteDataEntry &value)
{
    return GetRecordValueByType(recordId, value, 0);
}

void PasteboardEntryGetterProxy::SetExpectedTokenId(uint32_t tokenId)
{
    expectedTokenId_ = tokenId;
}

int32_t PasteboardEntryGetterProxy::GetRecordValueByType(
    uint32_t recordId, PasteDataEntry &value, int64_t timeoutMs)
{
    MessageParcel request;
    auto res = MakeRequest(recordId, value, request);
    if (res != static_cast<int32_t>(PasteboardError::E_OK)) {
        return res;
    }
    if (Remote() == nullptr) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "remote is null");
        return static_cast<int32_t>(PasteboardError::REMOTE_EXCEPTION);
    }
    auto responseStub = PasteboardGetterResponseStub::GetInstance();
    uint64_t sessionId = responseStub->CreateSession(Remote(), expectedTokenId_);
    if (!request.WriteUint64(sessionId) || !request.WriteRemoteObject(responseStub->AsObject())) {
        responseStub->RemoveSession(sessionId);
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "write response info failed, recordId:%{public}u", recordId);
        return static_cast<int32_t>(PasteboardError::SERIALIZATION_ERROR);
    }
    MessageParcel reply;
    MessageOption option = { MessageOption::TF_ASYNC };
    int result = Remote()->SendRequest(
        static_cast<int>(PasteboardEntryGetterInterfaceCode::GET_RECORD_VALUE_BY_TYPE_ASYNC), request, reply, option);
    if (result != ERR_OK) {
        responseStub->RemoveSession(sessionId);
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "send request failed, error:%{public}d", result);
        return result;
    }
    std::shared_ptr<GetterResponse> response;
    auto waitStatus = responseStub->WaitForResponse(sessionId, timeoutMs, response);
    responseStub->RemoveSession(sessionId);
    if (waitStatus != GetterWaitStatus::COMPLETED) {
        PASTEBOARD_HILOGW(PASTEBOARD_MODULE_SERVICE, "wait response failed, recordId:%{public}u", recordId);
        return static_cast<int32_t>(PasteboardError::TIMEOUT_ERROR);
    }
    if (response->result != static_cast<int32_t>(PasteboardError::E_OK)) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "get record value failed, ret:%{public}d", response->result);
        return response->result;
    }
    PasteDataEntry entryValue;
    if (!entryValue.Decode(response->tlv)) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "unmarshall entry value failed");
        return static_cast<int32_t>(PasteboardError::DESERIALIZATION_ERROR);
    }
    value = entryValue;
    value.rawDataSize_ = static_cast<int64_t>(response->tlv.size());
    return static_cast<int32_t>(PasteboardError::E_OK);
}
} // namespace MiscServices
} // namespace OHOS
