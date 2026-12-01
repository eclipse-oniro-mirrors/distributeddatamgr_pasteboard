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

#include "ohos.pasteboard.pasteboard.impl.hpp"
#include "ohos.pasteboard.pasteboard.proj.hpp"
#include "stdexcept"
#include "taihe/runtime.hpp"
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <memory>
#include <mutex>
#include <thread>

#include "ani_common_utils.h"
#include "ani_common_want.h"
#include "common/block_object.h"
#include "concurrency_helpers.h"
#include "ffrt_inner.h"
#include "interop_js/arkts_esvalue.h"
#include "interop_js/arkts_interop_js_api.h"
#include "napi/native_api.h"
#include "pasteboard_client.h"
#include "pasteboard_virtual_entry.h"
#include "common/pasteboard_common_utils.h"
#include "pasteboard_error.h"
#include "pasteboard_hilog.h"
#include "pasteboard_js_err.h"
#include "pasteboard_progress_signal.h"
#include "pasteboard_taihe_utils.h"
#include "pasteboard_taihe_observer.h"
#include "pastedata_napi.h"
#include "pastedata_record_napi.h"
#include "pixel_map_taihe_ani.h"
#include "udmf_ani_converter_utils.h"
#include "uri.h"

using namespace OHOS::MiscServices;
using EntryValueMap = std::map<std::string, std::shared_ptr<EntryValue>>;
using ObserverList = std::vector<std::pair<::taihe::callback_view<void()>, OHOS::sptr<PasteboardTaiheObserver>>>;
using CreatePasteDataFn = napi_value (*)(napi_env, std::shared_ptr<PasteData>);
using CreateRecordFn = napi_value (*)(napi_env, std::shared_ptr<PasteDataRecord>);

template<typename CreateFn, typename T>
static uintptr_t MakeNapiInstance(const std::shared_ptr<T> &nativeValue, const char *symbolName)
{
    napi_env jsenv;
    if (!arkts_napi_scope_open(taihe::get_env(), &jsenv)) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "arkts_napi_scope_open failed");
        return 0;
    }
    auto handle = dlopen("libpasteboard_napi.z.so", RTLD_NOW);
    if (handle == nullptr) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "dlopen failed");
        arkts_napi_scope_close_n(jsenv, 0, nullptr, nullptr);
        return 0;
    }
    auto createFn = reinterpret_cast<CreateFn>(dlsym(handle, symbolName));
    if (createFn == nullptr) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "dlsym get func failed, %{public}s", dlerror());
        arkts_napi_scope_close_n(jsenv, 0, nullptr, nullptr);
        dlclose(handle);
        return 0;
    }
    napi_value instance = createFn(jsenv, nativeValue);
    dlclose(handle);
    if (instance == nullptr) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "%{public}s failed", symbolName);
        arkts_napi_scope_close_n(jsenv, 0, nullptr, nullptr);
        return 0;
    }
    uintptr_t result = 0;
    arkts_napi_scope_close_n(jsenv, 1, &instance, reinterpret_cast<ani_ref *>(&result));
    return result;
}
namespace PasteboardTaihe = ohos::pasteboard::pasteboard;
constexpr int32_t MIMETYPE_MAX_SIZE = 1024;
constexpr int32_t PROGRESS_MAX_PERCENT = 100;

namespace {
constexpr uint32_t SYNC_TIMEOUT = 3500;
constexpr const char *VIRTUAL_FILE_UTD = "general.virtual-file";
constexpr const char *VIRTUAL_FILE_MIMETYPE = "text/uri";
constexpr int TAIHE_CALLBACK_TIMEOUT_S = 5;
constexpr char PASTEBOARD_TAIHE_NAMESPACE[] = "@ohos.pasteboard.pasteboard";

static bool BuildVirtualFileEntry(const std::string &mimeType, uintptr_t vfiHandle,
    std::shared_ptr<PasteDataEntry> &entry, OHOS::sptr<IPasteboardFuseGetter> &fuseGetter);
class PasteDataRecordImpl {
public:
    PasteDataRecordImpl()
    {
        this->record_ = std::make_shared<PasteDataRecord>();
    }

    explicit PasteDataRecordImpl(std::shared_ptr<PasteDataRecord> record)
    {
        this->record_ = record;
    }

    taihe::string GetHtmlText()
    {
        if (this->record_ == nullptr) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Get object failed");
            return taihe::string("");
        }
        std::shared_ptr<std::string> htmlText = this->record_->GetHtmlText();
        if (htmlText == nullptr) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "record get htmlText get nullptr");
            return taihe::string("");
        }
        return taihe::string(*htmlText);
    }

    uintptr_t GetWant()
    {
        uintptr_t wantPtr = 0;
        if (this->record_ == nullptr) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Get object failed");
            return wantPtr;
        }
        std::shared_ptr<OHOS::AAFwk::Want> want = this->record_->GetWant();
        if (want == nullptr) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "record get want get nullptr");
            return wantPtr;
        }
        ani_object wantObj = OHOS::AppExecFwk::WrapWant(taihe::get_env(), *want);
        if (wantObj == nullptr) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "record get want wrap want failed");
            return wantPtr;
        }
        wantPtr = reinterpret_cast<uintptr_t>(wantObj);
        return wantPtr;
    }

    taihe::string GetMimeType()
    {
        std::string mimeType = "";
        if (this->record_ != nullptr) {
            mimeType = this->record_->GetMimeType();
        }
        return taihe::string(mimeType);
    }

    taihe::string GetPlainText()
    {
        std::shared_ptr<std::string> plainText = nullptr;
        if (this->record_ != nullptr) {
            plainText = this->record_->GetPlainText();
        }
        if (plainText == nullptr) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "record get plainText get nullptr");
            return taihe::string("");
        }
        return taihe::string(*plainText);
    }

    taihe::string GetUri()
    {
        std::string uriStr = "";
        std::shared_ptr<OHOS::Uri> uri = nullptr;
        if (this->record_ != nullptr) {
            uri = this->record_->GetUri();
        }
        if (uri != nullptr) {
            uriStr = uri->ToString();
        }
        return taihe::string(uriStr);
    }

    uintptr_t GetPixelMap()
    {
        uintptr_t pixelMapPtr = 0;
        if (this->record_ != nullptr) {
            std::shared_ptr<OHOS::Media::PixelMap> pixelMap = this->record_->GetPixelMap();
            ani_object pixelMapObj = OHOS::Media::PixelMapTaiheAni::CreateEtsPixelMap(taihe::get_env(), pixelMap);
            pixelMapPtr = reinterpret_cast<uintptr_t>(pixelMapObj);
        }
        return pixelMapPtr;
    }

    taihe::map<taihe::string, taihe::array<uint8_t>> GetData()
    {
        taihe::map<taihe::string, taihe::array<uint8_t>> result;
        if (this->record_ == nullptr) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Get object failed");
            return result;
        }
        auto customData = this->record_->GetCustomData();
        if (customData == nullptr) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Get custom data is nullptr");
            return result;
        }
        auto data = customData->GetItemData();
        for (auto &itData : data) {
            result.emplace(taihe::string(itData.first), taihe::array<uint8_t>(itData.second));
        }
        return result;
    }

    taihe::string ToPlainText()
    {
        if (this->record_ == nullptr) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Get object failed");
            return taihe::string("");
        }
        taihe::string text(this->record_->ConvertToText());
        return text;
    }

    void AddEntry(taihe::string_view type, ohos::pasteboard::pasteboard::ValueType const& value)
    {
        if (this->record_ == nullptr) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Get object failed");
            return;
        }
        std::string mimeType(type);
        if (mimeType == "") {
            taihe::set_business_error(static_cast<int>(JSErrorCode::INVALID_PARAMETERS),
                "Parameter error. the first param should be object or string.");
            return;
        }
        if (mimeType.size() > MIMETYPE_MAX_SIZE) {
            taihe::set_business_error(static_cast<int>(JSErrorCode::INVALID_PARAMETERS),
                "Parameter error. The length of mimeType cannot be greater than 1024 bytes.");
            return;
        }
        if (mimeType == VIRTUAL_FILE_MIMETYPE && value.holds_virtualFile()) {
            std::shared_ptr<PasteDataEntry> vfEntry;
            OHOS::sptr<IPasteboardFuseGetter> vfGetter;
            if (BuildVirtualFileEntry(mimeType, value.get_virtualFile_ref(), vfEntry, vfGetter)) {
                this->record_->AddEntry(VIRTUAL_FILE_UTD, vfEntry);
                this->record_->SetFuseGetter(vfGetter);
            }
            return;
        }
        auto strategy = StrategyFactory::CreateStrategyForEntry(mimeType);
        if (strategy == nullptr) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Create strategy for entry failed");
            return;
        }
        auto utdType = CommonUtils::Convert2UtdId(OHOS::UDMF::UD_BUTT, mimeType);
        auto entry = std::make_shared<PasteDataEntry>(utdType, strategy->ConvertFromValueType(mimeType, value));
        this->record_->AddEntry(utdType, entry);
    }

    taihe::array<taihe::string> GetValidTypes(taihe::array_view<taihe::string> types)
    {
        std::vector<taihe::string> vctValidTypes;
        if (this->record_ == nullptr) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Get object failed");
            return taihe::array<taihe::string>(vctValidTypes);
        }
        std::vector<std::string> validTypes;
        for (const auto &type : types) {
            validTypes.push_back(std::string(type));
        }
        auto result = this->record_->GetValidMimeTypes(validTypes);
        for (const auto &validType : result) {
            vctValidTypes.push_back(taihe::string(validType));
        }
        return taihe::array<taihe::string>(vctValidTypes);
    }

    PasteboardTaihe::ValueType GetRecordValueByType(taihe::string_view type)
    {
        if (this->record_ == nullptr) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Get record failed");
            return PasteboardTaihe::ValueType::make_string("");
        }
        std::string mimeType(type);
        if (mimeType.empty()) {
            taihe::set_business_error(
                static_cast<int>(JSErrorCode::INVALID_PARAMETERS), "Parameter error. mimeType cannot be empty.");
            return PasteboardTaihe::ValueType::make_string("");
        }
        std::shared_ptr<PasteDataEntry> entry = this->record_->GetEntryByMimeType(mimeType);
        if (entry == nullptr) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "failed to find dataEntry");
            return PasteboardTaihe::ValueType::make_string("");
        }
        auto strategy = StrategyFactory::CreateStrategyForEntry(mimeType);
        if (strategy == nullptr) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Create strategy failed");
            return PasteboardTaihe::ValueType::make_string("");
        }
        return strategy->ConvertToValueType(mimeType, entry);
    }

    int64_t GetRecordImpl()
    {
        return reinterpret_cast<int64_t>(this);
    }

    void SetRecord(std::shared_ptr<PasteDataRecord> record)
    {
        this->record_ = record;
    }

    std::shared_ptr<PasteDataRecord> GetRecord()
    {
        return this->record_;
    }

private:
    std::shared_ptr<PasteDataRecord> record_;
};

