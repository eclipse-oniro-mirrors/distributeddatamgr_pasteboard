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
#include "pasteboard_delay_getter_stub.h"

#include "ipc_skeleton.h"
#include "ipasteboard_getter_response.h"
#include "message_parcel_warp.h"
#include "pasteboard_error.h"
#include "pasteboard_hilog.h"

namespace OHOS {
namespace MiscServices {
const PasteboardDelayGetterStub::Handler PasteboardDelayGetterStub::HANDLERS[TRANS_BUTT] = {
    &PasteboardDelayGetterStub::OnGetPasteData,
    &PasteboardDelayGetterStub::OnGetUnifiedData,
    &PasteboardDelayGetterStub::OnGetPasteDataAsync,
};

int PasteboardDelayGetterStub::OnRemoteRequest(
    uint32_t code, MessageParcel &data, MessageParcel &reply, MessageOption &option)
{
    PASTEBOARD_HILOGI(
        PASTEBOARD_MODULE_SERVICE, "code:%{public}u, callingPid:%{public}d", code, IPCSkeleton::GetCallingPid());
    std::u16string localDescriptor = PasteboardDelayGetterStub::GetDescriptor();
    std::u16string remoteDescriptor = data.ReadInterfaceToken();
    if (remoteDescriptor != localDescriptor) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "remote descriptor is not equal to local descriptor");
        return -1;
    }
    if (TRANS_HEAD > code || code >= TRANS_BUTT || HANDLERS[code] == nullptr) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "not support code:%{public}u, max:%{public}d", code, TRANS_BUTT);
        return -1;
    }
    return (this->*HANDLERS[code])(data, reply);
}

int32_t PasteboardDelayGetterStub::OnGetPasteData(MessageParcel &data, MessageParcel &reply)
{
    std::string dataType = data.ReadString();
    PasteData pasteData;
    GetPasteData(dataType, pasteData);
    std::vector<uint8_t> pasteDataTlv(0);
    bool ret = pasteData.Encode(pasteDataTlv);
    if (!ret) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "fail encode paste data");
        return ERR_INVALID_VALUE;
    }
    if (!reply.WriteInt64(pasteDataTlv.size())) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "fail write data size");
        return ERR_INVALID_VALUE;
    }
    MessageParcelWarp messageReply;
    size_t tlvSize = pasteDataTlv.size();
    if (!messageReply.WriteRawData(reply, pasteDataTlv.data(), tlvSize)) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "fail write raw data size:%{public}zu", tlvSize);
        return ERR_INVALID_VALUE;
    }
    return ERR_OK;
}

int32_t PasteboardDelayGetterStub::OnGetPasteDataAsync(MessageParcel &data, MessageParcel &reply)
{
    std::string dataType = data.ReadString();
    uint64_t sessionId = data.ReadUint64();
    sptr<IRemoteObject> responseRemote = data.ReadRemoteObject();
    if (responseRemote == nullptr) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "response remote is null");
        return ERR_INVALID_VALUE;
    }
    PasteData pasteData;
    GetPasteData(dataType, pasteData);
    std::vector<uint8_t> pasteDataTlv;
    int32_t result = pasteData.Encode(pasteDataTlv)
        ? static_cast<int32_t>(PasteboardError::E_OK)
        : static_cast<int32_t>(PasteboardError::SERIALIZATION_ERROR);
    int32_t sendResult = SendGetterResponse(responseRemote, sessionId, result, pasteDataTlv);
    if (sendResult != ERR_OK) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "send response failed, ret:%{public}d", sendResult);
    }
    return ERR_OK;
}

int32_t PasteboardDelayGetterStub::OnGetUnifiedData(MessageParcel &data, MessageParcel &reply)
{
    return ERR_OK;
}
} // namespace MiscServices
} // namespace OHOS