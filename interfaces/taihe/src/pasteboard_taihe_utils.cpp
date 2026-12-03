/*
 * Copyright (c) 2025-2026 Huawei Device Co., Ltd.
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

#include "pasteboard_taihe_utils.h"
#include "ani_common_want.h"
#include "pixel_map_taihe_ani.h"
#include "pasteboard_client.h"
#include "pasteboard_hilog.h"
#include "pasteboard_js_err.h"
#include "pasteboard_taihe_virtual_file.h"
#include "taihe/runtime.hpp"
#include "uri.h"

namespace OHOS {
namespace MiscServices {

bool ArrayBufferStrategy::CheckValueType(const pasteboardTaihe::ValueType &value)
{
    if (value.holds_arrayBuffer()) {
        return true;
    }
    taihe::set_business_error(static_cast<int>(JSErrorCode::INVALID_PARAMETERS),
        "Parameter error. The type of value must be arraybuffer.");
    return false;
}

void ArrayBufferStrategy::AddRecord(
    const std::string &mimeType, const pasteboardTaihe::ValueType &value, std::shared_ptr<PasteData> pasteData)
{
    if (!value.holds_arrayBuffer()) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "arraybuffer not find");
        return;
    }
    taihe::array<uint8_t> arrayBuffer = value.get_arrayBuffer_ref();
    std::vector<uint8_t> valueVec(arrayBuffer.begin(), arrayBuffer.end());
    pasteData->AddKvRecord(mimeType, valueVec);
}

void ArrayBufferStrategy::CreateData(
    const std::string &mimeType, const pasteboardTaihe::ValueType &value, std::shared_ptr<PasteData> &pasteData)
{
    if (!value.holds_arrayBuffer()) {
        pasteData = nullptr;
        return;
    }
    std::vector<uint8_t> valueVec;
    taihe::array<uint8_t> arrayBuffer = value.get_arrayBuffer_ref();
    valueVec = std::vector<uint8_t>(arrayBuffer.begin(), arrayBuffer.end());
    pasteData = OHOS::MiscServices::PasteboardClient::GetInstance()->CreateKvData(mimeType, valueVec);
}

std::shared_ptr<PasteDataRecord> ArrayBufferStrategy::CreateRecord(
    const std::string &mimeType, const pasteboardTaihe::ValueType &value)
{
    if (!value.holds_arrayBuffer()) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "ArrayBuffer not find");
        return nullptr;
    }
    taihe::array<uint8_t> arrayBuffer = value.get_arrayBuffer_ref();
    std::vector<uint8_t> valueVec(arrayBuffer.begin(), arrayBuffer.end());
    auto record = PasteboardClient::GetInstance()->CreateKvRecord(mimeType, valueVec);
    if (record == nullptr) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Create ArrayBuffer record failed");
    }
    return record;
}

void ArrayBufferStrategy::AddEntry(
    const std::string &mimeType, const pasteboardTaihe::ValueType &value, std::shared_ptr<PasteDataRecord> record)
{
    auto utdType = CommonUtils::Convert2UtdId(OHOS::UDMF::UD_BUTT, mimeType);
    record->AddEntry(utdType, std::make_shared<PasteDataEntry>(utdType, ConvertFromValueType(mimeType, value)));
}

pasteboardTaihe::ValueType ArrayBufferStrategy::ConvertToValueType(
    const std::string &mimeType, std::shared_ptr<PasteDataEntry> entry)
{
    taihe::array<uint8_t> buffer(0);
    if (entry == nullptr) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "entry is nullptr");
        return pasteboardTaihe::ValueType::make_arrayBuffer(buffer);
    }
    std::shared_ptr<MineCustomData> customData = entry->ConvertToCustomData();
    if (customData == nullptr) {
        return pasteboardTaihe::ValueType::make_arrayBuffer(buffer);
    }
    std::map<std::string, std::vector<uint8_t>> dataMap = customData->GetItemData();
    auto item = dataMap.find(mimeType);
    if (item == dataMap.end()) {
        return pasteboardTaihe::ValueType::make_arrayBuffer(buffer);
    }
    std::vector<uint8_t> dataArray = item->second;
    buffer = taihe::array<uint8_t>(dataArray);
    return pasteboardTaihe::ValueType::make_arrayBuffer(buffer);
}

EntryValue ArrayBufferStrategy::ConvertFromValueType(
    const std::string &mimeType, const pasteboardTaihe::ValueType &value)
{
    auto entryValue = std::make_shared<EntryValue>();
    if (!value.holds_arrayBuffer()) {
        return std::monostate {};
    }
    taihe::array<uint8_t> arrayBuffer = value.get_arrayBuffer_ref();
    std::vector<uint8_t> valueVec = std::vector<uint8_t>(arrayBuffer.begin(), arrayBuffer.end());
    return valueVec;
}

bool PixelMapStrategy::CheckValueType(const pasteboardTaihe::ValueType &value)
{
    if (value.holds_pixelMapOrWant()) {
        uintptr_t ptr = value.get_pixelMapOrWant_ref();
        ani_object obj = reinterpret_cast<ani_object>(ptr);
        if (obj != nullptr &&
            OHOS::Media::PixelMapTaiheAni::GetNativePixelMap(taihe::get_env(), obj) != nullptr) {
            return true;
        }
    }
    taihe::set_business_error(static_cast<int>(JSErrorCode::INVALID_PARAMETERS),
        "Parameter error. The type of value must be pixelMap.");
    return false;
}

void PixelMapStrategy::AddRecord(
    const std::string &mimeType, const pasteboardTaihe::ValueType &value, std::shared_ptr<PasteData> pasteData)
{
    if (!value.holds_pixelMapOrWant()) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "PixelMap not find");
        pasteData->AddPixelMapRecord(nullptr);
        return;
    }
    uintptr_t ptr = value.get_pixelMapOrWant_ref();
    ani_object obj = reinterpret_cast<ani_object>(ptr);
    auto pixelMap = OHOS::Media::PixelMapTaiheAni::GetNativePixelMap(taihe::get_env(), obj);
    if (pixelMap == nullptr) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Get pixelMap failed");
    }
    pasteData->AddPixelMapRecord(pixelMap);
}

void PixelMapStrategy::CreateData(
    const std::string &mimeType, const pasteboardTaihe::ValueType &value, std::shared_ptr<PasteData> &pasteData)
{
    if (!value.holds_pixelMapOrWant()) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "PixelMap not find");
        pasteData = nullptr;
        return;
    }
    uintptr_t pixelMapPtr = value.get_pixelMapOrWant_ref();
    ani_object pixelMapObj = reinterpret_cast<ani_object>(pixelMapPtr);
    std::shared_ptr<Media::PixelMap> pixelMap =
        OHOS::Media::PixelMapTaiheAni::GetNativePixelMap(taihe::get_env(), pixelMapObj);
    if (pixelMap == nullptr) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Get pixelMap failed");
        pasteData = nullptr;
        return;
    }
    pasteData = PasteboardClient::GetInstance()->CreatePixelMapData(pixelMap);
}

std::shared_ptr<PasteDataRecord> PixelMapStrategy::CreateRecord(
    const std::string &mimeType, const pasteboardTaihe::ValueType &value)
{
    if (!value.holds_pixelMapOrWant()) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "PixelMap not find");
        return nullptr;
    }
    uintptr_t ptr = value.get_pixelMapOrWant_ref();
    ani_object obj = reinterpret_cast<ani_object>(ptr);
    if (obj == nullptr) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "PixelMap ani object is nullptr");
        return nullptr;
    }
    auto pixelMap = OHOS::Media::PixelMapTaiheAni::GetNativePixelMap(taihe::get_env(), obj);
    if (pixelMap == nullptr) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Get native PixelMap failed");
        return nullptr;
    }
    auto record = PasteboardClient::GetInstance()->CreatePixelMapRecord(pixelMap);
    if (record == nullptr) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Create PixelMap record failed");
    }
    return record;
}

void PixelMapStrategy::AddEntry(
    const std::string &mimeType, const pasteboardTaihe::ValueType &value, std::shared_ptr<PasteDataRecord> record)
{
    auto utdType = CommonUtils::Convert2UtdId(OHOS::UDMF::UD_BUTT, mimeType);
    record->AddEntry(utdType, std::make_shared<PasteDataEntry>(utdType, ConvertFromValueType(mimeType, value)));
}

pasteboardTaihe::ValueType PixelMapStrategy::ConvertToValueType(
    const std::string &mimeType, std::shared_ptr<PasteDataEntry> entry)
{
    uintptr_t pixelMapPtr = 0;
    if (entry == nullptr) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "entry is nullptr");
        return pasteboardTaihe::ValueType::make_pixelMapOrWant(pixelMapPtr);
    }
    std::shared_ptr<Media::PixelMap> pixelMap = entry->ConvertToPixelMap();
    if (pixelMap == nullptr) {
        taihe::set_business_error(
            static_cast<int>(JSErrorCode::INVALID_PARAMETERS), "Parameter error. pixelMap get failed");
        return pasteboardTaihe::ValueType::make_pixelMapOrWant(pixelMapPtr);
    }
    ani_object pixelMapObj = OHOS::Media::PixelMapTaiheAni::CreateEtsPixelMap(taihe::get_env(), pixelMap);
    pixelMapPtr = reinterpret_cast<uintptr_t>(pixelMapObj);
    return pasteboardTaihe::ValueType::make_pixelMapOrWant(pixelMapPtr);
}

EntryValue PixelMapStrategy::ConvertFromValueType(const std::string &mimeType, const pasteboardTaihe::ValueType &value)
{
    if (!value.holds_pixelMapOrWant()) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "PixelMap not find");
        return std::monostate {};
    }
    uintptr_t pixelMapPtr = value.get_pixelMapOrWant_ref();
    ani_object pixelMapObj = reinterpret_cast<ani_object>(pixelMapPtr);
    std::shared_ptr<Media::PixelMap> pixelMap =
        OHOS::Media::PixelMapTaiheAni::GetNativePixelMap(taihe::get_env(), pixelMapObj);
    if (pixelMap == nullptr) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Get pixelMap failed");
    }
    return pixelMap;
}

bool WantStrategy::CheckValueType(const pasteboardTaihe::ValueType &value)
{
    if (value.holds_pixelMapOrWant()) {
        uintptr_t ptr = value.get_pixelMapOrWant_ref();
        ani_object obj = reinterpret_cast<ani_object>(ptr);
        OHOS::AAFwk::Want want;
        if (obj != nullptr && OHOS::AppExecFwk::UnwrapWant(taihe::get_env(), obj, want)) {
            return true;
        }
    }
    taihe::set_business_error(static_cast<int>(JSErrorCode::INVALID_PARAMETERS),
        "Parameter error. The type of value must be Want.");
    return false;
}

void WantStrategy::AddRecord(
    const std::string &mimeType, const pasteboardTaihe::ValueType &value, std::shared_ptr<PasteData> pasteData)
{
    uintptr_t ptr = 0;
    ani_object obj = nullptr;
    if (value.holds_pixelMapOrWant()) {
        ptr = value.get_pixelMapOrWant_ref();
        obj = reinterpret_cast<ani_object>(ptr);
    }
    OHOS::AAFwk::Want want;
    OHOS::AppExecFwk::UnwrapWant(taihe::get_env(), obj, want);
    pasteData->AddWantRecord(std::make_shared<OHOS::AAFwk::Want>(want));
}

void WantStrategy::CreateData(
    const std::string &mimeType, const pasteboardTaihe::ValueType &value, std::shared_ptr<PasteData> &pasteData)
{
    if (!value.holds_pixelMapOrWant()) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Want not find");
        pasteData = nullptr;
        return;
    }
    uintptr_t wantPtr = value.get_pixelMapOrWant_ref();
    ani_object wantObj = reinterpret_cast<ani_object>(wantPtr);
    OHOS::AAFwk::Want want;
    bool ret = OHOS::AppExecFwk::UnwrapWant(taihe::get_env(), wantObj, want);
    if (!ret) {
        taihe::set_business_error(
            static_cast<int>(JSErrorCode::INVALID_PARAMETERS), "Parameter error. want get failed");
        pasteData = nullptr;
        return;
    }
    pasteData = PasteboardClient::GetInstance()->CreateWantData(std::make_shared<OHOS::AAFwk::Want>(want));
}

std::shared_ptr<PasteDataRecord> WantStrategy::CreateRecord(
    const std::string &mimeType, const pasteboardTaihe::ValueType &value)
{
    if (!value.holds_pixelMapOrWant()) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Want not find");
        return nullptr;
    }
    uintptr_t ptr = value.get_pixelMapOrWant_ref();
    ani_object obj = reinterpret_cast<ani_object>(ptr);
    if (obj == nullptr) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Want ani object is nullptr");
        return nullptr;
    }
    OHOS::AAFwk::Want want;
    OHOS::AppExecFwk::UnwrapWant(taihe::get_env(), obj, want);
    auto record = PasteboardClient::GetInstance()->CreateWantRecord(std::make_shared<OHOS::AAFwk::Want>(want));
    if (record == nullptr) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Create Want record failed");
    }
    return record;
}

void WantStrategy::AddEntry(
    const std::string &mimeType, const pasteboardTaihe::ValueType &value, std::shared_ptr<PasteDataRecord> record)
{
    auto utdType = CommonUtils::Convert2UtdId(OHOS::UDMF::UD_BUTT, mimeType);
    record->AddEntry(utdType, std::make_shared<PasteDataEntry>(utdType, ConvertFromValueType(mimeType, value)));
}

pasteboardTaihe::ValueType WantStrategy::ConvertToValueType(
    const std::string &mimeType, std::shared_ptr<PasteDataEntry> entry)
{
    uintptr_t wantPtr = 0;
    if (entry == nullptr) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "entry is nullptr");
        return pasteboardTaihe::ValueType::make_pixelMapOrWant(wantPtr);
    }
    std::shared_ptr<AAFwk::Want> want = entry->ConvertToWant();
    if (want == nullptr) {
        taihe::set_business_error(
            static_cast<int>(JSErrorCode::INVALID_PARAMETERS), "Parameter error. want get failed");
        return pasteboardTaihe::ValueType::make_pixelMapOrWant(wantPtr);
    }
    ani_object wantObj = OHOS::AppExecFwk::WrapWant(taihe::get_env(), *want);
    wantPtr = reinterpret_cast<uintptr_t>(wantObj);
    return pasteboardTaihe::ValueType::make_pixelMapOrWant(wantPtr);
}

EntryValue WantStrategy::ConvertFromValueType(const std::string &mimeType, const pasteboardTaihe::ValueType &value)
{
    if (!value.holds_pixelMapOrWant()) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Want not find");
        return std::monostate {};
    }
    uintptr_t wantRef = value.get_pixelMapOrWant_ref();
    ani_object wantObj = reinterpret_cast<ani_object>(wantRef);
    OHOS::AAFwk::Want want;
    bool ret = OHOS::AppExecFwk::UnwrapWant(taihe::get_env(), wantObj, want);
    if (!ret) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Unwrap want failed");
    }
    auto wantPtr = std::make_shared<OHOS::AAFwk::Want>(want);
    return wantPtr;
}

bool HtmlStrategy::CheckValueType(const pasteboardTaihe::ValueType &value)
{
    if (value.holds_string()) {
        return true;
    }
    taihe::set_business_error(static_cast<int>(JSErrorCode::INVALID_PARAMETERS),
        "Parameter error. The type of value must be string.");
    return false;
}

void HtmlStrategy::AddRecord(
    const std::string &mimeType, const pasteboardTaihe::ValueType &value, std::shared_ptr<PasteData> pasteData)
{
    if (!value.holds_string()) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "html not find");
        return;
    }
    std::string html(value.get_string_ref());
    pasteData->AddHtmlRecord(html);
}

void HtmlStrategy::CreateData(
    const std::string &mimeType, const pasteboardTaihe::ValueType &value, std::shared_ptr<PasteData> &pasteData)
{
    if (!value.holds_string()) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "html not find");
        pasteData = nullptr;
        return;
    }
    std::string html(value.get_string_ref());
    pasteData = PasteboardClient::GetInstance()->CreateHtmlData(html);
}

std::shared_ptr<PasteDataRecord> HtmlStrategy::CreateRecord(
    const std::string &mimeType, const pasteboardTaihe::ValueType &value)
{
    if (!value.holds_string()) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "html not find");
        return nullptr;
    }
    std::string htmlText(value.get_string_ref());
    auto record = PasteboardClient::GetInstance()->CreateHtmlTextRecord(htmlText);
    if (record == nullptr) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Create HtmlText record failed");
    }
    return record;
}

void HtmlStrategy::AddEntry(
    const std::string &mimeType, const pasteboardTaihe::ValueType &value, std::shared_ptr<PasteDataRecord> record)
{
    auto utdType = CommonUtils::Convert2UtdId(OHOS::UDMF::UD_BUTT, mimeType);
    record->AddEntry(utdType, std::make_shared<PasteDataEntry>(utdType, ConvertFromValueType(mimeType, value)));
}

pasteboardTaihe::ValueType HtmlStrategy::ConvertToValueType(
    const std::string &mimeType, std::shared_ptr<PasteDataEntry> entry)
{
    if (entry == nullptr) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "entry is nullptr");
        return pasteboardTaihe::ValueType::make_string("");
    }
    std::shared_ptr<std::string> str = entry->ConvertToHtml();
    if (str == nullptr) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "html not find");
        return pasteboardTaihe::ValueType::make_string("");
    }
    return pasteboardTaihe::ValueType::make_string(*str);
}

EntryValue HtmlStrategy::ConvertFromValueType(const std::string &mimeType, const pasteboardTaihe::ValueType &value)
{
    if (!value.holds_string()) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "html not find");
        return std::monostate {};
    }
    std::string html(value.get_string_ref());
    return html;
}

bool TextStrategy::CheckValueType(const pasteboardTaihe::ValueType &value)
{
    if (value.holds_string()) {
        return true;
    }
    taihe::set_business_error(static_cast<int>(JSErrorCode::INVALID_PARAMETERS),
        "Parameter error. The type of value must be string.");
    return false;
}

void TextStrategy::AddRecord(
    const std::string &mimeType, const pasteboardTaihe::ValueType &value, std::shared_ptr<PasteData> pasteData)
{
    if (!value.holds_string()) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "text not find");
        return;
    }
    std::string text(value.get_string_ref());
    pasteData->AddTextRecord(text);
}

void TextStrategy::CreateData(
    const std::string &mimeType, const pasteboardTaihe::ValueType &value, std::shared_ptr<PasteData> &pasteData)
{
    if (!value.holds_string()) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "text not find");
        pasteData = nullptr;
        return;
    }
    std::string text(value.get_string_ref());
    pasteData = PasteboardClient::GetInstance()->CreatePlainTextData(text);
}

std::shared_ptr<PasteDataRecord> TextStrategy::CreateRecord(
    const std::string &mimeType, const pasteboardTaihe::ValueType &value)
{
    if (!value.holds_string()) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "text not find");
        return nullptr;
    }
    std::string plainText(value.get_string_ref());
    auto record = PasteboardClient::GetInstance()->CreatePlainTextRecord(plainText);
    if (record == nullptr) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Create PlainText record failed");
    }
    return record;
}

void TextStrategy::AddEntry(
    const std::string &mimeType, const pasteboardTaihe::ValueType &value, std::shared_ptr<PasteDataRecord> record)
{
    auto utdType = CommonUtils::Convert2UtdId(OHOS::UDMF::UD_BUTT, mimeType);
    record->AddEntry(utdType, std::make_shared<PasteDataEntry>(utdType, ConvertFromValueType(mimeType, value)));
}

pasteboardTaihe::ValueType TextStrategy::ConvertToValueType(
    const std::string &mimeType, std::shared_ptr<PasteDataEntry> entry)
{
    if (entry == nullptr) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "entry is nullptr");
        return pasteboardTaihe::ValueType::make_string("");
    }
    std::shared_ptr<std::string> str = entry->ConvertToPlainText();
    if (str == nullptr) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "text not find");
        return pasteboardTaihe::ValueType::make_string("");
    }
    return pasteboardTaihe::ValueType::make_string(*str);
}

EntryValue TextStrategy::ConvertFromValueType(const std::string &mimeType, const pasteboardTaihe::ValueType &value)
{
    if (!value.holds_string()) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "text not find");
        return std::monostate {};
    }
    std::string text(value.get_string_ref());
    return text;
}

static std::shared_ptr<PasteDataRecord> MakeVirtualFileRecord(const std::string &mimeType,
    const std::shared_ptr<PasteDataEntry> &entry, const OHOS::sptr<IPasteboardFuseGetter> &fuseGetter)
{
    PasteDataRecord::Builder builder(mimeType);
    auto record = builder.Build();
    if (record == nullptr) {
        return nullptr;
    }
    record->AddEntry(VIRTUAL_FILE_UTD, entry);
    record->SetFuseGetter(fuseGetter);
    return record;
}

static std::shared_ptr<PasteDataRecord> MakeVirtualFileRecordFromValue(
    const std::string &mimeType, const pasteboardTaihe::ValueType &value)
{
    std::shared_ptr<PasteDataEntry> vfEntry;
    OHOS::sptr<IPasteboardFuseGetter> vfGetter;
    if (!BuildVirtualFileEntry(mimeType, value.get_virtualFile_ref(), vfEntry, vfGetter)) {
        return nullptr;
    }
    return MakeVirtualFileRecord(mimeType, vfEntry, vfGetter);
}

bool UriStrategy::CheckValueType(const pasteboardTaihe::ValueType &value)
{
    if (value.holds_string() || value.holds_virtualFile()) {
        return true;
    }
    taihe::set_business_error(static_cast<int>(JSErrorCode::INVALID_PARAMETERS),
        "Parameter error. The type of value must be string or VirtualFileInfo.");
    return false;
}

void UriStrategy::AddRecord(
    const std::string &mimeType, const pasteboardTaihe::ValueType &value, std::shared_ptr<PasteData> pasteData)
{
    if (value.holds_virtualFile()) {
        auto record = MakeVirtualFileRecordFromValue(mimeType, value);
        if (record == nullptr) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Create virtual file record failed");
            return;
        }
        pasteData->AddRecord(record);
        return;
    }
    if (!value.holds_string()) {
        return;
    }
    std::string uriStr(value.get_string_ref());
    pasteData->AddUriRecord(OHOS::Uri(uriStr));
}

void UriStrategy::CreateData(
    const std::string &mimeType, const pasteboardTaihe::ValueType &value, std::shared_ptr<PasteData> &pasteData)
{
    if (value.holds_virtualFile()) {
        auto record = MakeVirtualFileRecordFromValue(mimeType, value);
        if (record == nullptr) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Create virtual file record failed");
            pasteData = nullptr;
            return;
        }
        auto vfPasteData = std::make_shared<PasteData>();
        vfPasteData->AddRecord(record);
        pasteData = vfPasteData;
        return;
    }
    if (!value.holds_string()) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "uri not find");
        pasteData = nullptr;
        return;
    }
    std::string uriStr(value.get_string_ref());
    pasteData = PasteboardClient::GetInstance()->CreateUriData(OHOS::Uri(uriStr));
}

std::shared_ptr<PasteDataRecord> UriStrategy::CreateRecord(
    const std::string &mimeType, const pasteboardTaihe::ValueType &value)
{
    if (value.holds_virtualFile()) {
        return MakeVirtualFileRecordFromValue(mimeType, value);
    }
    if (!value.holds_string()) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "uri not find");
        return nullptr;
    }
    std::string uriText(value.get_string_ref());
    auto record = PasteboardClient::GetInstance()->CreateUriRecord(OHOS::Uri(uriText));
    if (record == nullptr) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Create Uri record failed");
    }
    return record;
}

void UriStrategy::AddEntry(
    const std::string &mimeType, const pasteboardTaihe::ValueType &value, std::shared_ptr<PasteDataRecord> record)
{
    if (value.holds_virtualFile()) {
        std::shared_ptr<PasteDataEntry> vfEntry;
        OHOS::sptr<IPasteboardFuseGetter> vfGetter;
        if (BuildVirtualFileEntry(mimeType, value.get_virtualFile_ref(), vfEntry, vfGetter)) {
            record->AddEntry(VIRTUAL_FILE_UTD, vfEntry);
            record->SetFuseGetter(vfGetter);
        }
        return;
    }
    auto utdType = CommonUtils::Convert2UtdId(OHOS::UDMF::UD_BUTT, mimeType);
    record->AddEntry(utdType, std::make_shared<PasteDataEntry>(utdType, ConvertFromValueType(mimeType, value)));
}

pasteboardTaihe::ValueType UriStrategy::ConvertToValueType(
    const std::string &mimeType, std::shared_ptr<PasteDataEntry> entry)
{
    if (entry == nullptr) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "entry is nullptr");
        return pasteboardTaihe::ValueType::make_string("");
    }
    std::shared_ptr<Uri> uri = entry->ConvertToUri();
    if (uri == nullptr) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "uri not find");
        return pasteboardTaihe::ValueType::make_string("");
    }
    std::string uriStr = uri->ToString();
    return pasteboardTaihe::ValueType::make_string(uriStr);
}

EntryValue UriStrategy::ConvertFromValueType(const std::string &mimeType, const pasteboardTaihe::ValueType &value)
{
    if (!value.holds_string()) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "uri not find");
        return std::monostate {};
    }
    std::string uriStr(value.get_string_ref());
    return uriStr;
}

// Creates the strategy for the mimeTypes handled after the virtualFile/arrayBuffer
// fast paths: pixelmap/want accept their value directly, the text strategies only
// string-holding values.
static std::unique_ptr<ValueTypeStrategy> CreateRecordStrategyByMime(
    const pasteboardTaihe::ValueType &value, const std::string &mimeType)
{
    if (mimeType == MIMETYPE_PIXELMAP) {
        return std::make_unique<PixelMapStrategy>();
    }
    if (mimeType == MIMETYPE_TEXT_WANT) {
        return std::make_unique<WantStrategy>();
    }
    if (!value.holds_string()) {
        return nullptr;
    }
    if (mimeType == MIMETYPE_TEXT_HTML) {
        return std::make_unique<HtmlStrategy>();
    }
    if (mimeType == MIMETYPE_TEXT_PLAIN) {
        return std::make_unique<TextStrategy>();
    }
    if (mimeType == MIMETYPE_TEXT_URI) {
        return std::make_unique<UriStrategy>();
    }
    return nullptr;
}

std::unique_ptr<ValueTypeStrategy> StrategyFactory::CreateStrategyForRecord(
    const pasteboardTaihe::ValueType &value, const std::string &mimeType)
{
    if (mimeType == "") {
        return nullptr;
    }
    if (value.holds_virtualFile() && mimeType == MIMETYPE_TEXT_URI) {
        return std::make_unique<UriStrategy>();
    }
    if (value.holds_arrayBuffer()) {
        return std::make_unique<ArrayBufferStrategy>();
    }
    return CreateRecordStrategyByMime(value, mimeType);
}

std::unique_ptr<ValueTypeStrategy> StrategyFactory::CreateStrategyForData(const std::string &mimeType)
{
    if (mimeType == "") {
        return nullptr;
    }
    if (mimeType == MIMETYPE_PIXELMAP) {
        return std::make_unique<PixelMapStrategy>();
    }
    if (mimeType == MIMETYPE_TEXT_WANT) {
        return std::make_unique<WantStrategy>();
    }
    if (mimeType == MIMETYPE_TEXT_HTML) {
        return std::make_unique<HtmlStrategy>();
    }
    if (mimeType == MIMETYPE_TEXT_PLAIN) {
        return std::make_unique<TextStrategy>();
    }
    if (mimeType == MIMETYPE_TEXT_URI) {
        return std::make_unique<UriStrategy>();
    }
    return std::make_unique<ArrayBufferStrategy>();
}

std::unique_ptr<ValueTypeStrategy> StrategyFactory::CreateStrategyForEntry(const std::string &mimeType)
{
    if (mimeType == MIMETYPE_TEXT_URI) {
        return std::make_unique<UriStrategy>();
    }
    if (mimeType == MIMETYPE_TEXT_PLAIN) {
        return std::make_unique<TextStrategy>();
    }
    if (mimeType == MIMETYPE_TEXT_HTML) {
        return std::make_unique<HtmlStrategy>();
    }
    if (mimeType == MIMETYPE_PIXELMAP) {
        return std::make_unique<PixelMapStrategy>();
    }
    if (mimeType == MIMETYPE_TEXT_WANT) {
        return std::make_unique<WantStrategy>();
    }
    return std::make_unique<ArrayBufferStrategy>();
}

ShareOption ShareOptionAdapter::FromTaihe(pasteboardTaihe::ShareOption value)
{
    switch (value.get_key()) {
        case pasteboardTaihe::ShareOption::key_t::INAPP:
            return ShareOption::InApp;
        default:
            return ShareOption::LocalDevice;
    }
}

pasteboardTaihe::ShareOption ShareOptionAdapter::ToTaihe(ShareOption value)
{
    switch (value) {
        case ShareOption::InApp:
            return pasteboardTaihe::ShareOption::key_t::INAPP;
        default:
            return pasteboardTaihe::ShareOption::key_t::LOCALDEVICE;
    }
}

MiscServices::Pattern PatternAdapter::FromTaihe(pasteboardTaihe::Pattern value)
{
    switch (value.get_key()) {
        case pasteboardTaihe::Pattern::key_t::URL:
            return MiscServices::Pattern::URL;
        case pasteboardTaihe::Pattern::key_t::NUMBER:
            return MiscServices::Pattern::NUMBER;
        case pasteboardTaihe::Pattern::key_t::EMAIL_ADDRESS:
            return MiscServices::Pattern::EMAIL_ADDRESS;
        case pasteboardTaihe::Pattern::key_t::HTTP_URL:
            return MiscServices::Pattern::HTTP_URL;
        case pasteboardTaihe::Pattern::key_t::FLIGHT_NUMBER:
            return MiscServices::Pattern::FLIGHT_NUMBER;
        default:
            return MiscServices::Pattern::COUNT;
    }
}

pasteboardTaihe::Pattern PatternAdapter::ToTaihe(MiscServices::Pattern value)
{
    switch (value) {
        case MiscServices::Pattern::URL:
            return pasteboardTaihe::Pattern::key_t::URL;
        case MiscServices::Pattern::NUMBER:
            return pasteboardTaihe::Pattern::key_t::NUMBER;
        case MiscServices::Pattern::EMAIL_ADDRESS:
            return pasteboardTaihe::Pattern::key_t::EMAIL_ADDRESS;
        case MiscServices::Pattern::HTTP_URL:
            return pasteboardTaihe::Pattern::key_t::HTTP_URL;
        case MiscServices::Pattern::FLIGHT_NUMBER:
            return pasteboardTaihe::Pattern::key_t::FLIGHT_NUMBER;
        default:
            return pasteboardTaihe::Pattern::key_t::COUNT;
    }
}

ProgressIndicator ProgressIndicatorAdapter::FromTaihe(pasteboardTaihe::ProgressIndicator value)
{
    switch (value.get_key()) {
        case pasteboardTaihe::ProgressIndicator::key_t::NONE:
            return ProgressIndicator::NONE_PROGRESS_INDICATOR;
        default:
            return ProgressIndicator::DEFAULT_PROGRESS_INDICATOR;
    }
}

pasteboardTaihe::ProgressIndicator ProgressIndicatorAdapter::ToTaihe(ProgressIndicator value)
{
    switch (value) {
        case ProgressIndicator::NONE_PROGRESS_INDICATOR:
            return pasteboardTaihe::ProgressIndicator::key_t::NONE;
        default:
            return pasteboardTaihe::ProgressIndicator::key_t::DEFAULT;
    }
}

FileConflictOption FileConflictOptionAdapter::FromTaihe(pasteboardTaihe::FileConflictOptions value)
{
    switch (value.get_key()) {
        case pasteboardTaihe::FileConflictOptions::key_t::OVERWRITE:
            return FileConflictOption::FILE_OVERWRITE;
        case pasteboardTaihe::FileConflictOptions::key_t::SKIP:
            return FileConflictOption::FILE_SKIP;
        default:
            return FileConflictOption::FILE_RENAME;
    }
}

pasteboardTaihe::FileConflictOptions FileConflictOptionAdapter::ToTaihe(FileConflictOption value)
{
    switch (value) {
        case FileConflictOption::FILE_OVERWRITE:
            return pasteboardTaihe::FileConflictOptions::key_t::OVERWRITE;
        case FileConflictOption::FILE_SKIP:
            return pasteboardTaihe::FileConflictOptions::key_t::SKIP;
        default:
            return pasteboardTaihe::FileConflictOptions::key_t::RENAME;
    }
}
} // namespace MiscServices
} // namespace OHOS