class PasteDataImpl {
public:
    PasteDataImpl()
    {
        this->pasteData_ = std::make_shared<PasteData>();
    }

    explicit PasteDataImpl(std::shared_ptr<PasteData> pasteData)
    {
        this->pasteData_ = pasteData;
    }

    void AddRecord(PasteboardTaihe::weak::PasteDataRecord record)
    {
        PasteDataRecordImpl *implPtr = reinterpret_cast<PasteDataRecordImpl *>(record->GetRecordImpl());
        if (implPtr == nullptr) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Get impl failed");
            return;
        }
        std::shared_ptr<PasteDataRecord> pasteDataRecord = implPtr->GetRecord();
        if (this->pasteData_ == nullptr) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Get pasteData failed");
            return;
        }
        this->pasteData_->AddRecord(pasteDataRecord);
        implPtr = nullptr;
    }

    void CreateAndAddRecord(taihe::string_view mimeType, const PasteboardTaihe::ValueType &value)
    {
        std::string mimeTypeStr = std::string(mimeType);
        if (mimeTypeStr.empty()) {
            taihe::set_business_error(
                static_cast<int>(JSErrorCode::INVALID_PARAMETERS), "Parameter error. mimeType cannot be empty.");
            return;
        }
        if (mimeTypeStr.size() > MIMETYPE_MAX_SIZE) {
            taihe::set_business_error(static_cast<int>(JSErrorCode::INVALID_PARAMETERS),
                "Parameter error. The length of mimeType cannot be greater than 1024 bytes.");
            return;
        }
        auto strategy = StrategyFactory::CreateStrategyForRecord(value, mimeTypeStr);
        if (strategy == nullptr) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Create strategy failed");
            return;
        }
        strategy->AddRecord(mimeTypeStr, value, this->pasteData_);
    }

    taihe::array<taihe::string> GetMimeTypes()
    {
        if (this->pasteData_ == nullptr) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Get pasteData failed");
            return taihe::array<taihe::string>(nullptr, 0);
        }
        std::vector<std::string> mimeTypesVec = this->pasteData_->GetMimeTypes();
        if (mimeTypesVec.empty()) {
            return taihe::array<taihe::string>(nullptr, 0);
        }
        std::vector<taihe::string> mimeTypes;
        for (const auto &mimeType : mimeTypesVec) {
            mimeTypes.push_back(taihe::string(mimeType));
        }
        taihe::array<taihe::string> mimeTypeArr(mimeTypes);
        return mimeTypeArr;
    }

    taihe::string GetPrimaryHtml()
    {
        if (this->pasteData_ == nullptr) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Get pasteData failed");
            return taihe::string("");
        }
        std::shared_ptr<std::string> htmlPtr = this->pasteData_->GetPrimaryHtml();
        if (htmlPtr == nullptr) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Get GetPrimaryHtml failed");
            return taihe::string("");
        }
        taihe::string result(*htmlPtr);
        return result;
    }

    uintptr_t GetPrimaryWant()
    {
        if (this->pasteData_ == nullptr) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Get pasteData failed");
            return 0;
        }
        std::shared_ptr<OHOS::AAFwk::Want> want = this->pasteData_->GetPrimaryWant();
        if (want == nullptr) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Get GetPrimaryWant want failed");
            return 0;
        }
        ani_object wantObj = OHOS::AppExecFwk::WrapWant(taihe::get_env(), *want);
        uintptr_t wantPtr = reinterpret_cast<uintptr_t>(wantObj);
        return wantPtr;
    }

    taihe::string GetPrimaryMimeType()
    {
        if (this->pasteData_ == nullptr) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Get pasteData failed");
            return taihe::string("");
        }
        std::shared_ptr<std::string> mimeTypePtr = this->pasteData_->GetPrimaryMimeType();
        if (mimeTypePtr == nullptr) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Get GetPrimaryMimeType failed");
            return taihe::string("");
        }
        taihe::string result(*mimeTypePtr);
        return result;
    }

    taihe::string GetPrimaryText()
    {
        if (this->pasteData_ == nullptr) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Get pasteData failed");
            return taihe::string("");
        }
        std::shared_ptr<std::string> textPtr = this->pasteData_->GetPrimaryText();
        if (textPtr == nullptr) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Get GetPrimaryText failed");
            return taihe::string("");
        }
        taihe::string result(*textPtr);
        return result;
    }

    taihe::string GetPrimaryUri()
    {
        if (this->pasteData_ == nullptr) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Get pasteData failed");
            return taihe::string("");
        }
        std::shared_ptr<OHOS::Uri> uriPtr = this->pasteData_->GetPrimaryUri();
        if (uriPtr == nullptr) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Get GetPrimaryUri failed");
            return taihe::string("");
        }
        taihe::string result(uriPtr->ToString());
        return result;
    }

    uintptr_t GetPrimaryPixelMap()
    {
        uintptr_t pixelMapPtr = 0;
        if (this->pasteData_ == nullptr) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Get pasteData failed");
            return pixelMapPtr;
        }
        auto pixelMap = this->pasteData_->GetPrimaryPixelMap();
        if (pixelMap == nullptr) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Get GetPrimaryPixelMap failed");
            return pixelMapPtr;
        }
        auto pixelMapObj = OHOS::Media::PixelMapTaiheAni::CreateEtsPixelMap(taihe::get_env(), pixelMap);
        if (pixelMapObj == nullptr) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Create ets pixelmap failed");
            return pixelMapPtr;
        }
        pixelMapPtr = reinterpret_cast<uintptr_t>(pixelMapObj);
        return pixelMapPtr;
    }

    PasteboardTaihe::PasteDataProperty GetProperty()
    {
        if (this->pasteData_ == nullptr) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Get pasteData failed");
            this->pasteData_ = std::make_shared<PasteData>();
        }
        PasteDataProperty dataProperty = this->pasteData_->GetProperty();
        auto additionsRef = OHOS::AppExecFwk::WrapWantParams(taihe::get_env(), dataProperty.additions);
        std::vector<taihe::string> vctMimeTypes;
        for (const auto &mimeType : dataProperty.mimeTypes) {
            vctMimeTypes.push_back(taihe::string(mimeType));
        }
        PasteboardTaihe::ShareOption shareOption = ShareOptionAdapter::ToTaihe(dataProperty.shareOption);
        PasteboardTaihe::PasteDataProperty property = {
            .additions = reinterpret_cast<uintptr_t>(additionsRef),
            .mimeTypes = taihe::array<taihe::string>(vctMimeTypes),
            .localOnly = dataProperty.localOnly,
            .shareOption = shareOption,
            .timestamp = dataProperty.timestamp,
            .tag = taihe::string(dataProperty.tag)
        };
        return property;
    }

    void SetProperty(const PasteboardTaihe::PasteDataProperty &property)
    {
        if (this->pasteData_ == nullptr) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Get pasteData failed");
            return;
        }
        OHOS::AAFwk::WantParams additions;
        auto object = reinterpret_cast<ani_object>(property.additions);
        if (!OHOS::AppExecFwk::UnwrapWantParams(taihe::get_env(), object, additions)) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Unwrap want params failed");
            return;
        }
        PasteDataProperty dataProperty;
        dataProperty.additions = additions;
        std::vector<std::string> vctMimeTypes;
        for (const auto &mimeType : property.mimeTypes) {
            vctMimeTypes.push_back(std::string(mimeType));
        }
        dataProperty.mimeTypes = vctMimeTypes;
        ShareOption shareOption = ShareOptionAdapter::FromTaihe(property.shareOption);
        dataProperty.shareOption = shareOption;
        dataProperty.localOnly = property.localOnly;
        dataProperty.timestamp = property.timestamp;
        dataProperty.tag = std::string(property.tag);
        this->pasteData_->SetProperty(dataProperty);
    }

    PasteboardTaihe::PasteDataRecord GetRecord(int32_t index)
    {
        PasteboardTaihe::PasteDataRecord record =
            taihe::make_holder<PasteDataRecordImpl, PasteboardTaihe::PasteDataRecord>();
        PasteDataRecordImpl *recordImpl = reinterpret_cast<PasteDataRecordImpl *>(record->GetRecordImpl());
        if (recordImpl == nullptr) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Get impl failed");
            return record;
        }
        if (index < 0 || index >= this->GetRecordCount()) {
            taihe::set_business_error(static_cast<int>(JSErrorCode::OUT_OF_RANGE), "index out of range.");
            return record;
        }
        if (this->pasteData_ == nullptr) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Get pasteData failed");
            return record;
        }
        std::shared_ptr<PasteDataRecord> dataRecord = this->pasteData_->GetRecordAt(index);
        if (dataRecord == nullptr) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "invalid parameter record");
            return record;
        }
        
        recordImpl->SetRecord(dataRecord);
        recordImpl = nullptr;
        return record;
    }

    int32_t GetRecordCount()
    {
        if (this->pasteData_ == nullptr) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Get pasteData failed");
            this->pasteData_ = std::make_shared<PasteData>();
        }
        return static_cast<int32_t>(this->pasteData_->GetRecordCount());
    }

    taihe::string GetTag()
    {
        if (this->pasteData_ == nullptr) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Get pasteData failed");
            return taihe::string("");
        }
        return taihe::string(this->pasteData_->GetTag());
    }

    bool HasType(::taihe::string_view mimeType)
    {
        if (this->pasteData_ == nullptr) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Get pasteData failed");
            return false;
        }
        return this->pasteData_->HasMimeType(std::string(mimeType));
    }

    void RemoveRecord(int32_t index)
    {
        if (this->pasteData_ == nullptr) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Get pasteData failed");
            return;
        }
        if (index >= GetRecordCount()) {
            taihe::set_business_error(static_cast<int>(JSErrorCode::OUT_OF_RANGE), "index out of range.");
            return;
        }
        this->pasteData_->RemoveRecordAt(index);
    }

    void ReplaceRecord(int32_t index, ::ohos::pasteboard::pasteboard::weak::PasteDataRecord record)
    {
        if (this->pasteData_ == nullptr) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Get pasteData failed");
            return;
        }
        PasteDataRecordImpl *implPtr = reinterpret_cast<PasteDataRecordImpl *>(record->GetRecordImpl());
        if (implPtr == nullptr) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Get record impl is nullptr");
            return;
        }
        std::shared_ptr<PasteDataRecord> pasteDataRecord = implPtr->GetRecord();
        if (pasteDataRecord == nullptr) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Get record is nullptr");
        }
        this->pasteData_->ReplaceRecordAt(index, pasteDataRecord);
        implPtr = nullptr;
    }

    void PasteStart()
    {
        if (this->pasteData_ == nullptr) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Get pasteData failed");
            return;
        }
        std::string pasteId = this->pasteData_->GetPasteId();
        PasteboardClient::GetInstance()->PasteStart(pasteId);
    }

    void PasteComplete()
    {
        if (this->pasteData_ == nullptr) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Get pasteData failed");
            return;
        }
        std::string deviceId = this->pasteData_->GetDeviceId();
        std::string pasteId = this->pasteData_->GetPasteId();
        PasteboardClient::GetInstance()->PasteComplete(deviceId, pasteId);
    }

    int64_t GetPasteDataImpl()
    {
        return reinterpret_cast<int64_t>(this);
    }

    void SetPasteData(std::shared_ptr<PasteData> pasteData)
    {
        this->pasteData_ = pasteData;
    }

    std::shared_ptr<PasteData> GetPasteData()
    {
        return this->pasteData_;
    }

