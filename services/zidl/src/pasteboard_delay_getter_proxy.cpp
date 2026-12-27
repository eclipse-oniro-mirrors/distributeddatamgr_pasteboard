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

#include "pasteboard_delay_getter_proxy.h"

#include "message_parcel_warp.h"
#include "pasteboard_error.h"
#include "pasteboard_getter_response_stub.h"
#include "pasteboard_hilog.h"

namespace OHOS {
namespace MiscServices {
PasteboardDelayGetterProxy::PasteboardDelayGetterProxy(const sptr<IRemoteObject> &object)
    : IRemoteProxy<IPasteboardDelayGetter>(object)
{
}

void PasteboardDelayGetterProxy::SetExpectedTokenId(uint32_t tokenId)
{
    expectedTokenId_ = tokenId;
}

void PasteboardDelayGetterProxy::GetPasteData(const std::string &type, PasteData &data)
{
    if (Remote() == nullptr) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "remote is null");
        return;
    }
    MessageParcel request;
    if (!request.WriteInterfaceToken(GetDescriptor())) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "write descriptor failed");
        return;
    }
    if (!request.WriteString(type)) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "write type failed");
        return;
    }
    auto responseStub = PasteboardGetterResponseStub::GetInstance();
    uint64_t sessionId = responseStub->CreateSession(Remote(), expectedTokenId_);
    if (!request.WriteUint64(sessionId) || !request.WriteRemoteObject(responseStub->AsObject())) {
        responseStub->RemoveSession(sessionId);
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "write response info failed, type:%{public}s", type.c_str());
        return;
    }
    MessageParcel reply;
    MessageOption option = { MessageOption::TF_ASYNC };
    int result = Remote()->SendRequest(TransId::TRANS_GET_PASTE_DATA_ASYNC, request, reply, option);
    if (result != ERR_OK) {
        responseStub->RemoveSession(sessionId);
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "send request fail, error:%{public}d", result);
        return;
    }
    std::shared_ptr<GetterResponse> response;
    auto waitStatus = responseStub->WaitForResponse(sessionId, 0, response);
    responseStub->RemoveSession(sessionId);
    if (waitStatus != GetterWaitStatus::COMPLETED) {
        PASTEBOARD_HILOGW(PASTEBOARD_MODULE_SERVICE, "wait response failed, type:%{public}s", type.c_str());
        return;
    }
    if (response->result != static_cast<int32_t>(PasteboardError::E_OK)) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "get paste data failed, result:%{public}d", response->result);
        return;
    }
    PasteData pasteData;
    if (!pasteData.Decode(response->tlv)) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_CLIENT, "fail to decode paste data");
        return;
    }
    pasteData.ClearRemoteTrustFlags();
    data = pasteData;
    data.rawDataSize_ = static_cast<int64_t>(response->tlv.size());
}

void PasteboardDelayGetterProxy::GetUnifiedData(const std::string &type, UDMF::UnifiedData &data) {}
} // namespace MiscServices
} // namespace OHOS