private:
    std::shared_ptr<PasteData> pasteData_;
};

class ScopedAniEnv final {
public:
    explicit ScopedAniEnv(ani_vm *vm) : vm_(vm)
    {
        if (vm_ == nullptr) {
            return;
        }
        if (vm_->GetEnv(ANI_VERSION_1, &env_) == ANI_OK) {
            return;
        }
        ani_options options{ 0, nullptr };
        attached_ = vm_->AttachCurrentThread(&options, ANI_VERSION_1, &env_) == ANI_OK;
        if (!attached_) {
            env_ = nullptr;
        }
    }

    ~ScopedAniEnv()
    {
        if (attached_ && vm_ != nullptr) {
            vm_->DetachCurrentThread();
        }
    }

    ani_env *Get() const
    {
        return env_;
    }

private:
    ani_vm *vm_ = nullptr;
    ani_env *env_ = nullptr;
    bool attached_ = false;
};

static bool GetAniProperty(ani_env *env, ani_object object, const char *name, ani_ref &value)
{
    return env->Object_GetPropertyByName_Ref(object, name, &value) == ANI_OK;
}

static bool IsAniNullOrUndefined(ani_env *env, ani_object object)
{
    ani_boolean isNullOrUndefined = ANI_FALSE;
    ani_status status = env->Reference_IsUndefined(object, &isNullOrUndefined);
    if (status != ANI_OK || isNullOrUndefined) {
        return true;
    }
    status = env->Reference_IsNull(object, &isNullOrUndefined);
    if (status != ANI_OK || isNullOrUndefined) {
        return true;
    }
    return false;
}

static bool GetAniStringProperty(ani_env *env, ani_object object, const char *name, std::string &value)
{
    ani_ref property = nullptr;
    if (!GetAniProperty(env, object, name, property)) {
        return false;
    }
    ani_string aniStr = static_cast<ani_string>(property);
    ani_size sz = 0;
    ani_status status = env->String_GetUTF8Size(aniStr, &sz);
    if (status != ANI_OK) {
        return false;
    }
    value.resize(sz + 1, 0);
    status = env->String_GetUTF8(aniStr, value.data(), value.size(), &sz);
    if (status != ANI_OK) {
        return false;
    }
    value.resize(sz);
    return true;
}

static bool GetAniLongProperty(ani_env *env, ani_object object, const char *name, int64_t &value)
{
    return env->Object_GetPropertyByName_Long(object, name, &value) == ANI_OK;
}

// Converts a boxed std.core.Long (the ANI projection of the taihe `long` type) to int64_t.
static bool AniRefToLong(ani_env *env, ani_ref value, int64_t &out)
{
    if (IsAniNullOrUndefined(env, static_cast<ani_object>(value))) {
        return false;
    }
    ani_class longClass = nullptr;
    if (env->FindClass("std.core.Long", &longClass) != ANI_OK) {
        env->ResetError();
        return false;
    }
    ani_method toLongMethod = nullptr;
    if (env->Class_FindMethod(longClass, "toLong", ":l", &toLongMethod) != ANI_OK) {
        env->ResetError();
        return false;
    }
    ani_long longValue = 0;
    if (env->Object_CallMethod_Long(static_cast<ani_object>(value), toLongMethod, &longValue) != ANI_OK) {
        env->ResetError();
        return false;
    }
    out = static_cast<int64_t>(longValue);
    return true;
}

// Reads an i64 property accepting both the boxed Long projection and a plain number slot.
static bool GetAniInt64Property(ani_env *env, ani_object object, const char *name, int64_t &value)
{
    ani_ref property = nullptr;
    if (GetAniProperty(env, object, name, property)) {
        int64_t boxed = 0;
        if (AniRefToLong(env, property, boxed)) {
            value = boxed;
            return true;
        }
    }
    env->ResetError();
    return GetAniLongProperty(env, object, name, value);
}

// Reads the VirtualItemType property accepting the enum item projection, the "file"/"dir"
// string form and the numeric form (aligned with the NAPI layer semantics).
static bool GetAniItemTypeProperty(ani_env *env, ani_object object, int32_t &value)
{
    ani_ref property = nullptr;
    if (!GetAniProperty(env, object, "type", property) ||
        IsAniNullOrUndefined(env, static_cast<ani_object>(property))) {
        return false;
    }
    ani_size enumIndex = 0;
    if (env->EnumItem_GetIndex(static_cast<ani_enum_item>(property), &enumIndex) == ANI_OK) {
        value = static_cast<int32_t>(enumIndex);
        return true;
    }
    env->ResetError();
    ani_size strLen = 0;
    if (env->String_GetUTF8Size(static_cast<ani_string>(property), &strLen) == ANI_OK && strLen <= 8) {
        char typeStr[9] = { 0 };
        if (env->String_GetUTF8(static_cast<ani_string>(property), typeStr, sizeof(typeStr), &strLen) == ANI_OK) {
            if (strcmp(typeStr, "file") == 0) {
                value = 0;
                return true;
            }
            if (strcmp(typeStr, "dir") == 0) {
                value = 1;
                return true;
            }
            return false;
        }
    }
    env->ResetError();
    int64_t numberValue = 0;
    if (GetAniLongProperty(env, object, "type", numberValue) && (numberValue == 0 || numberValue == 1)) {
        value = static_cast<int32_t>(numberValue);
        return true;
    }
    return false;
}

// Reads a Date property as epoch milliseconds, falling back to a plain number slot.
static bool GetAniDateMsProperty(ani_env *env, ani_object object, const char *name, int64_t &value)
{
    ani_ref property = nullptr;
    if (!GetAniProperty(env, object, name, property) ||
        IsAniNullOrUndefined(env, static_cast<ani_object>(property))) {
        return false;
    }
    ani_class dateClass = nullptr;
    if (env->FindClass("std.core.Date", &dateClass) != ANI_OK) {
        env->ResetError();
        return false;
    }
    ani_method getTimeMethod = nullptr;
    if (env->Class_FindMethod(dateClass, "getTime", ":d", &getTimeMethod) != ANI_OK) {
        env->ResetError();
        return false;
    }
    ani_double milliseconds = 0;
    if (env->Object_CallMethod_Double(static_cast<ani_object>(property), getTimeMethod, &milliseconds) != ANI_OK) {
        env->ResetError();
        return GetAniLongProperty(env, object, name, value);
    }
    value = static_cast<int64_t>(milliseconds);
    return true;
}

static bool GetAniUint8Array(ani_env *env, ani_object object, std::vector<uint8_t> &out)
{
    ani_int len = 0;
    ani_int byteOffset = 0;
    ani_arraybuffer buffer = nullptr;
    auto status = env->Object_GetPropertyByName_Int(object, "byteLength", &len);
    if (status != ANI_OK) {
        return false;
    }
    status = env->Object_GetPropertyByName_Int(object, "byteOffset", &byteOffset);
    if (status != ANI_OK) {
        return false;
    }
    status = env->Object_GetPropertyByName_Ref(object, "buffer", reinterpret_cast<ani_ref *>(&buffer));
    if (status != ANI_OK) {
        return false;
    }
    void *data = nullptr;
    ani_size dataLen = 0;
    status = env->ArrayBuffer_GetInfo(buffer, &data, &dataLen);
    if (status != ANI_OK) {
        return false;
    }
    if (len < 0 || byteOffset < 0 || static_cast<ani_size>(byteOffset) > dataLen ||
        static_cast<ani_size>(len) > dataLen - static_cast<ani_size>(byteOffset)) {
        return false;
    }
    if (len > 0) {
        auto *begin = reinterpret_cast<uint8_t *>(data) + byteOffset;
        out = std::vector<uint8_t>(begin, begin + len);
    } else {
        out.clear();
    }
    return true;
}

static bool ParseVirtualFile(ani_env *env, ani_object object, FuseNode &entry)
{
    entry.type = 0;
    if (!GetAniStringProperty(env, object, "id", entry.id) || !IsValidFileId(entry.id)) {
        return false;
    }
    ani_ref sizeRef = nullptr;
    if (GetAniProperty(env, object, "size", sizeRef) &&
        !IsAniNullOrUndefined(env, static_cast<ani_object>(sizeRef))) {
        int64_t sizeValue = 0;
        if (!GetAniInt64Property(env, object, "size", sizeValue)) {
            return false;
        }
        if (sizeValue < 0) {
            return false;
        }
        entry.size = sizeValue;
    }
    return true;
}

static bool ParseVirtualDirectory(ani_env *env, ani_object object, FuseNode &entry,
    uint32_t depth, uint32_t &itemCount);

static bool ParseVirtualItem(ani_env *env, ani_object object, FuseNode &entry,
    uint32_t depth, uint32_t &itemCount)
{
    if (env == nullptr || object == nullptr || depth > MAX_VIRTUAL_FILE_DEPTH ||
        itemCount >= MAX_VIRTUAL_FILE_COUNT) {
        return false;
    }
    ++itemCount;
    if (!GetAniStringProperty(env, object, "name", entry.name) || !IsValidFileName(entry.name)) {
        return false;
    }
    int64_t modifyTime = 0;
    if (GetAniDateMsProperty(env, object, "modifyTime", modifyTime)) {
        entry.modifyTime = modifyTime;
    }
    int32_t typeValue = 0;
    if (GetAniItemTypeProperty(env, object, typeValue)) {
        entry.type = typeValue;
    }
    if (entry.type == 0) {
        return ParseVirtualFile(env, object, entry);
    }
    return entry.type == 1 && ParseVirtualDirectory(env, object, entry, depth, itemCount);
}

static bool ParseVirtualDirectory(ani_env *env, ani_object object, FuseNode &entry,
    uint32_t depth, uint32_t &itemCount)
{
    entry.type = 1;
    ani_ref subItemsRef = nullptr;
    if (!GetAniProperty(env, object, "subItems", subItemsRef) ||
        IsAniNullOrUndefined(env, static_cast<ani_object>(subItemsRef))) {
        return true;
    }
    auto array = static_cast<ani_array>(subItemsRef);
    ani_size length = 0;
    if (env->Array_GetLength(array, &length) != ANI_OK ||
        length > MAX_VIRTUAL_FILE_COUNT - itemCount) {
        return false;
    }
    entry.children.reserve(length);
    for (ani_size index = 0; index < length; ++index) {
        ani_ref item = nullptr;
        FuseNode child;
        if (env->Array_Get(array, index, &item) != ANI_OK ||
            !ParseVirtualItem(env, static_cast<ani_object>(item), child, depth + 1, itemCount)) {
            return false;
        }
        entry.children.emplace_back(std::move(child));
    }
    return true;
}

class PasteboardFuseGetterTaihe final : public PasteboardFuseGetterClient {
public:
    static OHOS::sptr<PasteboardFuseGetterTaihe> Create(ani_env *env, ani_object provider,
        const FuseNode &rootEntry)
    {
        if (env == nullptr || provider == nullptr) {
            return nullptr;
        }
        ani_vm *vm = nullptr;
        ani_ref providerRef = nullptr;
        if (env->GetVM(&vm) != ANI_OK || vm == nullptr ||
            env->GlobalReference_Create(provider, &providerRef) != ANI_OK) {
            return nullptr;
        }
        auto workerId = arkts::concurrency_helpers::GetWorkerId(env);
        if (workerId < 0) {
            env->GlobalReference_Delete(providerRef);
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Get virtual file provider worker id failed");
            return nullptr;
        }
        auto *stub = new (std::nothrow) PasteboardFuseGetterTaihe(vm, providerRef, workerId);
        if (stub == nullptr) {
            env->GlobalReference_Delete(providerRef);
            return nullptr;
        }
        stub->rootEntry_ = rootEntry;
        return stub;
    }

    ~PasteboardFuseGetterTaihe() override
    {
        ScopedAniEnv scopedEnv(vm_);
        ani_env *env = scopedEnv.Get();
        if (env != nullptr && providerRef_ != nullptr) {
            env->GlobalReference_Delete(providerRef_);
        }
    }

    int32_t OnRead(uint32_t recordId, const std::string &id, int64_t offset, int32_t length,
        std::vector<uint8_t> &data) override
    {
        (void)recordId;
        if (!IsValidFileId(id) || offset < 0 || length < 0 || length > MAX_READ_SIZE) {
            return OHOS::ERR_INVALID_VALUE;
        }
        auto request = std::make_shared<Request>();
        request->operation = Operation::READ;
        request->id = id;
        request->offset = offset;
        request->length = length;
        int32_t ret = Invoke(request);
        if (ret == OHOS::ERR_OK) {
            data = std::move(request->bytes);
        }
        return ret;
    }

    static void FillStatFromNode(const FuseNode &node, FuseFileStat &stat)
    {
        stat.id = node.id;
        stat.name = node.name;
        stat.size = node.size;
        stat.modifyTime = node.modifyTime;
        stat.type = node.type;
    }

    int32_t OnStat(uint32_t recordId, const std::string &id, FuseFileStat &stat) override
    {
        (void)recordId;
        const auto *entry = rootEntry_.FindById(id);
        // Use the local tree only when the size is already known; otherwise fall
        // through to the onStat callback so it can return the size at runtime.
        if (entry != nullptr && (entry->IsDir() || entry->size >= 0)) {
            FillStatFromNode(*entry, stat);
            return OHOS::ERR_OK;
        }
        if (!IsValidFileId(id)) {
            return OHOS::ERR_INVALID_VALUE;
        }
        auto request = std::make_shared<Request>();
        request->operation = Operation::STAT;
        request->id = id;
        int32_t ret = Invoke(request);
        if (ret == OHOS::ERR_OK) {
            FillStatFromNode(request->entry, stat);
        }
        return ret;
    }

    int32_t OnCancel(uint32_t recordId, const std::vector<std::string> &idList) override
    {
        (void)recordId;
        if (idList.empty()) {
            return OHOS::ERR_OK;
        }
        if (idList.size() > MAX_VIRTUAL_FILE_COUNT) {
            return OHOS::ERR_INVALID_VALUE;
        }
        for (const auto &id : idList) {
            if (!IsValidFileId(id)) {
                return OHOS::ERR_INVALID_VALUE;
            }
        }
        auto request = std::make_shared<Request>();
        request->operation = Operation::CANCEL;
        request->ids = idList;
        return Invoke(request);
    }

private:
    enum class Operation : uint8_t { STAT, READ, CANCEL };

    struct Request {
        Operation operation{ Operation::READ };
        std::string id;
        int64_t offset{ 0 };
        int32_t length{ 0 };
        std::vector<std::string> ids;
        FuseNode entry;
        std::vector<uint8_t> bytes;
        ani_vm *vm{ nullptr };
        ani_ref providerRef{ nullptr };
        std::mutex mutex;
        std::condition_variable condition;
        bool done{ false };
        int32_t status{ OHOS::ERR_INVALID_VALUE };
    };

    struct RequestContext {
        std::shared_ptr<Request> request;
    };

    PasteboardFuseGetterTaihe(ani_vm *vm, ani_ref providerRef,
        arkts::concurrency_helpers::AniWorkerId workerId)
        : PasteboardFuseGetterClient({}), vm_(vm), providerRef_(providerRef), workerId_(workerId) {}

    struct CallbackFunction {
        ani_ref callback = nullptr;
        ani_function function = nullptr;
    };

    static bool FindCallbackFunction(ani_env *env, ani_ref providerRef, const char *callbackName,
        const char *functionName, CallbackFunction &result)
    {
        ani_namespace nameSpace = nullptr;
        return GetAniProperty(env, static_cast<ani_object>(providerRef), callbackName, result.callback) &&
               !IsAniNullOrUndefined(env, static_cast<ani_object>(result.callback)) &&
               env->FindNamespace(PASTEBOARD_TAIHE_NAMESPACE, &nameSpace) == ANI_OK &&
               env->Namespace_FindFunction(nameSpace, functionName, nullptr, &result.function) == ANI_OK;
    }

    int32_t Invoke(const std::shared_ptr<Request> &request)
    {
        ScopedAniEnv scopedEnv(vm_);
        ani_env *env = scopedEnv.Get();
        if (env == nullptr) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Get ANI environment for virtual file callback failed");
            return OHOS::ERR_INVALID_VALUE;
        }
        ani_ref requestProviderRef = nullptr;
        if (env->GlobalReference_Create(static_cast<ani_object>(providerRef_), &requestProviderRef) != ANI_OK) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Create virtual file provider request reference failed");
            return OHOS::ERR_INVALID_VALUE;
        }
        request->vm = vm_;
        request->providerRef = requestProviderRef;
        auto *holder = new (std::nothrow) RequestContext{ request };
        if (holder == nullptr) {
            env->GlobalReference_Delete(requestProviderRef);
            request->providerRef = nullptr;
            return OHOS::ERR_INVALID_VALUE;
        }

        auto currentWorkerId = arkts::concurrency_helpers::GetWorkerId(env);
        if (currentWorkerId == workerId_) {
            ExecuteCallback(holder);
        } else if (arkts::concurrency_helpers::SendEvent(env, workerId_, ExecuteCallback, holder) !=
                   arkts::concurrency_helpers::WorkStatus::OK) {
            delete holder;
            env->GlobalReference_Delete(requestProviderRef);
            request->providerRef = nullptr;
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Dispatch virtual file callback to ArkTS worker failed");
            return OHOS::ERR_INVALID_VALUE;
        }

        std::unique_lock<std::mutex> lock(request->mutex);
        if (!request->condition.wait_for(lock, std::chrono::seconds(TAIHE_CALLBACK_TIMEOUT_S),
            [&request] { return request->done; })) {
            request->done = true;
            request->status = OHOS::ERR_INVALID_VALUE;
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Virtual file callback timed out, operation=%{public}s",
                GetOperationName(request->operation));
            return OHOS::ERR_INVALID_VALUE;
        }
        return request->status;
    }

    static void ExecuteCallback(void *data)
    {
        std::unique_ptr<RequestContext> holder(static_cast<RequestContext *>(data));
        auto request = holder->request;
        bool expired = false;
        {
            std::lock_guard<std::mutex> lock(request->mutex);
            expired = request->done;
        }
        if (expired) {
            DeleteRequestReference(request);
            return;
        }
        ScopedAniEnv scopedEnv(request->vm);
        ani_env *env = scopedEnv.Get();
        int32_t status = env == nullptr ? OHOS::ERR_INVALID_VALUE : ExecuteRequest(env, request);
        DeleteRequestReference(request);
        Complete(request, status);
    }

    static int32_t ExecuteRequest(ani_env *env, const std::shared_ptr<Request> &request)
    {
        switch (request->operation) {
            case Operation::STAT:
                return ExecuteStat(env, request);
            case Operation::READ:
                return ExecuteRead(env, request);
            case Operation::CANCEL:
                return ExecuteCancel(env, request);
            default:
                return OHOS::ERR_INVALID_VALUE;
        }
    }

    static bool PrepareCallbackWithId(ani_env *env, const std::shared_ptr<Request> &request, const char *propName,
        const char *helperName, const char *opName, CallbackFunction &callbackFunction, ani_string &aniId)
    {
        if (!FindCallbackFunction(env, request->providerRef, propName, helperName, callbackFunction)) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Find virtual file %{public}s callback failed", opName);
            return false;
        }
        ani_status status = env->String_NewUTF8(request->id.data(), request->id.size(), &aniId);
        if (status != ANI_OK) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Create virtual file %{public}s id failed, status=%{public}d",
                opName, static_cast<int>(status));
            return false;
        }
        return true;
    }

    static int32_t ExecuteStat(ani_env *env, const std::shared_ptr<Request> &request)
    {
        CallbackFunction callbackFunction;
        ani_string aniId = nullptr;
        ani_ref result = nullptr;
        if (!PrepareCallbackWithId(env, request, "onStat", "virtualFileOnStatFunc", "stat", callbackFunction, aniId)) {
            return OHOS::ERR_INVALID_VALUE;
        }
        ani_status status = env->Function_Call_Ref(
            callbackFunction.function, &result, callbackFunction.callback, aniId);
        if (status != ANI_OK) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Invoke virtual file stat callback failed, status=%{public}d",
                static_cast<int>(status));
            env->ResetError();
            return OHOS::ERR_INVALID_VALUE;
        }
        uint32_t itemCount = 0;
        if (!ParseVirtualItem(env, static_cast<ani_object>(result), request->entry, 0, itemCount) ||
            !request->entry.IsFile()) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Parse virtual file stat result failed");
            return OHOS::ERR_INVALID_VALUE;
        }
        return OHOS::ERR_OK;
    }

    static int32_t ExecuteRead(ani_env *env, const std::shared_ptr<Request> &request)
    {
        CallbackFunction callbackFunction;
        ani_string aniId = nullptr;
        ani_ref result = nullptr;
        if (!PrepareCallbackWithId(env, request, "onRead", "virtualFileOnReadFunc", "read", callbackFunction, aniId)) {
            return OHOS::ERR_INVALID_VALUE;
        }
        ani_status status = env->Function_Call_Ref(
            callbackFunction.function, &result, callbackFunction.callback, aniId, request->offset, request->length);
        if (status != ANI_OK) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Invoke virtual file read callback failed, status=%{public}d",
                static_cast<int>(status));
            env->ResetError();
            return OHOS::ERR_INVALID_VALUE;
        }
        if (!GetAniUint8Array(env, static_cast<ani_object>(result), request->bytes)) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Parse virtual file read result failed");
            return OHOS::ERR_INVALID_VALUE;
        }
        if (request->bytes.size() > static_cast<size_t>(request->length)) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Virtual file read result exceeds requested length");
            return OHOS::ERR_INVALID_VALUE;
        }
        return OHOS::ERR_OK;
    }

    static int32_t ExecuteCancel(ani_env *env, const std::shared_ptr<Request> &request)
    {
        ani_ref cancelCallback = nullptr;
        if (!GetAniProperty(env, static_cast<ani_object>(request->providerRef), "onCancel", cancelCallback)) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Get virtual file cancel callback failed");
            return OHOS::ERR_INVALID_VALUE;
        }
        if (IsAniNullOrUndefined(env, static_cast<ani_object>(cancelCallback))) {
            return OHOS::ERR_OK;
        }
        CallbackFunction callbackFunction;
        ani_array aniIds = nullptr;
        if (!FindCallbackFunction(env, request->providerRef, "onCancel", "virtualFileOnCancelFunc",
            callbackFunction)) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Find virtual file cancel callback failed");
            return OHOS::ERR_INVALID_VALUE;
        }
        if (!CreateStringArray(env, request->ids, aniIds)) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Create virtual file cancel id array failed");
            return OHOS::ERR_INVALID_VALUE;
        }
        ani_status status = env->Function_Call_Void(callbackFunction.function, callbackFunction.callback, aniIds);
        if (status != ANI_OK) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Invoke virtual file cancel callback failed, status=%{public}d",
                static_cast<int>(status));
            env->ResetError();
            return OHOS::ERR_INVALID_VALUE;
        }
        return OHOS::ERR_OK;
    }

    static void DeleteRequestReference(const std::shared_ptr<Request> &request)
    {
        if (request->providerRef == nullptr) {
            return;
        }
        ScopedAniEnv scopedEnv(request->vm);
        ani_env *env = scopedEnv.Get();
        if (env != nullptr) {
            env->GlobalReference_Delete(request->providerRef);
        }
        request->providerRef = nullptr;
    }

    static void Complete(const std::shared_ptr<Request> &request, int32_t status)
    {
        std::lock_guard<std::mutex> lock(request->mutex);
        if (request->done) {
            return;
        }
        request->status = status;
        request->done = true;
        request->condition.notify_all();
    }

    static const char *GetOperationName(Operation operation)
    {
        switch (operation) {
            case Operation::STAT:
                return "stat";
            case Operation::READ:
                return "read";
            case Operation::CANCEL:
                return "cancel";
            default:
                return "unknown";
        }
    }

    static bool CreateStringArray(ani_env *env, const std::vector<std::string> &ids, ani_array &result)
    {
        ani_ref initialValue = nullptr;
        if (env->GetUndefined(&initialValue) != ANI_OK ||
            env->Array_New(ids.size(), initialValue, &result) != ANI_OK) {
            return false;
        }
        for (ani_size index = 0; index < ids.size(); ++index) {
            ani_string id = nullptr;
            if (env->String_NewUTF8(ids[index].data(), ids[index].size(), &id) != ANI_OK ||
                env->Array_Set(result, index, id) != ANI_OK) {
                return false;
            }
        }
        return true;
    }

    ani_vm *vm_ = nullptr;
    ani_ref providerRef_ = nullptr;
    arkts::concurrency_helpers::AniWorkerId workerId_{ -1 };
    FuseNode rootEntry_;
};

static bool GetProviderProperties(ani_env *env, ani_object provider, ani_ref &itemInfoRef)
{
    if (!GetAniProperty(env, provider, "itemInfo", itemInfoRef) ||
        IsAniNullOrUndefined(env, static_cast<ani_object>(itemInfoRef))) {
        taihe::set_business_error(static_cast<int>(JSErrorCode::INVALID_PARAMETERS),
            "Parameter error: itemInfo is required");
        return false;
    }
    ani_ref onReadRef = nullptr;
    if (!GetAniProperty(env, provider, "onRead", onReadRef) ||
        IsAniNullOrUndefined(env, static_cast<ani_object>(onReadRef))) {
        taihe::set_business_error(static_cast<int>(JSErrorCode::INVALID_PARAMETERS),
            "Parameter error: onRead is required");
        return false;
    }
    return true;
}

static bool BuildVirtualFileEntry(const std::string &mimeType, uintptr_t vfiHandle,
    std::shared_ptr<PasteDataEntry> &entry, OHOS::sptr<IPasteboardFuseGetter> &fuseGetter)
{
    ani_env *env = taihe::get_env();
    auto provider = reinterpret_cast<ani_object>(vfiHandle);
    ani_ref itemInfoRef = nullptr;
    if (!GetProviderProperties(env, provider, itemInfoRef)) {
        return false;
    }
    FuseNode rootEntry;
    uint32_t itemCount = 0;
    if (!ParseVirtualItem(env, static_cast<ani_object>(itemInfoRef), rootEntry, 0, itemCount)) {
        taihe::set_business_error(static_cast<int>(JSErrorCode::INVALID_PARAMETERS),
            "Parameter error: itemInfo is invalid");
        return false;
    }
    // size is optional when onStat is provided (returned at runtime through the callback).
    ani_ref onStatRef = nullptr;
    bool hasOnStat = GetAniProperty(env, provider, "onStat", onStatRef) &&
        !IsAniNullOrUndefined(env, static_cast<ani_object>(onStatRef));
    if (!hasOnStat && !rootEntry.HasValidFileSizes()) {
        taihe::set_business_error(static_cast<int>(JSErrorCode::INVALID_PARAMETERS),
            "Parameter error: fileSize is invalid");
        return false;
    }
    auto fuseGetterPtr = PasteboardFuseGetterTaihe::Create(env, provider, rootEntry);
    if (fuseGetterPtr == nullptr) {
        taihe::set_business_error(static_cast<int>(JSErrorCode::INVALID_PARAMETERS),
            "Parameter error: failed to create fuse getter");
        return false;
    }
    auto obj = std::make_shared<OHOS::UDMF::Object>();
    obj->value_["id"] = rootEntry.id;
    obj->value_["name"] = rootEntry.name;
    obj->value_["size"] = rootEntry.size;
    obj->value_["modifyTime"] = rootEntry.modifyTime;
    obj->value_["type"] = rootEntry.type;
    obj->value_["treeBlob"] = SerializeTree(rootEntry);
    auto newEntry = std::make_shared<PasteDataEntry>();
    newEntry->SetUtdId(VIRTUAL_FILE_UTD);
    newEntry->SetMimeType(mimeType);
    newEntry->SetValue(obj);
    entry = newEntry;
    fuseGetter = fuseGetterPtr;
    return true;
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

static PasteboardTaihe::PasteData CreateVirtualFileData(const std::string &mimeType, uintptr_t vfiHandle)
{
    PasteboardTaihe::PasteData data = taihe::make_holder<PasteDataImpl, PasteboardTaihe::PasteData>();
    PasteDataImpl *dataImpl = reinterpret_cast<PasteDataImpl *>(data->GetPasteDataImpl());
    if (dataImpl == nullptr) {
        return data;
    }
    std::shared_ptr<PasteDataEntry> entry;
    OHOS::sptr<IPasteboardFuseGetter> fuseGetterPtr;
    if (!BuildVirtualFileEntry(mimeType, vfiHandle, entry, fuseGetterPtr)) {
        return data;
    }
    auto record = MakeVirtualFileRecord(mimeType, entry, fuseGetterPtr);
    if (record == nullptr) {
        return data;
    }
    auto pasteData = std::make_shared<PasteData>();
    pasteData->AddRecord(record);
    dataImpl->SetPasteData(pasteData);
    return data;
}

static PasteboardTaihe::PasteDataRecord CreateVirtualFileRecord(const std::string &mimeType, uintptr_t vfiHandle)
{
    std::shared_ptr<PasteDataEntry> entry;
    OHOS::sptr<IPasteboardFuseGetter> fuseGetterPtr;
    if (!BuildVirtualFileEntry(mimeType, vfiHandle, entry, fuseGetterPtr)) {
        return taihe::make_holder<PasteDataRecordImpl, PasteboardTaihe::PasteDataRecord>();
    }
    auto record = MakeVirtualFileRecord(mimeType, entry, fuseGetterPtr);
    if (record == nullptr) {
        return taihe::make_holder<PasteDataRecordImpl, PasteboardTaihe::PasteDataRecord>();
    }
    return taihe::make_holder<PasteDataRecordImpl, PasteboardTaihe::PasteDataRecord>(record);
}

class SystemPasteboardImpl {
public:
    SystemPasteboardImpl() {}

     void OnUpdate(::taihe::callback_view<void()> callback)
    {
        auto it = std::find_if(observers_.begin(), observers_.end(),
            [&callback](std::pair<::taihe::callback_view<void()>, OHOS::sptr<PasteboardTaiheObserver>> item) {
                return callback == item.first;
            });
        if (it != observers_.end()) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Already registered.");
            return;
        }
        auto callbackPtr = std::make_shared<::taihe::callback<void()>>(callback);
        if (callbackPtr == nullptr) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Malloc callback ptr failed.");
            return;
        }
        auto observer = OHOS::sptr<PasteboardTaiheObserver>::MakeSptr(callbackPtr);
        if (observer == nullptr) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Malloc observer ptr failed.");
            return;
        }
        PasteboardClient::GetInstance()->Subscribe(PasteboardObserverType::OBSERVER_LOCAL, observer);
        observers_.push_back(std::make_pair(callback, observer));
    }

    void OffUpdate(::taihe::optional_view<::taihe::callback<void()>> callback)
    {
        PASTEBOARD_HILOGI(PASTEBOARD_MODULE_JS_ANI, "callback declared: %{public}d, size: %{public}zu",
            callback.has_value(), observers_.size());
        if (callback.has_value()) {
            ::taihe::callback_view<void()> func = callback.value();
            auto it = std::find_if(observers_.begin(), observers_.end(),
                [&func](std::pair<::taihe::callback_view<void()>, OHOS::sptr<PasteboardTaiheObserver>> item) {
                    return func == item.first;
                });
            if (it == observers_.end()) {
                PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "callback not found.");
                return;
            }
            PasteboardClient::GetInstance()->Unsubscribe(PasteboardObserverType::OBSERVER_LOCAL, it->second);
            observers_.erase(it);
            return;
        }
        for (const auto& item : observers_) {
            PasteboardClient::GetInstance()->Unsubscribe(PasteboardObserverType::OBSERVER_LOCAL,
                item.second);
        }
        observers_.clear();
        observers_.shrink_to_fit();
    }

    void OnRemoteUpdate(::taihe::callback_view<void()> callback)
    {
        auto it = std::find_if(remoteObservers_.begin(), remoteObservers_.end(),
            [&callback](std::pair<::taihe::callback_view<void()>, OHOS::sptr<PasteboardTaiheObserver>> item) {
                return callback == item.first;
            });
        if (it != remoteObservers_.end()) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Already registered.");
            return;
        }

        auto callbackPtr = std::make_shared<::taihe::callback<void()>>(callback);
        if (callbackPtr == nullptr) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Malloc callback ptr failed.");
            return;
        }
        auto observer = OHOS::sptr<PasteboardTaiheObserver>::MakeSptr(callbackPtr);
        if (observer == nullptr) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Malloc observer ptr failed.");
            return;
        }

        bool ret = PasteboardClient::GetInstance()->Subscribe(PasteboardObserverType::OBSERVER_REMOTE, observer);
        if (!ret) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Subscribe failed.");
        }
        remoteObservers_.push_back(std::make_pair(callback, observer));
    }

    void OffRemoteUpdate(::taihe::optional_view<::taihe::callback<void()>> callback)
    {
        PASTEBOARD_HILOGI(PASTEBOARD_MODULE_JS_ANI, "callback declared: %{public}d, size: %{public}zu",
            callback.has_value(), remoteObservers_.size());
        if (callback.has_value()) {
            ::taihe::callback_view<void()> func = callback.value();
            auto it = std::find_if(remoteObservers_.begin(), remoteObservers_.end(),
                [&func](std::pair<::taihe::callback_view<void()>, OHOS::sptr<PasteboardTaiheObserver>> item) {
                    return func == item.first;
                });
            if (it == remoteObservers_.end()) {
                PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "callback not found.");
                return;
            }
            PasteboardClient::GetInstance()->Unsubscribe(PasteboardObserverType::OBSERVER_REMOTE, it->second);
            remoteObservers_.erase(it);
            return;
        }
        for (const auto& item : remoteObservers_) {
            PasteboardClient::GetInstance()->Unsubscribe(PasteboardObserverType::OBSERVER_REMOTE, item.second);
        }
        remoteObservers_.clear();
        remoteObservers_.shrink_to_fit();
    }

    taihe::string GetDataSource()
    {
        auto block =
            std::make_shared<OHOS::BlockObject<std::shared_ptr<std::pair<int32_t, std::string>>>>(SYNC_TIMEOUT);
        std::thread thread([block]() mutable {
            std::string bundleName;
            int32_t ret = PasteboardClient::GetInstance()->GetDataSource(bundleName);
            auto value = std::make_shared<std::pair<int32_t, std::string>>(ret, bundleName);
            block->SetValue(value);
        });
        PasteBoardCommonUtils::SetThreadTaskName(thread, "TGetDataSource");
        thread.detach();
        auto value = block->GetValue();
        if (value == nullptr) {
            taihe::set_business_error(static_cast<int>(JSErrorCode::REQUEST_TIME_OUT), "Request timed out.");
            return taihe::string("");
        }
        if (value->first != static_cast<int>(PasteboardError::E_OK)) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "GetDataSource, failed, ret = %{public}d", value->first);
            return taihe::string("");
        }
        return taihe::string(value->second);
    }

    bool HasDataType(taihe::string_view mimeType)
    {
        std::string mimeTypeStr = std::string(mimeType);
        auto block = std::make_shared<OHOS::BlockObject<std::shared_ptr<bool>>>(SYNC_TIMEOUT);
        ffrt::submit([block, mimeTypeStr]() mutable {
            PasteBoardCommonUtils::SetTaskName("THasDataType");
            bool ret = PasteboardClient::GetInstance()->HasDataType(mimeTypeStr);
            auto ptr = std::make_shared<bool>(ret);
            block->SetValue(ptr);
            }, {}, {}, ffrt::task_attr().qos(static_cast<int32_t>(ffrt::qos_user_interactive)));
        std::shared_ptr<bool> value = block->GetValue();
        if (value == nullptr) {
            taihe::set_business_error(static_cast<int>(JSErrorCode::REQUEST_TIME_OUT), "Request timed out.");
            return false;
        }
        return *value;
    }

    void ClearDataSync()
    {
        auto block = std::make_shared<OHOS::BlockObject<std::shared_ptr<int>>>(SYNC_TIMEOUT);
        std::thread thread([block]() {
            PasteboardClient::GetInstance()->Clear();
            auto ptr = std::make_shared<int>(0);
            block->SetValue(ptr);
        });
        PasteBoardCommonUtils::SetThreadTaskName(thread, "TClearDataSync");
        thread.detach();
        auto value = block->GetValue();
        if (value == nullptr) {
            taihe::set_business_error(static_cast<int>(JSErrorCode::REQUEST_TIME_OUT), "Request timed out.");
        }
    }

    void ClearDataImpl()
    {
        PasteboardClient::GetInstance()->Clear();
    }

    PasteboardTaihe::PasteData GetDataSync()
    {
        PasteboardTaihe::PasteData pasteDataTH = taihe::make_holder<PasteDataImpl, PasteboardTaihe::PasteData>();
        int64_t implRawPtr = pasteDataTH->GetPasteDataImpl();
        PasteDataImpl *implPtr = reinterpret_cast<PasteDataImpl *>(implRawPtr);
        if (implPtr == nullptr) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Get impl failed");
            return pasteDataTH;
        }
        auto pasteData = std::make_shared<PasteData>();
        auto block = std::make_shared<OHOS::BlockObject<std::shared_ptr<int32_t>>>(SYNC_TIMEOUT);
        std::thread thread([block, pasteData]() {
            int32_t ret = PasteboardClient::GetInstance()->GetPasteData(*pasteData);
            auto ptr = std::make_shared<int32_t>(ret);
            block->SetValue(ptr);
        });
        PasteBoardCommonUtils::SetThreadTaskName(thread, "TGetDataSync");
        thread.detach();
        auto value = block->GetValue();
        if (value == nullptr) {
            taihe::set_business_error(static_cast<int>(JSErrorCode::REQUEST_TIME_OUT), "Request timed out.");
            return pasteDataTH;
        }
        implPtr->SetPasteData(pasteData);
        implPtr = nullptr;
        return pasteDataTH;
    }

    PasteboardTaihe::PasteData GetDataImpl()
    {
        PasteboardTaihe::PasteData pasteDataTH = taihe::make_holder<PasteDataImpl, PasteboardTaihe::PasteData>();
        int64_t implRawPtr = pasteDataTH->GetPasteDataImpl();
        PasteDataImpl *implPtr = reinterpret_cast<PasteDataImpl *>(implRawPtr);
        if (implPtr == nullptr) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Get impl failed");
            return pasteDataTH;
        }
        auto pasteData = std::make_shared<PasteData>();
        int32_t ret = PasteboardClient::GetInstance()->GetPasteData(*pasteData);
        if (ret == static_cast<int32_t>(PasteboardError::TASK_PROCESSING)) {
            taihe::set_business_error(ret, "Another copy or paste operation is in progress.");
            return pasteDataTH;
        }
        implPtr->SetPasteData(pasteData);
        implPtr = nullptr;
        return pasteDataTH;
    }

    bool HasDataSync()
    {
        auto block = std::make_shared<OHOS::BlockObject<std::shared_ptr<bool>>>(SYNC_TIMEOUT);
        std::thread thread([block]() {
            bool ret = PasteboardClient::GetInstance()->HasPasteData();
            auto ptr = std::make_shared<bool>(ret);
            block->SetValue(ptr);
        });
        PasteBoardCommonUtils::SetThreadTaskName(thread, "THasDataSync");
        thread.detach();
        std::shared_ptr<bool> value = block->GetValue();
        if (value == nullptr) {
            taihe::set_business_error(static_cast<int>(JSErrorCode::REQUEST_TIME_OUT), "Request timed out.");
            return false;
        }
        return *value;
    }

    bool HasRemoteData()
    {
        auto block = std::make_shared<OHOS::BlockObject<std::shared_ptr<bool>>>(SYNC_TIMEOUT);
        std::thread thread([block]() {
            bool ret = PasteboardClient::GetInstance()->HasRemoteData();
            auto ptr = std::make_shared<bool>(ret);
            block->SetValue(ptr);
        });
        PasteBoardCommonUtils::SetThreadTaskName(thread, "THasRemoteData");
        thread.detach();
        std::shared_ptr<bool> value = block->GetValue();
        if (value == nullptr) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "HasRemoteData get result failed");
            return false;
        }
        return *value;
    }

    bool HasDataImpl()
    {
        return PasteboardClient::GetInstance()->HasPasteData();
    }

    void SetDataSync(PasteboardTaihe::weak::PasteData data)
    {
        PasteDataImpl *implPtr = reinterpret_cast<PasteDataImpl *>(data->GetPasteDataImpl());
        if (implPtr == nullptr) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Get impl failed");
            return;
        }
        std::shared_ptr<PasteData> pasteData = implPtr->GetPasteData();
        implPtr = nullptr;
        if (pasteData == nullptr) {
            return;
        }
        auto block = std::make_shared<OHOS::BlockObject<std::shared_ptr<int32_t>>>(SYNC_TIMEOUT);
        std::thread thread([block, pasteData]() {
            int32_t ret = PasteboardClient::GetInstance()->SetPasteData(*pasteData);
            auto ptr = std::make_shared<int32_t>(ret);
            block->SetValue(ptr);
        });
        PasteBoardCommonUtils::SetThreadTaskName(thread, "TSetDataSync");
        thread.detach();
        std::shared_ptr<int32_t> value = block->GetValue();
        if (value == nullptr) {
            taihe::set_business_error(static_cast<int>(JSErrorCode::REQUEST_TIME_OUT), "Request timed out.");
        }
    }

    void SetDataImpl(PasteboardTaihe::weak::PasteData data)
    {
        PasteDataImpl *implPtr = reinterpret_cast<PasteDataImpl *>(data->GetPasteDataImpl());
        if (implPtr == nullptr) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Get impl failed");
            return;
        }
        std::shared_ptr<PasteData> pasteData = implPtr->GetPasteData();
        implPtr = nullptr;
        if (pasteData == nullptr) {
            return;
        }
        std::map<uint32_t, std::shared_ptr<OHOS::UDMF::EntryGetter>> entryGetters;
        for (auto record : pasteData->AllRecords()) {
            if (record != nullptr && record->GetEntryGetter() != nullptr) {
                entryGetters.emplace(record->GetRecordId(), record->GetEntryGetter());
            }
        }
        int32_t ret = PasteboardClient::GetInstance()->SetPasteData(*pasteData, nullptr, entryGetters);
        if (ret == static_cast<int>(PasteboardError::TASK_PROCESSING)) {
            taihe::set_business_error(ret, "Another copy or paste operation is in progress.");
        } else if (ret == static_cast<int>(PasteboardError::PROHIBIT_COPY)) {
            taihe::set_business_error(ret, "Replication is prohibited.");
        }
    }

    taihe::array<taihe::string> GetMimeTypesImpl()
    {
        std::vector<std::string> mimeTypesVec = PasteboardClient::GetInstance()->GetMimeTypes();
        std::vector<taihe::string> mimeTypes;
        for (auto mimeType : mimeTypesVec) {
            mimeTypes.push_back(taihe::string(mimeType));
        }
        taihe::array<taihe::string> mimeTypeArr(mimeTypes);
        return mimeTypeArr;
    }

    bool IsRemoteData()
    {
        auto block = std::make_shared<OHOS::BlockObject<std::shared_ptr<bool>>>(SYNC_TIMEOUT);
        std::thread thread([block]() mutable {
            bool ret = PasteboardClient::GetInstance()->IsRemoteData();
            auto ptr = std::make_shared<bool>(ret);
            block->SetValue(ptr);
        });
        PasteBoardCommonUtils::SetThreadTaskName(thread, "TIsRemoteData");
        thread.detach();
        std::shared_ptr<bool> value = block->GetValue();
        if (value == nullptr) {
            taihe::set_business_error(static_cast<int>(JSErrorCode::REQUEST_TIME_OUT), "Request timed out.");
            return false;
        }
        return *value;
    }

    uintptr_t GetUnifiedDataImpl()
    {
        std::shared_ptr<OHOS::UDMF::UnifiedData> unifiedData = std::make_shared<OHOS::UDMF::UnifiedData>();
        auto ret = PasteboardClient::GetInstance()->GetUnifiedData(*unifiedData);
        if (ret == static_cast<int32_t>(PasteboardError::TASK_PROCESSING)) {
            taihe::set_business_error(ret, "Another getData is being processed.");
            return 0;
        }
        auto unifiedDataObj = OHOS::UDMF::AniConverter::WrapUnifiedData(taihe::get_env(), unifiedData);
        if (unifiedDataObj == nullptr) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Wrap UnifiedData failed");
            return 0;
        }
        return reinterpret_cast<uintptr_t>(unifiedDataObj);
    }

    uintptr_t GetUnifiedDataSync()
    {
        std::shared_ptr<OHOS::UDMF::UnifiedData> unifiedData = std::make_shared<OHOS::UDMF::UnifiedData>();
        auto block = std::make_shared<OHOS::BlockObject<std::shared_ptr<int32_t>>>(SYNC_TIMEOUT);
        std::thread thread([block, unifiedData]() {
            auto ret = PasteboardClient::GetInstance()->GetUnifiedData(*unifiedData);
            auto ptr = std::make_shared<int32_t>(ret);
            block->SetValue(ptr);
        });
        PasteBoardCommonUtils::SetThreadTaskName(thread, "TGetUnifiedData");
        thread.detach();
        std::shared_ptr<int32_t> value = block->GetValue();
        if (value == nullptr) {
            taihe::set_business_error(static_cast<int>(JSErrorCode::REQUEST_TIME_OUT), "Request timed out.");
            return 0;
        }
        auto unifiedDataObj = OHOS::UDMF::AniConverter::WrapUnifiedData(taihe::get_env(), unifiedData);
        if (unifiedDataObj == nullptr) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Wrap UnifiedData failed");
            return 0;
        }
        return reinterpret_cast<uintptr_t>(unifiedDataObj);
    }

    void SetUnifiedDataImpl(uintptr_t data)
    {
        auto unifiedDataObj = reinterpret_cast<ani_object>(data);
        if (unifiedDataObj == nullptr) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Input ani_object is nullptr");
            return;
        }
        auto unifiedData = OHOS::UDMF::AniConverter::UnwrapUnifiedData(taihe::get_env(), unifiedDataObj);
        if (unifiedData == nullptr) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Unwrap UnifiedData failed");
            return;
        }
        auto ret = PasteboardClient::GetInstance()->SetUnifiedData(*unifiedData);
        if (ret == static_cast<int>(PasteboardError::PROHIBIT_COPY)) {
            taihe::set_business_error(ret, "The system prohibits copying.");
            return;
        }
        if (ret == static_cast<int>(PasteboardError::TASK_PROCESSING)) {
            taihe::set_business_error(ret, "Another setData is being processed.");
        }
    }

    void SetUnifiedDataSync(uintptr_t data)
    {
        auto unifiedDataObj = reinterpret_cast<ani_object>(data);
        if (unifiedDataObj == nullptr) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Input ani_object is nullptr");
            return;
        }
        auto unifiedData = OHOS::UDMF::AniConverter::UnwrapUnifiedData(taihe::get_env(), unifiedDataObj);
        if (unifiedData == nullptr) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Unwrap UnifiedData failed");
            return;
        }
        auto block = std::make_shared<OHOS::BlockObject<std::shared_ptr<int32_t>>>(SYNC_TIMEOUT);
        std::thread thread([block, unifiedData]() {
            auto ret = PasteboardClient::GetInstance()->SetUnifiedData(*unifiedData);
            auto ptr = std::make_shared<int32_t>(ret);
            block->SetValue(ptr);
        });
        PasteBoardCommonUtils::SetThreadTaskName(thread, "TSetUnifiedData");
        thread.detach();
        std::shared_ptr<int32_t> value = block->GetValue();
        if (value == nullptr) {
            taihe::set_business_error(static_cast<int>(JSErrorCode::REQUEST_TIME_OUT), "Request timed out.");
            return;
        }
        auto ret = *value;
        if (ret == static_cast<int>(PasteboardError::PROHIBIT_COPY)) {
            taihe::set_business_error(ret, "The system prohibits copying.");
            return;
        }
        if (ret == static_cast<int>(PasteboardError::TASK_PROCESSING)) {
            taihe::set_business_error(ret, "Another setData is being processed.");
        }
    }

    void SetAppShareOptions(ohos::pasteboard::pasteboard::ShareOption shareOptions)
    {
        ShareOption realShareOption = ShareOptionAdapter::FromTaihe(shareOptions);
        auto ret = PasteboardClient::GetInstance()->SetAppShareOptions(realShareOption);
        if (ret == static_cast<int32_t>(PasteboardError::INVALID_PARAM_ERROR)) {
            taihe::set_business_error(static_cast<int>(JSErrorCode::INVALID_PARAMETERS),
                "Parameter error. Parameter verification failed.");
            return;
        }
        if (ret == static_cast<int32_t>(PasteboardError::PERMISSION_VERIFICATION_ERROR)) {
            taihe::set_business_error(static_cast<int>(JSErrorCode::NO_PERMISSION),
                "Permission verification failed. A non-permission application calls a API.");
            return;
        }
        if (ret == static_cast<int32_t>(PasteboardError::INVALID_OPERATION_ERROR)) {
            taihe::set_business_error(static_cast<int>(JSErrorCode::SETTINGS_ALREADY_EXIST),
                "Settings already exist.");
        }
    }

    void RemoveAppShareOptions()
    {
        auto ret = PasteboardClient::GetInstance()->RemoveAppShareOptions();
        if (ret == static_cast<int32_t>(PasteboardError::PERMISSION_VERIFICATION_ERROR)) {
            taihe::set_business_error(static_cast<int>(JSErrorCode::NO_PERMISSION),
                "Permission verification failed. A non-permission application calls a API.");
        }
    }

    taihe::array<ohos::pasteboard::pasteboard::Pattern> DetectPatternsImpl(
        taihe::array_view<ohos::pasteboard::pasteboard::Pattern> patterns)
    {
        std::set<OHOS::MiscServices::Pattern> patternsToCheck;
        for (const auto &pattern : patterns) {
            patternsToCheck.insert(PatternAdapter::FromTaihe(pattern));
        }
        std::vector<ohos::pasteboard::pasteboard::Pattern> vctPatterns;
        auto result = PasteboardClient::GetInstance()->DetectPatterns(patternsToCheck);
        for (const auto &pattern : result) {
            vctPatterns.push_back(PatternAdapter::ToTaihe(pattern));
        }
        return taihe::array<ohos::pasteboard::pasteboard::Pattern>(vctPatterns);
    }

    int64_t GetChangeCount()
    {
        auto block = std::make_shared<OHOS::BlockObject<std::shared_ptr<uint32_t>>>(SYNC_TIMEOUT);
        std::thread thread([block]() {
            uint32_t changeCount = 0;
            PasteboardClient::GetInstance()->GetChangeCount(changeCount);
            auto ptr = std::make_shared<uint32_t>(changeCount);
            block->SetValue(ptr);
        });
        PasteBoardCommonUtils::SetThreadTaskName(thread, "TGetChangeCount");
        thread.detach();
        auto value = block->GetValue();
        if (value == nullptr) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "time out, GetChangeCount failed.");
            return 0;
        }
        return static_cast<int64_t>(*value);
    }

    ohos::pasteboard::pasteboard::PasteData GetDataWithProgressImpl(
        ohos::pasteboard::pasteboard::GetDataParams const& params)
    {
        auto data = taihe::make_holder<PasteDataImpl, ::ohos::pasteboard::pasteboard::PasteData>();
        PasteDataImpl *dataImpl = reinterpret_cast<PasteDataImpl *>(data->GetPasteDataImpl());
        if (dataImpl == nullptr) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Get paste data impl is nullptr");
            return data;
        }
        auto pasteData = std::make_shared<PasteData>();
        auto getDataParams = std::make_shared<GetDataParams>();
        getDataParams->info = new (std::nothrow) ProgressInfo();
        if (getDataParams->info == nullptr) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Malloc failed");
            return data;
        }
        getDataParams->progressIndicator = ProgressIndicatorAdapter::FromTaihe(params.progressIndicator);
        if (params.destUri.has_value()) {
            getDataParams->destUri = params.destUri.value();
        }
        if (params.fileConflictOptions.has_value()) {
            getDataParams->fileConflictOption =
                FileConflictOptionAdapter::FromTaihe(params.fileConflictOptions.value());
        }
        if (params.progressListener.has_value()) {
            getDataParams->listener.ProgressNotify = ForwardProgressNotify;
        }
        auto ret = PasteboardClient::GetInstance()->GetDataWithProgress(*pasteData, getDataParams);
        if (ret != static_cast<int32_t>(PasteboardError::E_OK)) {
            taihe::set_business_error(static_cast<int>(JSErrorCode::ERR_GET_DATA_FAILED),
                "System error occurred during paste execution.");
        }
        {
            std::lock_guard<std::mutex> locker(getDataParamsMtx_);
            getDataParams_.insert(std::make_pair(getDataParams, params));
        }
        if (getDataParams->info != nullptr) {
            delete getDataParams->info;
            getDataParams->info = nullptr;
        }
        dataImpl->SetPasteData(pasteData);
        dataImpl = nullptr;
        return data;
    }

private:
    static thread_local ObserverList observers_;
    static thread_local ObserverList remoteObservers_;
    static std::mutex getDataParamsMtx_;
    static std::map<std::shared_ptr<GetDataParams>, ohos::pasteboard::pasteboard::GetDataParams> getDataParams_;
private:
    static void ForwardProgressNotify(std::shared_ptr<GetDataParams> getDataParams)
    {
        std::lock_guard<std::mutex> locker(getDataParamsMtx_);
        auto it = getDataParams_.find(getDataParams);
        if (it != getDataParams_.end()) {
            auto &params = it->second;
            ohos::pasteboard::pasteboard::ProgressInfo progress;
            progress.progress = 0;
            if (getDataParams->info != nullptr) {
                progress.progress = getDataParams->info->percentage;
            }
            if (params.progressListener.has_value()) {
                params.progressListener.value()(progress);
            }
            if (progress.progress == PROGRESS_MAX_PERCENT) {
                getDataParams_.erase(it);
            }
        }
    }
};

class ProgressSignalImpl {
    public:
    ProgressSignalImpl()
    {
    }

    void Cancel()
    {
        ProgressSignalClient::GetInstance().Cancel();
    }
};

thread_local ObserverList SystemPasteboardImpl::observers_;
thread_local ObserverList SystemPasteboardImpl::remoteObservers_;
std::mutex SystemPasteboardImpl::getDataParamsMtx_;
std::map<std::shared_ptr<GetDataParams>, ohos::pasteboard::pasteboard::GetDataParams>
    SystemPasteboardImpl::getDataParams_;

PasteboardTaihe::PasteData CreateDataByValue(
    taihe::string_view mimeType, const PasteboardTaihe::ValueType &value)
{
    PasteboardTaihe::PasteData data = taihe::make_holder<PasteDataImpl, PasteboardTaihe::PasteData>();
    PasteDataImpl *dataImpl = reinterpret_cast<PasteDataImpl *>(data->GetPasteDataImpl());
    if (dataImpl == nullptr) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Get impl failed");
        return data;
    }
    std::string mimeTypeStr = std::string(mimeType);
    if (mimeTypeStr.empty()) {
        taihe::set_business_error(
            static_cast<int>(JSErrorCode::INVALID_PARAMETERS), "Parameter error. mimeType cannot be empty.");
        return data;
    }
    if (mimeTypeStr.size() > MIMETYPE_MAX_SIZE) {
        taihe::set_business_error(static_cast<int>(JSErrorCode::INVALID_PARAMETERS),
            "Parameter error. The length of mimeType cannot be greater than 1024 bytes.");
        return data;
    }
    if (mimeTypeStr == VIRTUAL_FILE_MIMETYPE && value.holds_virtualFile()) {
        return CreateVirtualFileData(mimeTypeStr, value.get_virtualFile_ref());
    }
    std::shared_ptr<PasteData> pasteData;
    auto strategy = StrategyFactory::CreateStrategyForData(mimeTypeStr);
    if (strategy == nullptr) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Create strategy failed");
        return data;
    }
    strategy->CreateData(mimeTypeStr, value, pasteData);
    if (pasteData == nullptr) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Create pasteData failed");
        return data;
    }
    dataImpl->SetPasteData(pasteData);
    dataImpl = nullptr;
    return data;
}

PasteboardTaihe::PasteData CreateDataByRecord(
    taihe::map_view<taihe::string, PasteboardTaihe::ValueType> typeValueMap)
{
    PasteboardTaihe::PasteData pasteDataTH = taihe::make_holder<PasteDataImpl, PasteboardTaihe::PasteData>();
    PasteDataImpl *dataImpl = reinterpret_cast<PasteDataImpl *>(pasteDataTH->GetPasteDataImpl());
    if (dataImpl == nullptr) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Get impl failed");
        return pasteDataTH;
    }
    std::shared_ptr<EntryValueMap> entryValueMap = std::make_shared<EntryValueMap>();
    std::string primaryMimeType = "";
    for (const auto &item : typeValueMap) {
        std::string mimeTypeStr = std::string(item.first);
        if (mimeTypeStr.empty()) {
            taihe::set_business_error(
                static_cast<int>(JSErrorCode::INVALID_PARAMETERS), "Parameter error. mimeType cannot be empty.");
            return pasteDataTH;
        }
        if (mimeTypeStr.size() > MIMETYPE_MAX_SIZE) {
            taihe::set_business_error(static_cast<int>(JSErrorCode::INVALID_PARAMETERS),
                "Parameter error. The length of mimeType cannot be greater than 1024 bytes.");
            return pasteDataTH;
        }
        if (primaryMimeType.empty()) {
            primaryMimeType = mimeTypeStr;
        }
        std::shared_ptr<EntryValue> entry;
        auto strategy = StrategyFactory::CreateStrategyForRecord(item.second, mimeTypeStr);
        if (strategy == nullptr) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Create strategy failed");
            return pasteDataTH;
        }
        EntryValue entryValue = strategy->ConvertFromValueType(mimeTypeStr, item.second);
        if (std::holds_alternative<std::monostate>(entryValue)) {
            PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "data type or mimeType is invalid, mimeType is %{public}s",
                mimeTypeStr.c_str());
            return pasteDataTH;
        }
        entry = std::make_shared<EntryValue>(entryValue);
        entryValueMap->emplace(std::make_pair(mimeTypeStr, entry));
    }
    std::shared_ptr<PasteData> pasteData =
        PasteboardClient::GetInstance()->CreateMultiTypeData(entryValueMap, primaryMimeType);
    if (pasteData == nullptr) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Create multiType data failed");
        return pasteDataTH;
    }
    dataImpl->SetPasteData(pasteData);
    dataImpl = nullptr;
    return pasteDataTH;
}

PasteboardTaihe::SystemPasteboard GetSystemPasteboard()
{
    return taihe::make_holder<SystemPasteboardImpl, PasteboardTaihe::SystemPasteboard>();
}

PasteboardTaihe::PasteData PasteDataTransferStaticImpl(uintptr_t input)
{
    ani_object esValue = reinterpret_cast<ani_object>(input);
    void *nativePtr = nullptr;
    if (!arkts_esvalue_unwrap(taihe::get_env(), esValue, &nativePtr) || nativePtr == nullptr) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "unwrap esvalue failed");
        return taihe::make_holder<PasteDataImpl, PasteboardTaihe::PasteData>();
    }
    auto pasteData = reinterpret_cast<OHOS::MiscServicesNapi::PasteDataNapi *>(nativePtr);
    if (pasteData == nullptr) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "cast pasteData failed");
        return taihe::make_holder<PasteDataImpl, PasteboardTaihe::PasteData>();
    }
    return taihe::make_holder<PasteDataImpl, PasteboardTaihe::PasteData>(pasteData->value_);
}

uintptr_t PasteDataTransferDynamicImpl(PasteboardTaihe::PasteData pasteDataTH)
{
    int64_t implRawPtr = pasteDataTH->GetPasteDataImpl();
    PasteDataImpl *implPtr = reinterpret_cast<PasteDataImpl *>(implRawPtr);
    if (implPtr == nullptr) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "cast native pointer failed");
        return 0;
    }
    std::shared_ptr<PasteData> pasteData = implPtr->GetPasteData();
    implPtr = nullptr;
    return MakeNapiInstance<CreatePasteDataFn>(pasteData, "GetEtsPasteData");
}

PasteboardTaihe::PasteDataRecord PasteDataRecordTransferStaticImpl(uintptr_t input)
{
    ani_object esValue = reinterpret_cast<ani_object>(input);
    void *nativePtr = nullptr;
    if (!arkts_esvalue_unwrap(taihe::get_env(), esValue, &nativePtr) || nativePtr == nullptr) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "unwrap esvalue failed");
        return taihe::make_holder<PasteDataRecordImpl, PasteboardTaihe::PasteDataRecord>();
    }
    auto record = reinterpret_cast<OHOS::MiscServicesNapi::PasteDataRecordNapi *>(nativePtr);
    if (record == nullptr) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "cast record failed");
        return taihe::make_holder<PasteDataRecordImpl, PasteboardTaihe::PasteDataRecord>();
    }
    return taihe::make_holder<PasteDataRecordImpl, PasteboardTaihe::PasteDataRecord>(record->value_);
}

uintptr_t PasteDataRecordTransferDynamicImpl(PasteboardTaihe::PasteDataRecord recordTH)
{
    int64_t implRawPtr = recordTH->GetRecordImpl();
    PasteDataRecordImpl *implPtr = reinterpret_cast<PasteDataRecordImpl *>(implRawPtr);
    if (implPtr == nullptr) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "cast native pointer failed");
        return 0;
    }
    std::shared_ptr<PasteDataRecord> record = implPtr->GetRecord();
    implPtr = nullptr;
    return MakeNapiInstance<CreateRecordFn>(record, "GetEtsPasteDataRecord");
}

ohos::pasteboard::pasteboard::PasteDataRecord CreateRecord(
    taihe::string_view mimeType, ohos::pasteboard::pasteboard::ValueType const& value)
{
    auto record = taihe::make_holder<PasteDataRecordImpl, ::ohos::pasteboard::pasteboard::PasteDataRecord>();
    auto recordImpl = reinterpret_cast<PasteDataRecordImpl *>(record->GetRecordImpl());
    if (recordImpl == nullptr) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Get record impl is nullptr");
        return record;
    }
    auto mimeTypeStr = std::string(mimeType);
    if (mimeTypeStr == "") {
        taihe::set_business_error(static_cast<int>(JSErrorCode::INVALID_PARAMETERS),
            "Parameter error. the first param should be object or string.");
        return record;
    }
    if (mimeTypeStr.size() > MIMETYPE_MAX_SIZE) {
        taihe::set_business_error(static_cast<int>(JSErrorCode::INVALID_PARAMETERS),
            "Parameter error. The length of mimeType cannot be greater than 1024 bytes.");
        return record;
    }
    if (mimeTypeStr == VIRTUAL_FILE_MIMETYPE && value.holds_virtualFile()) {
        return CreateVirtualFileRecord(mimeTypeStr, value.get_virtualFile_ref());
    }
    auto strategy = StrategyFactory::CreateStrategyForData(mimeTypeStr);
    if (strategy == nullptr) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Create strategy for data failed");
        return record;
    }
    auto dataRecord = strategy->CreateRecord(mimeTypeStr, value);
    if (dataRecord == nullptr) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_JS_ANI, "Create record failed");
        return record;
    }
    recordImpl->SetRecord(dataRecord);
    return record;
}

ohos::pasteboard::pasteboard::ProgressSignal getProgressSignal()
{
    return taihe::make_holder<ProgressSignalImpl, ::ohos::pasteboard::pasteboard::ProgressSignal>();
}
} // namespace

// Since these macros are auto-generate, lint will cause false positive.
// NOLINTBEGIN
TH_EXPORT_CPP_API_CreateDataByValue(CreateDataByValue);
TH_EXPORT_CPP_API_CreateDataByRecord(CreateDataByRecord);
TH_EXPORT_CPP_API_PasteDataTransferStaticImpl(PasteDataTransferStaticImpl);
TH_EXPORT_CPP_API_PasteDataTransferDynamicImpl(PasteDataTransferDynamicImpl);
TH_EXPORT_CPP_API_PasteDataRecordTransferStaticImpl(PasteDataRecordTransferStaticImpl);
TH_EXPORT_CPP_API_PasteDataRecordTransferDynamicImpl(PasteDataRecordTransferDynamicImpl);
TH_EXPORT_CPP_API_GetSystemPasteboard(GetSystemPasteboard);
TH_EXPORT_CPP_API_CreateRecord(CreateRecord);
TH_EXPORT_CPP_API_getProgressSignal(getProgressSignal);
// NOLINTEND
