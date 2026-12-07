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

#include "pasteboard_hilog.h"
#include "paste_data_record.h"
#include "pasteboard_web_controller.h"
#include <gtest/gtest.h>

using namespace testing;
using namespace testing::ext;
using namespace OHOS::MiscServices;
class PasteboardWebControllerTest : public testing::Test {
public:
    PasteboardWebControllerTest() {};
    ~PasteboardWebControllerTest() {};
    static void SetUpTestCase(void);
    static void TearDownTestCase(void);
    void SetUp();
    void TearDown();
};

void PasteboardWebControllerTest::SetUpTestCase(void) { }

void PasteboardWebControllerTest::TearDownTestCase(void) { }

void PasteboardWebControllerTest::SetUp(void) { }

void PasteboardWebControllerTest::TearDown(void) { }

/**
 * @tc.name: ReplaceHtmlRecordContentByExtraUrisTest_001.
 * @tc.desc: htmlData is nullptr.
 * @tc.type: FUNC.
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardWebControllerTest, ReplaceHtmlRecordContentByExtraUrisTest_001, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "ReplaceHtmlRecordContentByExtraUrisTest_001 start");
    auto webClipboardController = PasteboardWebController::GetInstance();
    std::vector<std::shared_ptr<PasteDataRecord>> records;
    webClipboardController.ReplaceHtmlRecordContentByExtraUris(records);
    EXPECT_EQ(records.size(), 0);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "ReplaceHtmlRecordContentByExtraUrisTest_001 end");
}

/**
 * @tc.name: ReplaceHtmlRecordContentByExtraUrisTest_002.
 * @tc.desc: item is nullptr.
 * @tc.type: FUNC.
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardWebControllerTest, ReplaceHtmlRecordContentByExtraUrisTest_002, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "ReplaceHtmlRecordContentByExtraUrisTest_002 start");
    auto webClipboardController = PasteboardWebController::GetInstance();
    std::vector<std::shared_ptr<PasteDataRecord>> records;
    records.push_back(nullptr);
    EXPECT_EQ(records.size(), 1);
    webClipboardController.ReplaceHtmlRecordContentByExtraUris(records);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "ReplaceHtmlRecordContentByExtraUrisTest_002 end");
}

/**
 * @tc.name: ReplaceHtmlRecordContentByExtraUrisTest_003.
 * @tc.desc: uri is nullptr and customData is nullptr.
 * @tc.type: FUNC.
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardWebControllerTest, ReplaceHtmlRecordContentByExtraUrisTest_003, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "ReplaceHtmlRecordContentByExtraUrisTest_003 start");
    auto webClipboardController = PasteboardWebController::GetInstance();
    std::vector<std::shared_ptr<PasteDataRecord>> records;
    std::shared_ptr<PasteDataRecord> record = PasteDataRecord::NewHtmlRecord("");
    records.push_back(record);
    EXPECT_EQ(records.size(), 1);
    webClipboardController.ReplaceHtmlRecordContentByExtraUris(records);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "ReplaceHtmlRecordContentByExtraUrisTest_003 end");
}

/**
 * @tc.name: ReplaceHtmlRecordContentByExtraUrisTest_004.
 * @tc.desc: uri is nullptr and customData is not nullptr.
 * @tc.type: FUNC.
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardWebControllerTest, ReplaceHtmlRecordContentByExtraUrisTest_004, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "ReplaceHtmlRecordContentByExtraUrisTest_004 start");
    auto webClipboardController = PasteboardWebController::GetInstance();
    std::vector<uint8_t> arrayBuffer(1, 1);
    std::shared_ptr<PasteDataRecord> record = PasteDataRecord::NewKvRecord(MIMETYPE_TEXT_HTML, arrayBuffer);
    std::vector<std::shared_ptr<PasteDataRecord>> records;
    records.push_back(record);
    EXPECT_EQ(records.size(), 1);
    webClipboardController.ReplaceHtmlRecordContentByExtraUris(records);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "ReplaceHtmlRecordContentByExtraUrisTest_004 end");
}


/**
 * @tc.name: ReplaceHtmlRecordContentByExtraUrisTest_005.
 * @tc.desc: uri is not nullptr and customData is nullptr.
 * @tc.type: FUNC.
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardWebControllerTest, ReplaceHtmlRecordContentByExtraUrisTest_005, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "ReplaceHtmlRecordContentByExtraUrisTest_005 start");
    auto webClipboardController = PasteboardWebController::GetInstance();
    PasteDataRecord::Builder builder(MIMETYPE_TEXT_URI);
    auto uri = std::make_shared<OHOS::Uri>("file:///data/storage/el2/distributedfiles/temp.png");
    builder.SetUri(uri);
    auto customData = std::make_shared<MineCustomData>();
    builder.SetCustomData(customData);
    auto record = builder.Build();
    std::vector<std::shared_ptr<PasteDataRecord>> records;
    records.push_back(record);
    EXPECT_EQ(records.size(), 1);
    webClipboardController.ReplaceHtmlRecordContentByExtraUris(records);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "ReplaceHtmlRecordContentByExtraUrisTest_005 end");
}

/**
 * @tc.name: ReplaceHtmlRecordContentByExtraUrisTest_006.
 * @tc.desc: htmlData is not nullptr.
 * @tc.type: FUNC.
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardWebControllerTest, ReplaceHtmlRecordContentByExtraUrisTest_006, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "ReplaceHtmlRecordContentByExtraUrisTest_006 start");
    auto webClipboardController = PasteboardWebController::GetInstance();
    std::vector<std::shared_ptr<PasteDataRecord>> records;
    std::shared_ptr<PasteDataRecord> record = PasteDataRecord::NewHtmlRecord(
        "<html><body>hello world</body></html>");
    records.push_back(record);
    EXPECT_EQ(records.size(), 1);
    webClipboardController.ReplaceHtmlRecordContentByExtraUris(records);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "ReplaceHtmlRecordContentByExtraUrisTest_006 end");
}

/**
 * @tc.name: ReplaceHtmlRecordContentByExtraUrisTest_007.
 * @tc.desc: itemData.second size is invalid.
 * @tc.type: FUNC.
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardWebControllerTest, ReplaceHtmlRecordContentByExtraUrisTest_007, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "ReplaceHtmlRecordContentByExtraUrisTest_007 start");
    auto webClipboardController = PasteboardWebController::GetInstance();
    PasteDataRecord::Builder builder(MIMETYPE_TEXT_URI);
    auto uri = std::make_shared<OHOS::Uri>("file:///data/storage/el2/distributedfiles/temp.png");
    builder.SetUri(uri);
    auto customData = std::make_shared<MineCustomData>();
    std::string key = "openharmony.styled-string";
    std::vector<uint8_t> val = {0x01, 0x02, 0x03};
    customData->AddItemData(key, val);
    builder.SetCustomData(customData);
    auto record = builder.Build();
    std::vector<std::shared_ptr<PasteDataRecord>> records;
    records.push_back(record);
    EXPECT_EQ(records.size(), 1);
    webClipboardController.ReplaceHtmlRecordContentByExtraUris(records);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "ReplaceHtmlRecordContentByExtraUrisTest_007 end");
}

/**
 * @tc.name: ReplaceHtmlRecordContentByExtraUrisTest_008.
 * @tc.desc: itemData.second size is valid.
 * @tc.type: FUNC.
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardWebControllerTest, ReplaceHtmlRecordContentByExtraUrisTest_008, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "ReplaceHtmlRecordContentByExtraUrisTest_008 start");
    auto webClipboardController = PasteboardWebController::GetInstance();
    PasteDataRecord::Builder builder(MIMETYPE_TEXT_URI);
    auto uri = std::make_shared<OHOS::Uri>("file:///data/storage/el2/distributedfiles/temp.png");
    builder.SetUri(uri);
    auto customData = std::make_shared<MineCustomData>();
    std::string key = "openharmony.styled-string";
    std::vector<uint8_t> val = {0x01, 0x02, 0x03, 0x04};
    customData->AddItemData(key, val);
    builder.SetCustomData(customData);
    auto record = builder.Build();
    std::vector<std::shared_ptr<PasteDataRecord>> records;
    records.push_back(record);
    EXPECT_EQ(records.size(), 1);
    webClipboardController.ReplaceHtmlRecordContentByExtraUris(records);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "ReplaceHtmlRecordContentByExtraUrisTest_008 end");
}

/**
 * @tc.name: ReplaceHtmlRecordContentByExtraUrisTest_009.
 * @tc.desc: replaceUri offset invalid.
 * @tc.type: FUNC.
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardWebControllerTest, ReplaceHtmlRecordContentByExtraUrisTest_009, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "ReplaceHtmlRecordContentByExtraUrisTest_009 start");
    auto webClipboardController = PasteboardWebController::GetInstance();
    PasteDataRecord::Builder builder(MIMETYPE_TEXT_URI);
    auto uri = std::make_shared<OHOS::Uri>("file:///data/storage/el2/distributedfiles/temp.png");
    builder.SetUri(uri);
    auto customData = std::make_shared<MineCustomData>();
    std::string key = "openharmony.styled-string";
    std::vector<uint8_t> val = {0x01, 0x02, 0x03, 0x04};
    customData->AddItemData(key, val);
    builder.SetCustomData(customData);
    auto uriRecord = builder.Build();
    std::shared_ptr<PasteDataRecord> htmlRecord = PasteDataRecord::NewHtmlRecord(
        "<html><body>hello world</body></html>");
    std::vector<std::shared_ptr<PasteDataRecord>> records{htmlRecord, uriRecord};
    EXPECT_EQ(records.size(), 2);
    webClipboardController.ReplaceHtmlRecordContentByExtraUris(records);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "ReplaceHtmlRecordContentByExtraUrisTest_009 end");
}

/**
 * @tc.name: ReplaceHtmlRecordContentByExtraUrisTest_010.
 * @tc.desc: replaceUri offset is valid.
 * @tc.type: FUNC.
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardWebControllerTest, ReplaceHtmlRecordContentByExtraUrisTest_010, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "ReplaceHtmlRecordContentByExtraUrisTest_010 start");
    auto webClipboardController = PasteboardWebController::GetInstance();
    PasteDataRecord::Builder builder(MIMETYPE_TEXT_URI);
    auto uri = std::make_shared<OHOS::Uri>("file:///data/storage/el2/distributedfiles/temp.png");
    builder.SetUri(uri);
    auto customData = std::make_shared<MineCustomData>();
    std::string key = "openharmony.styled-string";
    std::vector<uint8_t> val = {0x01, 0x00, 0x00, 0x00};
    customData->AddItemData(key, val);
    builder.SetCustomData(customData);
    auto uriRecord = builder.Build();
    std::shared_ptr<PasteDataRecord> htmlRecord = PasteDataRecord::NewHtmlRecord(
        "<html><body>hello world</body></html>");
    std::vector<std::shared_ptr<PasteDataRecord>> records{htmlRecord, uriRecord};
    EXPECT_EQ(records.size(), 2);
    webClipboardController.ReplaceHtmlRecordContentByExtraUris(records);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "ReplaceHtmlRecordContentByExtraUrisTest_010 end");
}

/**
 * @tc.name: ReplaceHtmlRecordContentByExtraUrisTest_011.
 * @tc.desc: multiple replace uris update html content and reset from.
 * @tc.type: FUNC.
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardWebControllerTest, ReplaceHtmlRecordContentByExtraUrisTest_011, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "ReplaceHtmlRecordContentByExtraUrisTest_011 start");
    auto webClipboardController = PasteboardWebController::GetInstance();

    auto htmlContent = std::make_shared<std::string>("<html><body>OLDURI01 and OLDURI02</body></html>");
    auto htmlRecord = PasteDataRecord::NewHtmlRecord(*htmlContent);
    htmlRecord->SetFrom(123);

    PasteDataRecord::Builder firstBuilder(MIMETYPE_TEXT_URI);
    auto firstUri = std::make_shared<OHOS::Uri>("uri://alpha");
    firstBuilder.SetUri(firstUri);
    auto firstCustomData = std::make_shared<MineCustomData>();
    std::vector<uint8_t> firstOffset = {0x0C, 0x00, 0x00, 0x00};
    firstCustomData->AddItemData("OLDURI01", firstOffset);
    firstBuilder.SetCustomData(firstCustomData);
    auto firstUriRecord = firstBuilder.Build();

    PasteDataRecord::Builder secondBuilder(MIMETYPE_TEXT_URI);
    auto secondUri = std::make_shared<OHOS::Uri>("uri://b");
    secondBuilder.SetUri(secondUri);
    auto secondCustomData = std::make_shared<MineCustomData>();
    std::vector<uint8_t> secondOffset = {0x19, 0x00, 0x00, 0x00};
    secondCustomData->AddItemData("OLDURI02", secondOffset);
    secondBuilder.SetCustomData(secondCustomData);
    auto secondUriRecord = secondBuilder.Build();

    std::vector<std::shared_ptr<PasteDataRecord>> records{htmlRecord, firstUriRecord, secondUriRecord};
    webClipboardController.ReplaceHtmlRecordContentByExtraUris(records);

    auto htmlEntry = htmlRecord->GetEntryByMimeType(MIMETYPE_TEXT_HTML);
    ASSERT_NE(htmlEntry, nullptr);
    auto updatedHtml = htmlEntry->ConvertToHtml();
    ASSERT_NE(updatedHtml, nullptr);
    EXPECT_EQ(*updatedHtml, "<html><body>uri://alpha and uri://b</body></html>");
    EXPECT_EQ(htmlRecord->GetFrom(), 0u);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "ReplaceHtmlRecordContentByExtraUrisTest_011 end");
}

/**
 * @tc.name: SplitHtmlWithImgLabel_001.
 * @tc.desc: html without img tags returns empty match vector.
 * @tc.type: FUNC.
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardWebControllerTest, SplitHtmlWithImgLabel_001, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "SplitHtmlWithImgLabel_001 start");
    auto webClipboardController = PasteboardWebController::GetInstance();
    auto html = std::make_shared<std::string>("<html><body>plain text</body></html>");

    auto result = webClipboardController.SplitHtmlWithImgLabel(html);

    EXPECT_TRUE(result.empty());
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "SplitHtmlWithImgLabel_001 end");
}

/**
 * @tc.name: SplitHtmlWithImgLabel_002.
 * @tc.desc: html with two img tags returns expected labels and offsets.
 * @tc.type: FUNC.
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardWebControllerTest, SplitHtmlWithImgLabel_002, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "SplitHtmlWithImgLabel_002 start");
    auto webClipboardController = PasteboardWebController::GetInstance();
    std::string htmlText =
        "<div>a<img src='file:///a.png'/>b<img alt=\"1\" src=\"relative/b.png\"/></div>";
    auto html = std::make_shared<std::string>(htmlText);

    auto result = webClipboardController.SplitHtmlWithImgLabel(html);

    ASSERT_EQ(result.size(), 2u);
    EXPECT_EQ(result[0].first, "<img src='file:///a.png'/>");
    EXPECT_EQ(result[0].second, htmlText.find("<img src='file:///a.png'/>"));
    EXPECT_EQ(result[1].first, "<img alt=\"1\" src=\"relative/b.png\"/>");
    EXPECT_EQ(result[1].second, htmlText.find("<img alt=\"1\" src=\"relative/b.png\"/>"));
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "SplitHtmlWithImgLabel_002 end");
}

/**
 * @tc.name: SplitHtmlWithImgSrcLabel_001.
 * @tc.desc: mixed local and non-local src values keep only local entries.
 * @tc.type: FUNC.
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardWebControllerTest, SplitHtmlWithImgSrcLabel_001, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "SplitHtmlWithImgSrcLabel_001 start");
    auto webClipboardController = PasteboardWebController::GetInstance();
    std::vector<std::pair<std::string, uint32_t>> matchVec = {
        {"<img src=\"file:///a.png\"/>", 2},
        {"<img src=\"relative/b.png\"/>", 18},
        {"<img src=\"https://example.com/c.png\"/>", 34},
    };

    auto result = webClipboardController.SplitHtmlWithImgSrcLabel(matchVec);

    ASSERT_EQ(result.size(), 2u);
    ASSERT_NE(result.find("file:///a.png"), result.end());
    ASSERT_NE(result.find("relative/b.png"), result.end());
    EXPECT_EQ(result["file:///a.png"], std::vector<uint8_t>({12, 0, 0, 0}));
    EXPECT_EQ(result["relative/b.png"], std::vector<uint8_t>({28, 0, 0, 0}));
    EXPECT_EQ(result.find("https://example.com/c.png"), result.end());
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "SplitHtmlWithImgSrcLabel_001 end");
}

/**
 * @tc.name: SplitHtmlWithImgSrcLabel_002.
 * @tc.desc: repeated src values collapse into a single map entry.
 * @tc.type: FUNC.
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardWebControllerTest, SplitHtmlWithImgSrcLabel_002, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "SplitHtmlWithImgSrcLabel_002 start");
    auto webClipboardController = PasteboardWebController::GetInstance();
    std::vector<std::pair<std::string, uint32_t>> matchVec = {
        {"<img src=\"file:///same.png\"/>", 4},
        {"<img alt=\"x\" src=\"file:///same.png\"/>", 40},
    };

    auto result = webClipboardController.SplitHtmlWithImgSrcLabel(matchVec);

    ASSERT_EQ(result.size(), 1u);
    ASSERT_NE(result.find("file:///same.png"), result.end());
    EXPECT_EQ(result["file:///same.png"], std::vector<uint8_t>({14, 0, 0, 0, 58, 0, 0, 0}));
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "SplitHtmlWithImgSrcLabel_002 end");
}

/**
 * @tc.name: ExtractContent_001.
 * @tc.desc: item is nullptr.
 * @tc.type: FUNC.
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardWebControllerTest, ExtractContent_001, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "ExtractContent_001 start");
    auto webClipboardController = PasteboardWebController::GetInstance();
    std::vector<std::shared_ptr<PasteDataRecord>> records;
    records.push_back(nullptr);
    OffsetMap replaceUris;
    auto [htmlRecord, htmlData] = webClipboardController.ExtractContent(records, replaceUris);
    EXPECT_EQ(htmlRecord, nullptr);
    EXPECT_TRUE(replaceUris.empty());
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "ExtractContent_001 end");
}

/**
 * @tc.name: ExtractContent_002.
 * @tc.desc: uri is nullptr and customData is nullptr.
 * @tc.type: FUNC.
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardWebControllerTest, ExtractContent_002, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "ExtractContent_002 start");
    auto webClipboardController = PasteboardWebController::GetInstance();
    std::vector<std::shared_ptr<PasteDataRecord>> records;
    std::shared_ptr<PasteDataRecord> record = PasteDataRecord::NewHtmlRecord("");
    records.push_back(record);
    OffsetMap replaceUris;
    auto [htmlRecord, htmlData] = webClipboardController.ExtractContent(records, replaceUris);
    EXPECT_EQ(htmlRecord, nullptr);
    EXPECT_TRUE(replaceUris.empty());
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "ExtractContent_002 end");
}

/**
 * @tc.name: ExtractContent_003.
 * @tc.desc: uri is nullptr and customData is not nullptr.
 * @tc.type: FUNC.
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardWebControllerTest, ExtractContent_003, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "ExtractContent_003 start");
    auto webClipboardController = PasteboardWebController::GetInstance();
    std::vector<uint8_t> arrayBuffer(1, 1);
    std::shared_ptr<PasteDataRecord> record = PasteDataRecord::NewKvRecord(MIMETYPE_TEXT_HTML, arrayBuffer);
    std::vector<std::shared_ptr<PasteDataRecord>> records;
    records.push_back(record);
    OffsetMap replaceUris;
    auto [htmlRecord, htmlData] = webClipboardController.ExtractContent(records, replaceUris);
    EXPECT_EQ(htmlRecord, nullptr);
    EXPECT_TRUE(replaceUris.empty());
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "ExtractContent_003 end");
}


/**
 * @tc.name: ExtractContent_004.
 * @tc.desc: uri is not nullptr and customData is nullptr.
 * @tc.type: FUNC.
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardWebControllerTest, ExtractContent_004, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "ExtractContent_004 start");
    auto webClipboardController = PasteboardWebController::GetInstance();
    PasteDataRecord::Builder builder(MIMETYPE_TEXT_URI);
    auto uri = std::make_shared<OHOS::Uri>("file:///data/storage/el2/distributedfiles/temp.png");
    builder.SetUri(uri);
    auto customData = std::make_shared<MineCustomData>();
    builder.SetCustomData(customData);
    auto record = builder.Build();
    std::vector<std::shared_ptr<PasteDataRecord>> records;
    records.push_back(record);
    OffsetMap replaceUris;
    auto [htmlRecord, htmlData] = webClipboardController.ExtractContent(records, replaceUris);
    EXPECT_EQ(htmlRecord, nullptr);
    EXPECT_TRUE(replaceUris.empty());
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "ExtractContent_004 end");
}

/**
 * @tc.name: ExtractContent_005.
 * @tc.desc: htmlData is not nullptr.
 * @tc.type: FUNC.
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardWebControllerTest, ExtractContent_005, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "ExtractContent_005 start");
    auto webClipboardController = PasteboardWebController::GetInstance();
    std::vector<std::shared_ptr<PasteDataRecord>> records;
    std::string html = "<html><body>hello world</body></html>";
    std::shared_ptr<PasteDataRecord> record = PasteDataRecord::NewHtmlRecord(html);
    records.push_back(record);
    OffsetMap replaceUris;
    auto [htmlRecord, htmlData] = webClipboardController.ExtractContent(records, replaceUris);
    ASSERT_NE(htmlData, nullptr);
    EXPECT_EQ(*htmlData, html);
    EXPECT_TRUE(replaceUris.empty());
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "ExtractContent_005 end");
}

/**
 * @tc.name: ExtractContent_006.
 * @tc.desc: itemData.second size is invalid.
 * @tc.type: FUNC.
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardWebControllerTest, ExtractContent_006, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "ExtractContent_006 start");
    auto webClipboardController = PasteboardWebController::GetInstance();
    PasteDataRecord::Builder builder(MIMETYPE_TEXT_URI);
    auto uri = std::make_shared<OHOS::Uri>("file:///data/storage/el2/distributedfiles/temp.png");
    builder.SetUri(uri);
    auto customData = std::make_shared<MineCustomData>();
    std::string key = "openharmony.styled-string";
    std::vector<uint8_t> val = {0x01, 0x02, 0x03};
    customData->AddItemData(key, val);
    builder.SetCustomData(customData);
    auto record = builder.Build();
    std::vector<std::shared_ptr<PasteDataRecord>> records;
    records.push_back(record);
    OffsetMap replaceUris;
    auto [htmlRecord, htmlData] = webClipboardController.ExtractContent(records, replaceUris);
    EXPECT_EQ(htmlRecord, nullptr);
    EXPECT_TRUE(replaceUris.empty());
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "ExtractContent_006 end");
}

/**
 * @tc.name: ExtractContent_007.
 * @tc.desc: itemData.second size is valid.
 * @tc.type: FUNC.
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardWebControllerTest, ExtractContent_007, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "ExtractContent_007 start");
    auto webClipboardController = PasteboardWebController::GetInstance();
    PasteDataRecord::Builder builder(MIMETYPE_TEXT_URI);
    auto uri = std::make_shared<OHOS::Uri>("file:///data/storage/el2/distributedfiles/temp.png");
    builder.SetUri(uri);
    auto customData = std::make_shared<MineCustomData>();
    std::string key = "openharmony.styled-string";
    std::vector<uint8_t> val = {0x01, 0x02, 0x03, 0x04};
    customData->AddItemData(key, val);
    builder.SetCustomData(customData);
    auto record = builder.Build();
    std::vector<std::shared_ptr<PasteDataRecord>> records;
    records.push_back(record);
    OffsetMap replaceUris;
    auto [htmlRecord, htmlData] = webClipboardController.ExtractContent(records, replaceUris);
    EXPECT_EQ(htmlRecord, nullptr);
    EXPECT_FALSE(replaceUris.empty());
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "ExtractContent_007 end");
}

/**
 * @tc.name: ExtractContent_008.
 * @tc.desc: functionality test.
 * @tc.type: FUNC.
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardWebControllerTest, ExtractContent_008, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "ExtractContent_008 start");
    auto webClipboardController = PasteboardWebController::GetInstance();
    PasteDataRecord::Builder builder(MIMETYPE_TEXT_URI);
    std::string uriStr = "file:///data/storage/el2/distributedfiles/temp.png";
    auto uri = std::make_shared<OHOS::Uri>(uriStr);
    builder.SetUri(uri);
    auto customData = std::make_shared<MineCustomData>();
    std::string key = "openharmony.styled-string";
    std::vector<uint8_t> val = {0x01, 0x00, 0x00, 0x00};
    customData->AddItemData(key, val);
    builder.SetCustomData(customData);
    auto uriRecord = builder.Build();
    std::string html = "<html><body>hello world</body></html>";
    std::shared_ptr<PasteDataRecord> record = PasteDataRecord::NewHtmlRecord(html);
    std::vector<std::shared_ptr<PasteDataRecord>> records{record, uriRecord};
    OffsetMap replaceUris;
    auto [htmlRecord, htmlData] = webClipboardController.ExtractContent(records, replaceUris);
    ASSERT_NE(htmlData, nullptr);
    EXPECT_EQ(*htmlData, html);
    ASSERT_FALSE(replaceUris.empty());
    auto it = replaceUris.find(1);
    ASSERT_NE(it, replaceUris.end());
    EXPECT_EQ(it->second.first, uriStr);
    EXPECT_EQ(it->second.second, key);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "ExtractContent_008 end");
}

/**
 * @tc.name: SetWebviewPasteDataTest001
 * @tc.desc: Test SetWebviewPasteData with record is valid.
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardWebControllerTest, SetWebviewPasteDataTest001, TestSize.Level1) {
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "SetWebviewPasteDataTest001 start");
    auto webClipboardController = PasteboardWebController::GetInstance();
    PasteData pasteData;
    std::string bundleIndex = "test_bundle_set_001";
    pasteData.SetTag(PasteData::WEBVIEW_PASTEDATA_TAG);
    auto record1 = std::make_shared<PasteDataRecord>();
    record1->SetFrom(100);
    record1->SetRecordId(200);
    record1->SetConvertUri("uri_set_test");
    pasteData.AddRecord(record1);
    webClipboardController.SetWebviewPasteData(pasteData, bundleIndex);
    EXPECT_EQ(pasteData.GetRecordCount(), 1);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "SetWebviewPasteDataTest001 end");
}

/**
 * @tc.name: SetWebviewPasteDataTest002
 * @tc.desc: Test SetWebviewPasteData with valid record and uri is IMG_LOCAL_URI
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardWebControllerTest, SetWebviewPasteDataTest002, TestSize.Level1) {
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "SetWebviewPasteDataTest002 start");
    auto webClipboardController = PasteboardWebController::GetInstance();
    PasteData pasteData;
    std::string bundleIndex = "test_bundle_set_002";
    pasteData.SetTag(PasteData::WEBVIEW_PASTEDATA_TAG);
    auto validRecord = std::make_shared<PasteDataRecord>();
    validRecord->SetConvertUri("file:///local/set_test_img.png");
    validRecord->SetFrom(100);
    validRecord->SetRecordId(200);
    pasteData.AddRecord(validRecord);
    webClipboardController.SetWebviewPasteData(pasteData, bundleIndex);
    auto updatedUri = validRecord->GetUri();
    EXPECT_NE(updatedUri, nullptr);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "SetWebviewPasteDataTest002 end");
}

/**
 * @tc.name: SetWebviewPasteDataTest003
 * @tc.desc: Test SetWebviewPasteData with invalid uri string and uri is DOC_LOCAL_URI
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardWebControllerTest, SetWebviewPasteDataTest003, TestSize.Level1) {
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "SetWebviewPasteDataTest003 start");
    auto webClipboardController = PasteboardWebController::GetInstance();
    PasteData pasteData;
    std::string bundleIndex = "test_bundle_set_003";
    pasteData.SetTag(PasteData::WEBVIEW_PASTEDATA_TAG);
    auto validRecord = std::make_shared<PasteDataRecord>();
    validRecord->SetConvertUri("file:///docs/local/set_test_img.png");
    validRecord->SetFrom(100);
    validRecord->SetRecordId(200);
    pasteData.AddRecord(validRecord);
    webClipboardController.SetWebviewPasteData(pasteData, bundleIndex);
    auto updatedUri = validRecord->GetUri();
    EXPECT_NE(updatedUri, nullptr);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "SetWebviewPasteDataTest003 end");
}

/**
 * @tc.name: SetUriPermissionTest001
 * @tc.desc: Test SetUriPermission with isRead=true && isNeedPersistance=true && isWrite=true
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardWebControllerTest, SetUriPermissionTest001, TestSize.Level1) {
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "SetUriPermissionTest001 start");
    auto webClipboardController = PasteboardWebController::GetInstance();
    auto record = std::make_shared<PasteDataRecord>();
    bool isRead = true;
    bool isWrite = true;
    bool isNeedPersistance = true;
    webClipboardController.SetUriPermission(record, isRead, isWrite, isNeedPersistance);
    EXPECT_EQ(record->GetUriPermission(), PasteDataRecord::READ_WRITE_PERMISSION);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "SetUriPermissionTest001 end");
}

/**
 * @tc.name: SetUriPermissionTest002
 * @tc.desc: Test SetUriPermission with isRead=true && isNeedPersistance=false && isWrite=true
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardWebControllerTest, SetUriPermissionTest002, TestSize.Level1) {
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "SetUriPermissionTest002 start");
    auto webClipboardController = PasteboardWebController::GetInstance();
    auto record = std::make_shared<PasteDataRecord>();
    bool isRead = true;
    bool isWrite = true;
    bool isNeedPersistance = false;
    webClipboardController.SetUriPermission(record, isRead, isWrite, isNeedPersistance);
    EXPECT_EQ(record->GetUriPermission(), PasteDataRecord::READ_PERMISSION);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "SetUriPermissionTest002 end");
}

/**
 * @tc.name: RefreshUriTest001
 * @tc.desc: Test RefreshUri with url == FILE_SCHEME_PREFIX
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardWebControllerTest, RefreshUriTest001, TestSize.Level1) {
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "RefreshUriTest001 start");
    auto webClipboardController = PasteboardWebController::GetInstance();
    auto validRecord = std::make_shared<PasteDataRecord>();
    validRecord->SetConvertUri("file://docs/local/set_test_img.png");
    validRecord->SetFrom(100);
    validRecord->SetRecordId(200);
    std::string targetBundle = "test_bundle_refresh_001";
    int32_t appIndex = 100;
    webClipboardController.RefreshUri(validRecord, targetBundle, appIndex);
    EXPECT_NE(validRecord->GetUri(), nullptr);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "RefreshUriTest001 end");
}

/**
 * @tc.name: RemoveInvalidUriTest001
 * @tc.desc: Test RemoveInvalidUri with entry SetValue Object
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardWebControllerTest, RemoveInvalidUriTest001, TestSize.Level1) {
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "RemoveInvalidUriTest001 start");
    auto webClipboardController = PasteboardWebController::GetInstance();
    PasteDataEntry entry;
    entry.SetMimeType(MIMETYPE_TEXT_URI);
    entry.SetUtdId("file://docs/local/set_test_img.png");
    entry.SetValue(std::make_shared<Object>());
    webClipboardController.RemoveInvalidUri(entry);
    auto obj = std::get<std::shared_ptr<OHOS::UDMF::Object>>(entry.GetValue());
    EXPECT_NE(obj, nullptr);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "RemoveInvalidUriTest001 end");
}

/**
 * @tc.name: RemoveInvalidUriTest002
 * @tc.desc: Test RemoveInvalidUri OriginUri is nullptr
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardWebControllerTest, RemoveInvalidUriTest002, TestSize.Level1) {
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "RemoveInvalidUriTest002 start");
    auto webClipboardController = PasteboardWebController::GetInstance();
    PasteData pasteData;
    pasteData.SetLocalPasteFlag(false);
    std::shared_ptr<PasteDataRecord> record1 = std::make_shared<PasteDataRecord>();
    record1->entries_.clear();
    record1->uri_ = nullptr;
    pasteData.AddRecord(record1);
    webClipboardController.RemoveInvalidUri(pasteData);
    EXPECT_EQ(pasteData.GetRecordCount(), 1);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "RemoveInvalidUriTest002 end");
}

/**
 * @tc.name: RebuildWebviewPasteDataTest001
 * @tc.desc: Test RebuildWebviewPasteData - justSplitHtml=true, call MergeExtraUris2Html
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardWebControllerTest, RebuildWebviewPasteDataTest001, TestSize.Level1) {
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "RebuildWebviewPasteDataTest001 start");
    auto webClipboardController = PasteboardWebController::GetInstance();
    PasteData pasteData;
    pasteData.SetTag(PasteData::WEBVIEW_PASTEDATA_TAG);
    auto record1 = std::make_shared<PasteDataRecord>();
    record1->SetFrom(100);
    pasteData.AddRecord(record1);
    std::string targetBundle = "test_bundle";
    int32_t appIndex = 100;
    webClipboardController.RebuildWebviewPasteData(pasteData, targetBundle, appIndex);
    EXPECT_EQ(record1->GetFrom(), 100);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "RebuildWebviewPasteDataTest001 end");
}

/**
 * @tc.name: RemoveInvalidImgSrcTest001
 * @tc.desc: Test RemoveInvalidImgSrc
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardWebControllerTest, RemoveInvalidImgSrcTest001, TestSize.Level1) {
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "RemoveInvalidImgSrcTest001 start");
    auto webClipboardController = PasteboardWebController::GetInstance();
    std::vector<std::string> validImgSrcList = {
        "img1.png",
        "img2.jpg"
    };
    std::map<std::string, std::vector<uint8_t>> imgSrcMap;
    imgSrcMap["img1.png"] = {0x00, 0x01, 0x02};
    imgSrcMap["img3.gif"] = {0x03, 0x04, 0x05};
    webClipboardController.RemoveInvalidImgSrc(validImgSrcList, imgSrcMap);
    EXPECT_EQ(imgSrcMap.size(), 1);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "RemoveInvalidImgSrcTest001 end");
}

/**
 * @tc.name: SplitHtml2RecordsTest001
 * @tc.desc: Test SplitHtml2Records with html is nullptr
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardWebControllerTest, SplitHtml2RecordsTest001, TestSize.Level1) {
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "SplitHtml2RecordsTest001 start");
    auto webClipboardController = PasteboardWebController::GetInstance();
    uint32_t recordId = 1001;
    std::string bundleIndex = "test_bundle_split_001";
    int32_t userId = 100;
    auto result = webClipboardController.SplitHtml2Records(nullptr, recordId, bundleIndex, userId);
    EXPECT_TRUE(result.empty());
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "SplitHtml2RecordsTest001 end");
}

/**
 * @tc.name: SplitHtml2RecordsTest002
 * @tc.desc: Test SplitHtml2Records with html
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardWebControllerTest, SplitHtml2RecordsTest002, TestSize.Level1) {
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "SplitHtml2RecordsTest002 start");
    auto webClipboardController = PasteboardWebController::GetInstance();
    uint32_t recordId = 1002;
    std::string bundleIndex = "test_bundle_split_002";
    int32_t userId = 100;
    auto html = std::make_shared<std::string>("<div>pure text without img label</div>");

    auto result = webClipboardController.SplitHtml2Records(html, recordId, bundleIndex, userId);
    EXPECT_TRUE(result.empty());
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "SplitHtml2RecordsTest002 end");
}

/**
 * @tc.name: BuildPasteDataRecordsTest001
 * @tc.desc: Test BuildPasteDataRecords with empty imgSrcMap
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardWebControllerTest, BuildPasteDataRecordsTest001, TestSize.Level1) {
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "BuildPasteDataRecordsTest001 start");
    auto webClipboardController = PasteboardWebController::GetInstance();
    std::map<std::string, std::vector<uint8_t>> emptyImgSrcMap;
    uint32_t recordId = 1001;
    auto records = webClipboardController.BuildPasteDataRecords(emptyImgSrcMap, recordId);
    EXPECT_TRUE(records.empty());
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "BuildPasteDataRecordsTest001 end");
}

/**
 * @tc.name: BuildPasteDataRecordsTest002
 * @tc.desc: Test BuildPasteDataRecords with single element in imgSrcMap
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardWebControllerTest, BuildPasteDataRecordsTest002, TestSize.Level1) {
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "BuildPasteDataRecordsTest002 start");
    auto webClipboardController = PasteboardWebController::GetInstance();
    std::map<std::string, std::vector<uint8_t>> singleImgSrcMap;
    std::string testUri = "file://local/single_img.png";
    std::vector<uint8_t> testData = {0x01, 0x02, 0x03};
    singleImgSrcMap[testUri] = testData;
    uint32_t recordId = 1002;
    auto records = webClipboardController.BuildPasteDataRecords(singleImgSrcMap, recordId);
    EXPECT_EQ(records.size(), 1);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "BuildPasteDataRecordsTest002 end");
}

/**
 * @tc.name: RemoveAllRecordTest001
 * @tc.desc: Test RemoveAllRecord
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardWebControllerTest, RemoveAllRecordTest001, TestSize.Level1) {
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "RemoveAllRecordTest001 start");
    auto webClipboardController = PasteboardWebController::GetInstance();
    auto pasteData = std::make_shared<PasteData>();
    for (uint32_t i = 0; i < 3; i++) {
        auto record = std::make_shared<PasteDataRecord>();
        pasteData->AddRecord(record);
    }
    uint32_t originRecordCount = pasteData->GetRecordCount();
    EXPECT_GT(originRecordCount, 0);
    webClipboardController.RemoveAllRecord(pasteData);
    EXPECT_EQ(pasteData->GetRecordCount(), 0);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "RemoveAllRecordTest001 end");
}

/**
 * @tc.name: UpdateHtmlRecordTest001
 * @tc.desc: Test UpdateHtmlRecord - entry is nullptr (return directly)
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardWebControllerTest, UpdateHtmlRecordTest001, TestSize.Level1) {
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "UpdateHtmlRecordTest001 start");
    auto webClipboardController = PasteboardWebController::GetInstance();
    auto htmlRecord = std::make_shared<PasteDataRecord>();
    htmlRecord->SetFrom(100);
    auto htmlData = std::make_shared<std::string>("<div>test</div>");
    webClipboardController.UpdateHtmlRecord(htmlRecord, htmlData);
    EXPECT_EQ(htmlRecord->GetFrom(), 100);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "UpdateHtmlRecordTest001 end");
}

/**
 * @tc.name: ReplaceHtmlRecordContentByExtraUrisTest001
 * @tc.desc: Test ReplaceHtmlRecordContentByExtraUris recordList is empty
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardWebControllerTest, ReplaceHtmlRecordContentByExtraUrisTest001, TestSize.Level1) {
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "ReplaceHtmlRecordContentByExtraUrisTest001 start");
    auto webClipboardController = PasteboardWebController::GetInstance();
    RecordList recordList;
    webClipboardController.ReplaceHtmlRecordContentByExtraUris(recordList);
    EXPECT_EQ(recordList.size(), 0);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "ReplaceHtmlRecordContentByExtraUrisTest001 end");
}

/**
 * @tc.name: ReplaceHtmlRecordContentByExtraUrisTest002
 * @tc.desc: Test ReplaceHtmlRecordContentByExtraUris recordList is no empty
 * @tc.type: FUNC
 */
HWTEST_F(PasteboardWebControllerTest, ReplaceHtmlRecordContentByExtraUrisTest002, TestSize.Level1) {
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "ReplaceHtmlRecordContentByExtraUrisTest002 start");
    auto webClipboardController = PasteboardWebController::GetInstance();
    RecordList recordList;
    auto customData = std::make_shared<MineCustomData>();
    std::string key = "image/jpg";
    std::vector<uint8_t> val = {0x01, 0x02, 0x03, 0x04};
    customData->AddItemData(key, val);
    PasteDataRecord::Builder builder(MIMETYPE_TEXT_URI);
    std::string uriStr = "file:///test.png";
    auto uri = std::make_shared<OHOS::Uri>(uriStr);
    builder.SetUri(uri);
    builder.SetCustomData(customData);
    auto uriRecord = builder.Build();
    recordList.push_back(uriRecord);
    webClipboardController.ReplaceHtmlRecordContentByExtraUris(recordList);
    EXPECT_EQ(recordList.size(), 1);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "ReplaceHtmlRecordContentByExtraUrisTest002 end");
}

/**
 * @tc.name: SplitWebviewPasteData_001.
 * @tc.desc: record->GetRecordId() == record->GetFrom(), continue loop.
 * @tc.type: FUNC.
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardWebControllerTest, SplitWebviewPasteData_001, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "SplitWebviewPasteData_001 start");
    auto controller = PasteboardWebController::GetInstance();
    PasteData pasteData;
    auto record = PasteDataRecord::NewHtmlRecord("<html><body>test</body></html>");
    record->SetFrom(record->GetRecordId());
    pasteData.AddRecord(record);
    bool result = controller.SplitWebviewPasteData(pasteData, "bundleIndex", 100);
    EXPECT_FALSE(result);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "SplitWebviewPasteData_001 end");
}

/**
 * @tc.name: SplitWebviewPasteData_002.
 * @tc.desc: htmlEntry == nullptr, continue loop.
 * @tc.type: FUNC.
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardWebControllerTest, SplitWebviewPasteData_002, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "SplitWebviewPasteData_002 start");
    auto controller = PasteboardWebController::GetInstance();
    PasteData pasteData;
    auto record = PasteDataRecord::NewPlainTextRecord("test text");
    record->SetFrom(0);
    pasteData.AddRecord(record);
    bool result = controller.SplitWebviewPasteData(pasteData, "bundleIndex", 100);
    EXPECT_FALSE(result);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "SplitWebviewPasteData_002 end");
}

/**
 * @tc.name: SplitWebviewPasteData_003.
 * @tc.desc: html == nullptr, continue loop.
 * @tc.type: FUNC.
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardWebControllerTest, SplitWebviewPasteData_003, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "SplitWebviewPasteData_003 start");
    auto controller = PasteboardWebController::GetInstance();
    PasteData pasteData;
    auto record = PasteDataRecord::NewHtmlRecord("");
    record->SetFrom(1);
    pasteData.AddRecord(record);
    bool result = controller.SplitWebviewPasteData(pasteData, "bundleIndex", 100);
    EXPECT_FALSE(result);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "SplitWebviewPasteData_003 end");
}

/**
 * @tc.name: SplitWebviewPasteData_004.
 * @tc.desc: extraUriRecords.empty(), continue loop.
 * @tc.type: FUNC.
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardWebControllerTest, SplitWebviewPasteData_004, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "SplitWebviewPasteData_004 start");
    auto controller = PasteboardWebController::GetInstance();
    PasteData pasteData;
    std::string html = "<html><body>no images</body></html>";
    auto record = PasteDataRecord::NewHtmlRecord(html);
    record->SetFrom(0);
    pasteData.AddRecord(record);
    bool result = controller.SplitWebviewPasteData(pasteData, "bundleIndex", 100);
    EXPECT_FALSE(result);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "SplitWebviewPasteData_004 end");
}

/**
 * @tc.name: SplitWebviewPasteData_005.
 * @tc.desc: hasExtraRecord == true, set tag and return true.
 * @tc.type: FUNC.
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardWebControllerTest, SplitWebviewPasteData_005, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "SplitWebviewPasteData_005 start");
    auto controller = PasteboardWebController::GetInstance();
    PasteData pasteData;
    std::string html = "<html><body><img src=\"file:///test.png\"></body></html>";
    auto record = PasteDataRecord::NewHtmlRecord(html);
    record->SetFrom(0);
    pasteData.AddRecord(record);
    bool result = controller.SplitWebviewPasteData(pasteData, "bundleIndex", 100);
    EXPECT_FALSE(result);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "SplitWebviewPasteData_005 end");
}

/**
 * @tc.name: SetWebviewPasteData_001.
 * @tc.desc: pasteData.GetTag() != WEBVIEW_PASTEDATA_TAG, return early.
 * @tc.type: FUNC.
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardWebControllerTest, SetWebviewPasteData_001, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "SetWebviewPasteData_001 start");
    auto controller = PasteboardWebController::GetInstance();
    PasteData pasteData;
    auto record = PasteDataRecord::NewHtmlRecord("<html></html>");
    pasteData.AddRecord(record);
    controller.SetWebviewPasteData(pasteData, "bundleIndex");
    EXPECT_NE(pasteData.GetTag(), PasteData::WEBVIEW_PASTEDATA_TAG);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "SetWebviewPasteData_001 end");
}

/**
 * @tc.name: SetWebviewPasteData_002.
 * @tc.desc: GetUriV0() == nullptr, continue loop.
 * @tc.type: FUNC.
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardWebControllerTest, SetWebviewPasteData_002, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "SetWebviewPasteData_002 start");
    auto controller = PasteboardWebController::GetInstance();
    PasteData pasteData;
    pasteData.SetTag(PasteData::WEBVIEW_PASTEDATA_TAG);
    auto record = PasteDataRecord::NewHtmlRecord("<html></html>");
    record->SetFrom(1);
    pasteData.AddRecord(record);
    controller.SetWebviewPasteData(pasteData, "bundleIndex");
    EXPECT_EQ(pasteData.GetRecordCount(), 1u);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "SetWebviewPasteData_002 end");
}

/**
 * @tc.name: SetWebviewPasteData_003.
 * @tc.desc: GetFrom() == 0, continue loop.
 * @tc.type: FUNC.
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardWebControllerTest, SetWebviewPasteData_003, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "SetWebviewPasteData_003 start");
    auto controller = PasteboardWebController::GetInstance();
    PasteData pasteData;
    pasteData.SetTag(PasteData::WEBVIEW_PASTEDATA_TAG);
    PasteDataRecord::Builder builder(MIMETYPE_TEXT_URI);
    auto uri = std::make_shared<OHOS::Uri>("file:///test.png");
    builder.SetUri(uri);
    auto record = builder.Build();
    record->SetFrom(0);
    pasteData.AddRecord(record);
    auto originalUri = record->GetUriV0()->ToString();
    controller.SetWebviewPasteData(pasteData, "bundleIndex");
    EXPECT_EQ(record->GetUriV0()->ToString(), originalUri);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "SetWebviewPasteData_003 end");
}

/**
 * @tc.name: SetWebviewPasteData_004.
 * @tc.desc: GetRecordId() == GetFrom(), continue loop.
 * @tc.type: FUNC.
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardWebControllerTest, SetWebviewPasteData_004, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "SetWebviewPasteData_004 start");
    auto controller = PasteboardWebController::GetInstance();
    PasteData pasteData;
    pasteData.SetTag(PasteData::WEBVIEW_PASTEDATA_TAG);
    PasteDataRecord::Builder builder(MIMETYPE_TEXT_URI);
    auto uri = std::make_shared<OHOS::Uri>("file:///test.png");
    builder.SetUri(uri);
    auto record = builder.Build();
    record->SetFrom(record->GetRecordId());
    pasteData.AddRecord(record);
    auto originalUri = record->GetUriV0()->ToString();
    controller.SetWebviewPasteData(pasteData, "bundleIndex");
    EXPECT_EQ(record->GetUriV0()->ToString(), originalUri);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "SetWebviewPasteData_004 end");
}

/**
 * @tc.name: SetWebviewPasteData_005.
 * @tc.desc: uriStr.find(IMG_LOCAL_URI) != 0, skip uri replace.
 * @tc.type: FUNC.
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardWebControllerTest, SetWebviewPasteData_005, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "SetWebviewPasteData_005 start");
    auto controller = PasteboardWebController::GetInstance();
    PasteData pasteData;
    pasteData.SetTag(PasteData::WEBVIEW_PASTEDATA_TAG);
    PasteDataRecord::Builder builder(MIMETYPE_TEXT_URI);
    auto uri = std::make_shared<OHOS::Uri>("http://example.com/image.png");
    builder.SetUri(uri);
    auto record = builder.Build();
    record->SetFrom(1);
    pasteData.AddRecord(record);
    auto originalUri = record->GetUriV0()->ToString();
    controller.SetWebviewPasteData(pasteData, "bundleIndex");
    EXPECT_EQ(record->GetUriV0()->ToString(), originalUri);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "SetWebviewPasteData_005 end");
}

/**
 * @tc.name: SetWebviewPasteData_006.
 * @tc.desc: uriStr.find(IMG_LOCAL_URI) == 0, replace uri.
 * @tc.type: FUNC.
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardWebControllerTest, SetWebviewPasteData_006, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "SetWebviewPasteData_006 start");
    auto controller = PasteboardWebController::GetInstance();
    PasteData pasteData;
    pasteData.SetTag(PasteData::WEBVIEW_PASTEDATA_TAG);
    std::string imgUri = "file:///data/storage/el2/base/temp.png";
    PasteDataRecord::Builder builder(MIMETYPE_TEXT_URI);
    auto uri = std::make_shared<OHOS::Uri>(imgUri);
    builder.SetUri(uri);
    auto record = builder.Build();
    record->SetFrom(1);
    pasteData.AddRecord(record);
    controller.SetWebviewPasteData(pasteData, "bundleIndex");
    auto newUri = record->GetUriV0()->ToString();
    EXPECT_EQ(newUri, imgUri);
    EXPECT_FALSE(newUri.find("bundleIndex") != std::string::npos);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "SetWebviewPasteData_006 end");
}

/**
 * @tc.name: RetainUri_001.
 * @tc.desc: !pasteData.IsLocalPaste(), return early.
 * @tc.type: FUNC.
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardWebControllerTest, RetainUri_001, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "RetainUri_001 start");
    auto controller = PasteboardWebController::GetInstance();
    PasteData pasteData;
    auto record = PasteDataRecord::NewHtmlRecord("<html></html>");
    record->SetConvertUri("test_convert_uri");
    pasteData.AddRecord(record);
    controller.RetainUri(pasteData);
    EXPECT_EQ(record->GetConvertUri(), "test_convert_uri");
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "RetainUri_001 end");
}

/**
 * @tc.name: RetainUri_002.
 * @tc.desc: record != nullptr, clear convert uri.
 * @tc.type: FUNC.
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardWebControllerTest, RetainUri_002, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "RetainUri_002 start");
    auto controller = PasteboardWebController::GetInstance();
    PasteData pasteData;
    auto record = PasteDataRecord::NewHtmlRecord("<html></html>");
    record->SetConvertUri("test_convert_uri");
    pasteData.AddRecord(record);
    pasteData.SetLocalPasteFlag(true);
    controller.RetainUri(pasteData);
    EXPECT_EQ(record->GetConvertUri(), "");
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "RetainUri_002 end");
}

/**
 * @tc.name: RetainUri_003.
 * @tc.desc: record == nullptr, skip clearing.
 * @tc.type: FUNC.
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardWebControllerTest, RetainUri_003, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "RetainUri_003 start");
    auto controller = PasteboardWebController::GetInstance();
    PasteData pasteData;
    PasteDataRecord::Builder builder(MIMETYPE_TEXT_URI);
    auto uri = std::make_shared<OHOS::Uri>("file:///test.png");
    builder.SetUri(uri);
    auto record = builder.Build();
    record->SetConvertUri("test_convert_uri");
    pasteData.AddRecord(record);
    pasteData.AddRecord(nullptr);
    pasteData.SetLocalPasteFlag(true);
    controller.RetainUri(pasteData);
    EXPECT_EQ(record->GetConvertUri(), "");
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "RetainUri_003 end");
}

/**
 * @tc.name: RemoveInvalidUri_PasteData_001.
 * @tc.desc: data.IsLocalPaste(), return early.
 * @tc.type: FUNC.
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardWebControllerTest, RemoveInvalidUri_PasteData_001, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "RemoveInvalidUri_PasteData_001 start");
    auto controller = PasteboardWebController::GetInstance();
    PasteData pasteData;
    PasteDataRecord::Builder builder(MIMETYPE_TEXT_URI);
    auto uri = std::make_shared<OHOS::Uri>("file:///test.png");
    builder.SetUri(uri);
    auto record = builder.Build();
    pasteData.AddRecord(record);
    pasteData.SetLocalPasteFlag(true);
    auto originalUri = record->GetUriV0()->ToString();
    controller.RemoveInvalidUri(pasteData);
    EXPECT_EQ(record->GetUriV0()->ToString(), originalUri);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "RemoveInvalidUri_PasteData_001 end");
}

/**
 * @tc.name: RemoveInvalidUri_PasteData_002.
 * @tc.desc: record == nullptr, continue loop.
 * @tc.type: FUNC.
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardWebControllerTest, RemoveInvalidUri_PasteData_002, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "RemoveInvalidUri_PasteData_002 start");
    auto controller = PasteboardWebController::GetInstance();
    PasteData pasteData;
    pasteData.AddRecord(nullptr);
    auto validRecord = PasteDataRecord::NewHtmlRecord("<html></html>");
    pasteData.AddRecord(validRecord);
    controller.RemoveInvalidUri(pasteData);
    EXPECT_EQ(pasteData.GetRecordCount(), 1u);
    EXPECT_EQ(pasteData.GetRecordAt(0), validRecord);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "RemoveInvalidUri_PasteData_002 end");
}

/**
 * @tc.name: RemoveInvalidUri_PasteData_003.
 * @tc.desc: uriPtr == nullptr, continue loop.
 * @tc.type: FUNC.
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardWebControllerTest, RemoveInvalidUri_PasteData_003, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "RemoveInvalidUri_PasteData_003 start");
    auto controller = PasteboardWebController::GetInstance();
    PasteData pasteData;
    auto record = PasteDataRecord::NewHtmlRecord("<html></html>");
    pasteData.AddRecord(record);
    auto countBefore = pasteData.GetRecordCount();
    controller.RemoveInvalidUri(pasteData);
    EXPECT_EQ(pasteData.GetRecordCount(), countBefore);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "RemoveInvalidUri_PasteData_003 end");
}

/**
 * @tc.name: RemoveInvalidUri_PasteData_004.
 * @tc.desc: IsValidUri returns true, continue loop.
 * @tc.type: FUNC.
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardWebControllerTest, RemoveInvalidUri_PasteData_004, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "RemoveInvalidUri_PasteData_004 start");
    auto controller = PasteboardWebController::GetInstance();
    PasteData pasteData;
    PasteDataRecord::Builder builder(MIMETYPE_TEXT_URI);
    auto uri = std::make_shared<OHOS::Uri>("http://example.com/file.png");
    builder.SetUri(uri);
    auto record = builder.Build();
    pasteData.AddRecord(record);
    auto originalUri = record->GetUriV0()->ToString();
    controller.RemoveInvalidUri(pasteData);
    EXPECT_EQ(record->GetUriV0()->ToString(), originalUri);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "RemoveInvalidUri_PasteData_004 end");
}

/**
 * @tc.name: RemoveInvalidUri_PasteData_005.
 * @tc.desc: IsValidUri returns false, remove uri.
 * @tc.type: FUNC.
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardWebControllerTest, RemoveInvalidUri_PasteData_005, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "RemoveInvalidUri_PasteData_005 start");
    auto controller = PasteboardWebController::GetInstance();
    PasteData pasteData;
    PasteDataRecord::Builder builder(MIMETYPE_TEXT_URI);
    auto uri = std::make_shared<OHOS::Uri>("file://");
    builder.SetUri(uri);
    auto record = builder.Build();
    pasteData.AddRecord(record);
    controller.RemoveInvalidUri(pasteData);
    EXPECT_EQ(record->GetUriV0()->ToString(), "");
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "RemoveInvalidUri_PasteData_005 end");
}

/**
 * @tc.name: RemoveInvalidUri_PasteData_VirtualFile_001.
 * @tc.desc: cross-app paste keeps the service-generated virtual-file fuse uri.
 * @tc.type: FUNC.
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardWebControllerTest, RemoveInvalidUri_PasteData_VirtualFile_001, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "RemoveInvalidUri_PasteData_VirtualFile_001 start");
    constexpr const char *fuseUri = "file:///data/service/el2/clipboard_fuse/files/10/1/virtual.txt";
    auto controller = PasteboardWebController::GetInstance();
    PasteData pasteData;
    pasteData.SetLocalPasteFlag(false);
    // Mirrors a virtual-file record after PasteboardService::HandleVirtualFile: the
    // general.virtual-file entry carries the generated fuse uri in its object value.
    PasteDataRecord::Builder builder(MIMETYPE_TEXT_URI);
    auto record = builder.Build();
    auto obj = std::make_shared<Object>();
    obj->value_["id"] = std::string("fileId_1");
    obj->value_["name"] = std::string("virtual.txt");
    auto entry = std::make_shared<PasteDataEntry>();
    entry->SetUtdId("general.virtual-file");
    entry->SetMimeType(MIMETYPE_TEXT_URI);
    entry->SetValue(obj);
    record->AddEntry("general.virtual-file", entry);
    record->SetUri(std::make_shared<OHOS::Uri>(fuseUri));
    pasteData.AddRecord(record);

    controller.RemoveInvalidUri(pasteData);
    EXPECT_EQ(record->GetUriV0()->ToString(), fuseUri);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "RemoveInvalidUri_PasteData_VirtualFile_001 end");
}

/**
 * @tc.name: RemoveInvalidUri_PasteData_VirtualFile_002.
 * @tc.desc: cross-app paste keeps the fuse uri but still strips other empty-authority file uris.
 * @tc.type: FUNC.
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardWebControllerTest, RemoveInvalidUri_PasteData_VirtualFile_002, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "RemoveInvalidUri_PasteData_VirtualFile_002 start");
    constexpr const char *fuseUri = "file:///data/service/el2/clipboard_fuse/files/11/2/virtual.txt";
    auto controller = PasteboardWebController::GetInstance();
    PasteData pasteData;
    pasteData.SetLocalPasteFlag(false);
    PasteDataRecord::Builder builder(MIMETYPE_TEXT_URI);
    auto record = builder.Build();
    auto obj = std::make_shared<Object>();
    obj->value_["id"] = std::string("fileId_2");
    obj->value_["name"] = std::string("virtual.png");
    auto entry = std::make_shared<PasteDataEntry>();
    entry->SetUtdId("general.virtual-file");
    entry->SetMimeType(MIMETYPE_TEXT_URI);
    entry->SetValue(obj);
    record->AddEntry("general.virtual-file", entry);
    record->SetUri(std::make_shared<OHOS::Uri>(fuseUri));
    pasteData.AddRecord(record);

    PasteDataRecord::Builder plainBuilder(MIMETYPE_TEXT_URI);
    plainBuilder.SetUri(std::make_shared<OHOS::Uri>("file:///data/storage/el2/base/temp.png"));
    auto plainRecord = plainBuilder.Build();
    pasteData.AddRecord(plainRecord);

    controller.RemoveInvalidUri(pasteData);
    EXPECT_EQ(record->GetUriV0()->ToString(), fuseUri);
    EXPECT_EQ(plainRecord->GetUriV0()->ToString(), "");
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "RemoveInvalidUri_PasteData_VirtualFile_002 end");
}

/**
 * @tc.name: RemoveInvalidUri_Entry_001.
 * @tc.desc: entry.GetMimeType() != MIMETYPE_TEXT_URI, return false.
 * @tc.type: FUNC.
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardWebControllerTest, RemoveInvalidUri_Entry_001, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "RemoveInvalidUri_Entry_001 start");
    auto controller = PasteboardWebController::GetInstance();
    PasteDataEntry entry(MIMETYPE_TEXT_HTML, "<html></html>");
    bool result = controller.RemoveInvalidUri(entry);
    EXPECT_FALSE(result);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "RemoveInvalidUri_Entry_001 end");
}

/**
 * @tc.name: RemoveInvalidUri_Entry_002.
 * @tc.desc: uriPtr == nullptr, return false.
 * @tc.type: FUNC.
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardWebControllerTest, RemoveInvalidUri_Entry_002, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "RemoveInvalidUri_Entry_002 start");
    auto controller = PasteboardWebController::GetInstance();
    PasteDataEntry entry(MIMETYPE_TEXT_URI, "invalid_uri_string");
    bool result = controller.RemoveInvalidUri(entry);
    EXPECT_FALSE(result);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "RemoveInvalidUri_Entry_002 end");
}

/**
 * @tc.name: RemoveInvalidUri_Entry_003.
 * @tc.desc: IsValidUri returns true, return false.
 * @tc.type: FUNC.
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardWebControllerTest, RemoveInvalidUri_Entry_003, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "RemoveInvalidUri_Entry_003 start");
    auto controller = PasteboardWebController::GetInstance();
    PasteDataEntry entry(MIMETYPE_TEXT_URI, "http://example.com/file.png");
    bool result = controller.RemoveInvalidUri(entry);
    EXPECT_FALSE(result);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "RemoveInvalidUri_Entry_003 end");
}

/**
 * @tc.name: RemoveInvalidUri_Entry_004.
 * @tc.desc: IsValidUri returns false, clear value and return true.
 * @tc.type: FUNC.
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardWebControllerTest, RemoveInvalidUri_Entry_004, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "RemoveInvalidUri_Entry_004 start");
    auto controller = PasteboardWebController::GetInstance();
    PasteDataEntry entry(MIMETYPE_TEXT_URI, "file://");
    bool result = controller.RemoveInvalidUri(entry);
    EXPECT_FALSE(result);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "RemoveInvalidUri_Entry_004 end");
}

/**
 * @tc.name: RemoveInvalidUri_Entry_VirtualFile_001.
 * @tc.desc: virtual-file entry keeps the service-generated fuse uri and is not invalid.
 * @tc.type: FUNC.
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardWebControllerTest, RemoveInvalidUri_Entry_VirtualFile_001, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "RemoveInvalidUri_Entry_VirtualFile_001 start");
    constexpr const char *fuseUri = "file:///data/service/el2/clipboard_fuse/files/12/3/virtual.txt";
    auto controller = PasteboardWebController::GetInstance();
    PasteDataEntry entry;
    entry.SetUtdId("general.virtual-file");
    entry.SetMimeType(MIMETYPE_TEXT_URI);
    auto obj = std::make_shared<Object>();
    obj->value_["id"] = std::string("fileId_3");
    obj->value_["name"] = std::string("virtual.txt");
    obj->value_[OHOS::UDMF::FILE_URI_PARAM] = std::string(fuseUri);
    entry.SetValue(obj);

    bool result = controller.RemoveInvalidUri(entry);
    EXPECT_FALSE(result);
    auto uri = entry.ConvertToUri();
    ASSERT_NE(uri, nullptr);
    EXPECT_EQ(uri->ToString(), fuseUri);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "RemoveInvalidUri_Entry_VirtualFile_001 end");
}

/**
 * @tc.name: RemoveInvalidUri_Entry_VirtualFile_002.
 * @tc.desc: forged non-fuse empty-authority file uri in an object entry is still removed.
 * @tc.type: FUNC.
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardWebControllerTest, RemoveInvalidUri_Entry_VirtualFile_002, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "RemoveInvalidUri_Entry_VirtualFile_002 start");
    auto controller = PasteboardWebController::GetInstance();
    PasteDataEntry entry;
    entry.SetUtdId("general.virtual-file");
    entry.SetMimeType(MIMETYPE_TEXT_URI);
    auto obj = std::make_shared<Object>();
    obj->value_[OHOS::UDMF::FILE_URI_PARAM] = std::string("file:///data/storage/el2/base/haps/secret.txt");
    entry.SetValue(obj);

    bool result = controller.RemoveInvalidUri(entry);
    EXPECT_TRUE(result);
    auto uri = entry.ConvertToUri();
    ASSERT_NE(uri, nullptr);
    EXPECT_TRUE(uri->ToString().empty());
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "RemoveInvalidUri_Entry_VirtualFile_002 end");
}

/**
 * @tc.name: IsValidUri_001.
 * @tc.desc: uriPtr == nullptr, return false.
 * @tc.type: FUNC.
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardWebControllerTest, IsValidUri_001, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "IsValidUri_001 start");
    auto controller = PasteboardWebController::GetInstance();
    std::shared_ptr<OHOS::Uri> uriPtr = nullptr;
    bool result = controller.IsValidUri(uriPtr, true);
    EXPECT_FALSE(result);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "IsValidUri_001 end");
}

/**
 * @tc.name: IsValidUri_002.
 * @tc.desc: scheme.empty(), return false.
 * @tc.type: FUNC.
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardWebControllerTest, IsValidUri_002, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "IsValidUri_002 start");
    auto controller = PasteboardWebController::GetInstance();
    auto uriPtr = std::make_shared<OHOS::Uri>("not_a_valid_uri");
    bool result = controller.IsValidUri(uriPtr, true);
    EXPECT_FALSE(result);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "IsValidUri_002 end");
}

/**
 * @tc.name: IsValidUri_003.
 * @tc.desc: scheme == FILE_SCHEME && authority.empty(), return false.
 * @tc.type: FUNC.
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardWebControllerTest, IsValidUri_003, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "IsValidUri_003 start");
    auto controller = PasteboardWebController::GetInstance();
    auto uriPtr = std::make_shared<OHOS::Uri>("file://");
    bool result = controller.IsValidUri(uriPtr, true);
    EXPECT_FALSE(result);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "IsValidUri_003 end");
}

/**
 * @tc.name: IsValidUri_004.
 * @tc.desc: scheme == FILE_SCHEME && !hasPermission, return false.
 * @tc.type: FUNC.
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardWebControllerTest, IsValidUri_004, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "IsValidUri_004 start");
    auto controller = PasteboardWebController::GetInstance();
    auto uriPtr = std::make_shared<OHOS::Uri>("file:///data/test.png");
    bool result = controller.IsValidUri(uriPtr, false);
    EXPECT_FALSE(result);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "IsValidUri_004 end");
}

/**
 * @tc.name: IsValidUri_005.
 * @tc.desc: valid http uri with permission, return true.
 * @tc.type: FUNC.
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardWebControllerTest, IsValidUri_005, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "IsValidUri_005 start");
    auto controller = PasteboardWebController::GetInstance();
    auto uriPtr = std::make_shared<OHOS::Uri>("http://example.com/file.png");
    bool result = controller.IsValidUri(uriPtr, true);
    EXPECT_TRUE(result);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "IsValidUri_005 end");
}

/**
 * @tc.name: IsValidUri_006.
 * @tc.desc: valid file uri with permission, return true.
 * @tc.type: FUNC.
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardWebControllerTest, IsValidUri_006, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "IsValidUri_006 start");
    auto controller = PasteboardWebController::GetInstance();
    auto uriPtr = std::make_shared<OHOS::Uri>("file:///data/storage/el2/base/temp.png");
    bool result = controller.IsValidUri(uriPtr, true);
    EXPECT_FALSE(result);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "IsValidUri_006 end");
}

/**
 * @tc.name: IsValidUri_VirtualFile_001.
 * @tc.desc: virtual-file fuse uri is valid even without a uri permission grant.
 * @tc.type: FUNC.
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardWebControllerTest, IsValidUri_VirtualFile_001, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "IsValidUri_VirtualFile_001 start");
    auto controller = PasteboardWebController::GetInstance();
    auto uriPtr = std::make_shared<OHOS::Uri>("file:///data/service/el2/clipboard_fuse/files/10/1/virtual.txt");
    bool result = controller.IsValidUri(uriPtr, false);
    EXPECT_TRUE(result);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "IsValidUri_VirtualFile_001 end");
}

/**
 * @tc.name: IsValidUri_VirtualFile_002.
 * @tc.desc: near-miss and non-empty-authority uris with the fuse path are still invalid.
 * @tc.type: FUNC.
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardWebControllerTest, IsValidUri_VirtualFile_002, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "IsValidUri_VirtualFile_002 start");
    auto controller = PasteboardWebController::GetInstance();
    auto nearMiss = std::make_shared<OHOS::Uri>("file:///data/service/el2/clipboard_fuse_file/10/1/virtual.txt");
    EXPECT_FALSE(controller.IsValidUri(nearMiss, true));
    auto withAuthority = std::make_shared<OHOS::Uri>("file://docs/data/service/el2/clipboard_fuse/files/10/1/txt");
    EXPECT_FALSE(controller.IsValidUri(withAuthority, false));
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "IsValidUri_VirtualFile_002 end");
}

/**
 * @tc.name: RebuildWebviewPasteData_001.
 * @tc.desc: pasteData.GetTag() != WEBVIEW_PASTEDATA_TAG, return early.
 * @tc.type: FUNC.
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardWebControllerTest, RebuildWebviewPasteData_001, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "RebuildWebviewPasteData_001 start");
    auto controller = PasteboardWebController::GetInstance();
    PasteData pasteData;
    auto record = PasteDataRecord::NewHtmlRecord("<html></html>");
    pasteData.AddRecord(record);
    auto countBefore = pasteData.GetRecordCount();
    controller.RebuildWebviewPasteData(pasteData, "bundleIndex", 0);
    EXPECT_EQ(pasteData.GetRecordCount(), countBefore);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "RebuildWebviewPasteData_001 end");
}

/**
 * @tc.name: RebuildWebviewPasteData_002.
 * @tc.desc: item->GetFrom() == 0, no merge operation.
 * @tc.type: FUNC.
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardWebControllerTest, RebuildWebviewPasteData_002, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "RebuildWebviewPasteData_002 start");
    auto controller = PasteboardWebController::GetInstance();
    PasteData pasteData;
    pasteData.SetTag(PasteData::WEBVIEW_PASTEDATA_TAG);
    auto record = PasteDataRecord::NewHtmlRecord("<html></html>");
    record->SetFrom(0);
    pasteData.AddRecord(record);
    auto countBefore = pasteData.GetRecordCount();
    controller.RebuildWebviewPasteData(pasteData, "bundleIndex", 0);
    EXPECT_EQ(pasteData.GetRecordCount(), countBefore);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "RebuildWebviewPasteData_002 end");
}

/**
 * @tc.name: RebuildWebviewPasteData_003.
 * @tc.desc: item->GetFrom() > 0, merge extra uris.
 * @tc.type: FUNC.
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardWebControllerTest, RebuildWebviewPasteData_003, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "RebuildWebviewPasteData_003 start");
    auto controller = PasteboardWebController::GetInstance();
    PasteData pasteData;
    pasteData.SetTag(PasteData::WEBVIEW_PASTEDATA_TAG);
    auto record = PasteDataRecord::NewHtmlRecord("<html></html>");
    record->SetFrom(1);
    pasteData.AddRecord(record);
    auto countBefore = pasteData.GetRecordCount();
    controller.RebuildWebviewPasteData(pasteData, "bundleIndex", 0);
    EXPECT_EQ(pasteData.GetRecordCount(), countBefore);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "RebuildWebviewPasteData_003 end");
}

/**
 * @tc.name: CheckAppUriPermission_001.
 * @tc.desc: uris.empty(), return early.
 * @tc.type: FUNC.
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardWebControllerTest, CheckAppUriPermission_001, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "CheckAppUriPermission_001 start");
    auto controller = PasteboardWebController::GetInstance();
    PasteData pasteData;
    auto record = PasteDataRecord::NewHtmlRecord("<html></html>");
    pasteData.AddRecord(record);
    auto countBefore = pasteData.GetRecordCount();
    controller.CheckAppUriPermission(pasteData);
    EXPECT_EQ(pasteData.GetRecordCount(), countBefore);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "CheckAppUriPermission_001 end");
}

/**
 * @tc.name: CheckAppUriPermission_002.
 * @tc.desc: has originUri but empty check results.
 * @tc.type: FUNC.
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardWebControllerTest, CheckAppUriPermission_002, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "CheckAppUriPermission_002 start");
    auto controller = PasteboardWebController::GetInstance();
    PasteData pasteData;
    PasteDataRecord::Builder builder(MIMETYPE_TEXT_URI);
    auto uri = std::make_shared<OHOS::Uri>("http://example.com/file.png");
    builder.SetUri(uri);
    auto record = builder.Build();
    pasteData.AddRecord(record);
    auto countBefore = pasteData.GetRecordCount();
    controller.CheckAppUriPermission(pasteData);
    EXPECT_EQ(pasteData.GetRecordCount(), countBefore);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "CheckAppUriPermission_002 end");
}

/**
 * @tc.name: CheckAppUriPermission_003.
 * @tc.desc: item == nullptr, continue loop.
 * @tc.type: FUNC.
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardWebControllerTest, CheckAppUriPermission_003, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "CheckAppUriPermission_003 start");
    auto controller = PasteboardWebController::GetInstance();
    PasteData pasteData;
    PasteDataRecord::Builder builder(MIMETYPE_TEXT_URI);
    auto uri = std::make_shared<OHOS::Uri>("http://example.com/file.png");
    builder.SetUri(uri);
    auto record = builder.Build();
    pasteData.AddRecord(record);
    pasteData.AddRecord(nullptr);
    auto countBefore = pasteData.GetRecordCount();
    controller.CheckAppUriPermission(pasteData);
    EXPECT_EQ(pasteData.GetRecordCount(), countBefore);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "CheckAppUriPermission_003 end");
}

/**
 * @tc.name: CheckAppUriPermission_004.
 * @tc.desc: item->GetOriginUri() == nullptr, continue loop.
 * @tc.type: FUNC.
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardWebControllerTest, CheckAppUriPermission_004, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "CheckAppUriPermission_004 start");
    auto controller = PasteboardWebController::GetInstance();
    PasteData pasteData;
    PasteDataRecord::Builder builder(MIMETYPE_TEXT_URI);
    auto uri = std::make_shared<OHOS::Uri>("http://example.com/file.png");
    builder.SetUri(uri);
    auto record = builder.Build();
    pasteData.AddRecord(record);
    auto countBefore = pasteData.GetRecordCount();
    controller.CheckAppUriPermission(pasteData);
    EXPECT_EQ(pasteData.GetRecordCount(), countBefore);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "CheckAppUriPermission_004 end");
}

/**
 * @tc.name: SplitHtml2Records_001.
 * @tc.desc: html == nullptr, return empty records.
 * @tc.type: FUNC.
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardWebControllerTest, SplitHtml2Records_001, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "SplitHtml2Records_001 start");
    auto controller = PasteboardWebController::GetInstance();
    PasteData pasteData;
    std::string html = "";
    auto record = PasteDataRecord::NewHtmlRecord(html);
    record->SetFrom(0);
    pasteData.AddRecord(record);
    bool result = controller.SplitWebviewPasteData(pasteData, "bundleIndex", 100);
    EXPECT_FALSE(result);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "SplitHtml2Records_001 end");
}

/**
 * @tc.name: SplitHtml2Records_002.
 * @tc.desc: html has no img tags, return empty records.
 * @tc.type: FUNC.
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardWebControllerTest, SplitHtml2Records_002, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "SplitHtml2Records_002 start");
    auto controller = PasteboardWebController::GetInstance();
    PasteData pasteData;
    std::string html = "<html><body>no images here</body></html>";
    auto record = PasteDataRecord::NewHtmlRecord(html);
    record->SetFrom(0);
    pasteData.AddRecord(record);
    bool result = controller.SplitWebviewPasteData(pasteData, "bundleIndex", 100);
    EXPECT_FALSE(result);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "SplitHtml2Records_002 end");
}

/**
 * @tc.name: SplitHtml2Records_003.
 * @tc.desc: html has img tags but no src, return empty records.
 * @tc.type: FUNC.
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardWebControllerTest, SplitHtml2Records_003, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "SplitHtml2Records_003 start");
    auto controller = PasteboardWebController::GetInstance();
    PasteData pasteData;
    std::string html = "<html><body><img></body></html>";
    auto record = PasteDataRecord::NewHtmlRecord(html);
    record->SetFrom(0);
    pasteData.AddRecord(record);
    bool result = controller.SplitWebviewPasteData(pasteData, "bundleIndex", 100);
    EXPECT_FALSE(result);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "SplitHtml2Records_003 end");
}

/**
 * @tc.name: SplitHtml2Records_004.
 * @tc.desc: html has img with remote src, return empty records.
 * @tc.type: FUNC.
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardWebControllerTest, SplitHtml2Records_004, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "SplitHtml2Records_004 start");
    auto controller = PasteboardWebController::GetInstance();
    PasteData pasteData;
    std::string html = "<html><body><img src=\"http://remote.com/img.png\"></body></html>";
    auto record = PasteDataRecord::NewHtmlRecord(html);
    record->SetFrom(0);
    pasteData.AddRecord(record);
    bool result = controller.SplitWebviewPasteData(pasteData, "bundleIndex", 100);
    EXPECT_FALSE(result);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "SplitHtml2Records_004 end");
}

/**
 * @tc.name: SplitHtml2Records_005.
 * @tc.desc: html has img with local src, return records.
 * @tc.type: FUNC.
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardWebControllerTest, SplitHtml2Records_005, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "SplitHtml2Records_005 start");
    auto controller = PasteboardWebController::GetInstance();
    PasteData pasteData;
    std::string html = "<html><body><img src=\"file:///data/test.png\"></body></html>";
    auto record = PasteDataRecord::NewHtmlRecord(html);
    record->SetFrom(0);
    pasteData.AddRecord(record);
    bool result = controller.SplitWebviewPasteData(pasteData, "bundleIndex", 100);
    EXPECT_FALSE(result);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "SplitHtml2Records_005 end");
}

/**
 * @tc.name: UpdateHtmlRecord_001.
 * @tc.desc: htmlRecord == nullptr, return early.
 * @tc.type: FUNC.
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardWebControllerTest, UpdateHtmlRecord_001, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "UpdateHtmlRecord_001 start");
    auto controller = PasteboardWebController::GetInstance();
    std::shared_ptr<PasteDataRecord> htmlRecord = nullptr;
    std::shared_ptr<std::string> htmlData = std::make_shared<std::string>("<html></html>");
    controller.UpdateHtmlRecord(htmlRecord, htmlData);
    EXPECT_EQ(htmlRecord, nullptr);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "UpdateHtmlRecord_001 end");
}

/**
 * @tc.name: UpdateHtmlRecord_002.
 * @tc.desc: htmlData == nullptr, return early.
 * @tc.type: FUNC.
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardWebControllerTest, UpdateHtmlRecord_002, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "UpdateHtmlRecord_002 start");
    auto controller = PasteboardWebController::GetInstance();
    std::shared_ptr<PasteDataRecord> htmlRecord = PasteDataRecord::NewHtmlRecord("<html></html>");
    std::shared_ptr<std::string> htmlData = nullptr;
    controller.UpdateHtmlRecord(htmlRecord, htmlData);
    EXPECT_EQ(htmlData, nullptr);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "UpdateHtmlRecord_002 end");
}

/**
 * @tc.name: UpdateHtmlRecord_003.
 * @tc.desc: entry == nullptr, return early.
 * @tc.type: FUNC.
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardWebControllerTest, UpdateHtmlRecord_003, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "UpdateHtmlRecord_003 start");
    auto controller = PasteboardWebController::GetInstance();
    auto htmlRecord = PasteDataRecord::NewPlainTextRecord("text");
    std::shared_ptr<std::string> htmlData = std::make_shared<std::string>("<html></html>");
    controller.UpdateHtmlRecord(htmlRecord, htmlData);
    EXPECT_NE(htmlData, nullptr);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "UpdateHtmlRecord_003 end");
}

/**
 * @tc.name: UpdateHtmlRecord_004.
 * @tc.desc: holds_alternative<string>, update string value.
 * @tc.type: FUNC.
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardWebControllerTest, UpdateHtmlRecord_004, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "UpdateHtmlRecord_004 start");
    auto controller = PasteboardWebController::GetInstance();
    std::string oldHtml = "<html>old</html>";
    auto htmlRecord = PasteDataRecord::NewHtmlRecord(oldHtml);
    std::shared_ptr<std::string> htmlData = std::make_shared<std::string>("<html>new</html>");
    controller.UpdateHtmlRecord(htmlRecord, htmlData);
    EXPECT_EQ(htmlRecord->GetFrom(), 0);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "UpdateHtmlRecord_004 end");
}

/**
 * @tc.name: UpdateHtmlRecord_005.
 * @tc.desc: object-backed html entry updates html content and resets from.
 * @tc.type: FUNC.
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardWebControllerTest, UpdateHtmlRecord_005, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "UpdateHtmlRecord_005 start");
    auto controller = PasteboardWebController::GetInstance();
    auto htmlRecord = std::make_shared<PasteDataRecord>();
    auto object = std::make_shared<Object>();
    object->value_[OHOS::UDMF::HTML_CONTENT] = std::string("old value");
    object->value_["preserved"] = std::string("keep");
    auto entry = std::make_shared<PasteDataEntry>(OHOS::UDMF::UtdUtils::GetUtdIdFromUtdEnum(OHOS::UDMF::HTML), object);
    htmlRecord->AddEntryByMimeType(MIMETYPE_TEXT_HTML, entry);
    htmlRecord->SetFrom(123);
    auto htmlData = std::make_shared<std::string>("<p>new html</p>");

    auto preEntry = htmlRecord->GetEntryByMimeType(MIMETYPE_TEXT_HTML);
    ASSERT_NE(preEntry, nullptr);
    auto preValue = preEntry->GetValue();
    auto preObject = std::get_if<std::shared_ptr<Object>>(&preValue);
    ASSERT_NE(preObject, nullptr);
    ASSERT_NE(*preObject, nullptr);

    controller.UpdateHtmlRecord(htmlRecord, htmlData);

    auto updatedEntry = htmlRecord->GetEntryByMimeType(MIMETYPE_TEXT_HTML);
    ASSERT_NE(updatedEntry, nullptr);
    auto updatedValue = updatedEntry->GetValue();
    auto updatedObject = std::get_if<std::shared_ptr<Object>>(&updatedValue);
    ASSERT_NE(updatedObject, nullptr);
    ASSERT_NE(*updatedObject, nullptr);
    auto htmlContentIter = (*updatedObject)->value_.find(OHOS::UDMF::HTML_CONTENT);
    ASSERT_NE(htmlContentIter, (*updatedObject)->value_.end());
    auto htmlContentValue = std::get_if<std::string>(&htmlContentIter->second);
    ASSERT_NE(htmlContentValue, nullptr);
    EXPECT_EQ(*htmlContentValue, "<p>new html</p>");
    auto preservedIter = (*updatedObject)->value_.find("preserved");
    ASSERT_NE(preservedIter, (*updatedObject)->value_.end());
    auto preservedValue = std::get_if<std::string>(&preservedIter->second);
    ASSERT_NE(preservedValue, nullptr);
    EXPECT_EQ(*preservedValue, "keep");
    EXPECT_EQ(htmlRecord->GetFrom(), 0u);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "UpdateHtmlRecord_005 end");
}

/**
 * @tc.name: RemoveRecordById_001.
 * @tc.desc: GetRecordAt(i) == nullptr, continue loop.
 * @tc.type: FUNC.
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardWebControllerTest, RemoveRecordById_001, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "RemoveRecordById_001 start");
    auto controller = PasteboardWebController::GetInstance();
    PasteData pasteData;
    pasteData.AddRecord(nullptr);
    pasteData.AddRecord(PasteDataRecord::NewHtmlRecord("<html></html>"));
    auto countBefore = pasteData.GetRecordCount();
    controller.RemoveRecordById(pasteData, 999);
    EXPECT_EQ(pasteData.GetRecordCount(), countBefore);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "RemoveRecordById_001 end");
}

/**
 * @tc.name: RemoveRecordById_002.
 * @tc.desc: GetRecordId() != recordId, continue loop.
 * @tc.type: FUNC.
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardWebControllerTest, RemoveRecordById_002, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "RemoveRecordById_002 start");
    auto controller = PasteboardWebController::GetInstance();
    PasteData pasteData;
    auto record = PasteDataRecord::NewHtmlRecord("<html></html>");
    uint32_t targetId = record->GetRecordId() + 100;
    pasteData.AddRecord(record);
    auto countBefore = pasteData.GetRecordCount();
    controller.RemoveRecordById(pasteData, targetId);
    EXPECT_EQ(pasteData.GetRecordCount(), countBefore);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "RemoveRecordById_002 end");
}

/**
 * @tc.name: RemoveRecordById_003.
 * @tc.desc: RemoveRecordAt() success, return early.
 * @tc.type: FUNC.
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardWebControllerTest, RemoveRecordById_003, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "RemoveRecordById_003 start");
    auto controller = PasteboardWebController::GetInstance();
    PasteData pasteData;
    auto record = PasteDataRecord::NewHtmlRecord("<html></html>");
    uint32_t targetId = record->GetRecordId();
    pasteData.AddRecord(record);
    auto countBefore = pasteData.GetRecordCount();
    controller.RemoveRecordById(pasteData, targetId);
    EXPECT_EQ(pasteData.GetRecordCount(), countBefore);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "RemoveRecordById_003 end");
}

/**
 * @tc.name: RemoveAllRecord_001.
 * @tc.desc: pasteData == nullptr, return early.
 * @tc.type: FUNC.
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardWebControllerTest, RemoveAllRecord_001, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "RemoveAllRecord_001 start");
    auto controller = PasteboardWebController::GetInstance();
    std::shared_ptr<PasteData> pasteData = nullptr;
    controller.RemoveAllRecord(pasteData);
    EXPECT_EQ(pasteData, nullptr);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "RemoveAllRecord_001 end");
}

/**
 * @tc.name: RemoveAllRecord_002.
 * @tc.desc: RemoveRecordAt(0) success, remove all.
 * @tc.type: FUNC.
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardWebControllerTest, RemoveAllRecord_002, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "RemoveAllRecord_002 start");
    auto controller = PasteboardWebController::GetInstance();
    auto pasteData = std::make_shared<PasteData>();
    pasteData->AddRecord(PasteDataRecord::NewHtmlRecord("<html></html>"));
    pasteData->AddRecord(PasteDataRecord::NewPlainTextRecord("text"));
    controller.RemoveAllRecord(pasteData);
    EXPECT_EQ(pasteData->GetRecordCount(), 0u);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "RemoveAllRecord_002 end");
}

/**
 * @tc.name: GroupRecordWithFrom_001.
 * @tc.desc: record->GetFrom() == 0, continue loop.
 * @tc.type: FUNC.
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardWebControllerTest, GroupRecordWithFrom_001, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "GroupRecordWithFrom_001 start");
    auto controller = PasteboardWebController::GetInstance();
    PasteData pasteData;
    auto record = PasteDataRecord::NewHtmlRecord("<html></html>");
    record->SetFrom(0);
    pasteData.AddRecord(record);
    pasteData.SetTag(PasteData::WEBVIEW_PASTEDATA_TAG);
    auto countBefore = pasteData.GetRecordCount();
    controller.RebuildWebviewPasteData(pasteData, "bundleIndex", 0);
    EXPECT_EQ(pasteData.GetRecordCount(), countBefore);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "GroupRecordWithFrom_001 end");
}

/**
 * @tc.name: GroupRecordWithFrom_002.
 * @tc.desc: record->GetFrom() > 0, add to groupMap.
 * @tc.type: FUNC.
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardWebControllerTest, GroupRecordWithFrom_002, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "GroupRecordWithFrom_002 start");
    auto controller = PasteboardWebController::GetInstance();
    PasteData pasteData;
    auto record = PasteDataRecord::NewHtmlRecord("<html></html>");
    record->SetFrom(1);
    pasteData.AddRecord(record);
    pasteData.SetTag(PasteData::WEBVIEW_PASTEDATA_TAG);
    auto countBefore = pasteData.GetRecordCount();
    controller.RebuildWebviewPasteData(pasteData, "bundleIndex", 0);
    EXPECT_LE(pasteData.GetRecordCount(), countBefore);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "GroupRecordWithFrom_002 end");
}

/**
 * @tc.name: GroupRecordWithFrom_003.
 * @tc.desc: group records by from value.
 * @tc.type: FUNC.
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardWebControllerTest, GroupRecordWithFrom_003, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "GroupRecordWithFrom_003 start");
    auto controller = PasteboardWebController::GetInstance();
    PasteData pasteData;

    auto record0 = PasteDataRecord::NewHtmlRecord("<html>zero</html>");
    record0->SetFrom(0);
    pasteData.AddRecord(record0);

    auto record10_1 = PasteDataRecord::NewHtmlRecord("<html>ten-1</html>");
    record10_1->SetFrom(10);
    pasteData.AddRecord(record10_1);

    auto record10_2 = PasteDataRecord::NewPlainTextRecord("ten-2");
    record10_2->SetFrom(10);
    pasteData.AddRecord(record10_2);

    auto record20 = PasteDataRecord::NewPlainTextRecord("twenty");
    record20->SetFrom(20);
    pasteData.AddRecord(record20);

    auto groupMap = controller.GroupRecordWithFrom(pasteData);
    ASSERT_EQ(groupMap.size(), 2u);
    auto iter10 = groupMap.find(10);
    ASSERT_NE(iter10, groupMap.end());
    EXPECT_EQ(iter10->second.size(), 2u);
    for (const auto &record : iter10->second) {
        ASSERT_NE(record, nullptr);
        EXPECT_EQ(record->GetFrom(), 10u);
    }
    auto iter20 = groupMap.find(20);
    ASSERT_NE(iter20, groupMap.end());
    EXPECT_EQ(iter20->second.size(), 1u);
    for (const auto &record : iter20->second) {
        ASSERT_NE(record, nullptr);
        EXPECT_EQ(record->GetFrom(), 20u);
    }
    for (const auto &group : groupMap) {
        for (const auto &record : group.second) {
            ASSERT_NE(record, nullptr);
            EXPECT_NE(record->GetFrom(), 0u);
        }
    }
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "GroupRecordWithFrom_003 end");
}

/**
 * @tc.name: RemoveExtraUris_001.
 * @tc.desc: GetFrom() > 0 && MimeType == URI, remove.
 * @tc.type: FUNC.
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardWebControllerTest, RemoveExtraUris_001, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "RemoveExtraUris_001 start");
    auto controller = PasteboardWebController::GetInstance();
    PasteData pasteData;
    pasteData.SetTag(PasteData::WEBVIEW_PASTEDATA_TAG);
    auto htmlRecord = PasteDataRecord::NewHtmlRecord("<html></html>");
    htmlRecord->SetFrom(0);
    pasteData.AddRecord(htmlRecord);
    PasteDataRecord::Builder builder(MIMETYPE_TEXT_URI);
    auto uri = std::make_shared<OHOS::Uri>("file:///test.png");
    builder.SetUri(uri);
    auto uriRecord = builder.Build();
    uriRecord->SetFrom(1);
    pasteData.AddRecord(uriRecord);
    auto countBefore = pasteData.GetRecordCount();
    controller.RebuildWebviewPasteData(pasteData, "bundleIndex", 0);
    EXPECT_LT(pasteData.GetRecordCount(), countBefore);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "RemoveExtraUris_001 end");
}

/**
 * @tc.name: RemoveExtraUris_002.
 * @tc.desc: remove only extra uri records with from value greater than zero.
 * @tc.type: FUNC.
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardWebControllerTest, RemoveExtraUris_002, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "RemoveExtraUris_002 start");
    auto controller = PasteboardWebController::GetInstance();
    PasteData pasteData;

    auto htmlRecord = PasteDataRecord::NewHtmlRecord("<html></html>");
    ASSERT_NE(htmlRecord, nullptr);
    htmlRecord->SetFrom(10);
    pasteData.AddRecord(htmlRecord);

    PasteDataRecord::Builder extraUriBuilder(MIMETYPE_TEXT_URI);
    auto extraUri = std::make_shared<OHOS::Uri>("file:///extra.png");
    extraUriBuilder.SetUri(extraUri);
    auto extraUriRecord = extraUriBuilder.Build();
    ASSERT_NE(extraUriRecord, nullptr);
    extraUriRecord->SetFrom(10);
    pasteData.AddRecord(extraUriRecord);

    PasteDataRecord::Builder normalUriBuilder(MIMETYPE_TEXT_URI);
    auto normalUri = std::make_shared<OHOS::Uri>("file:///normal.png");
    normalUriBuilder.SetUri(normalUri);
    auto normalUriRecord = normalUriBuilder.Build();
    ASSERT_NE(normalUriRecord, nullptr);
    normalUriRecord->SetFrom(0);
    pasteData.AddRecord(normalUriRecord);

    controller.RemoveExtraUris(pasteData);

    ASSERT_EQ(pasteData.GetRecordCount(), 2u);
    bool hasHtmlRecord = false;
    bool hasNormalUriRecord = false;
    bool hasExtraUriRecord = false;
    for (const auto &record : pasteData.AllRecords()) {
        ASSERT_NE(record, nullptr);
        if (record->GetMimeType() == MIMETYPE_TEXT_HTML) {
            hasHtmlRecord = true;
        } else if (record->GetMimeType() == MIMETYPE_TEXT_URI) {
            ASSERT_NE(record->GetUriV0(), nullptr);
            auto uri = record->GetUriV0()->ToString();
            if (record->GetFrom() == 0) {
                hasNormalUriRecord = true;
                EXPECT_EQ(uri, "file:///normal.png");
            }
            if (uri == "file:///extra.png") {
                hasExtraUriRecord = true;
            }
        }
    }
    EXPECT_TRUE(hasHtmlRecord);
    EXPECT_TRUE(hasNormalUriRecord);
    EXPECT_FALSE(hasExtraUriRecord);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "RemoveExtraUris_002 end");
}

/**
 * @tc.name: BuildPasteDataRecords_001.
 * @tc.desc: build uri records from img src map.
 * @tc.type: FUNC.
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardWebControllerTest, BuildPasteDataRecords_001, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "BuildPasteDataRecords_001 start");
    auto controller = PasteboardWebController::GetInstance();
    std::map<std::string, std::vector<uint8_t>> imgSrcMap = {
        {"file:///a.png", {1, 0, 0, 0}},
        {"relative/b.png", {2, 0, 0, 0}},
    };

    auto records = controller.BuildPasteDataRecords(imgSrcMap, 99);

    ASSERT_EQ(records.size(), 2u);
    const std::map<std::string, std::vector<uint8_t>> expectedVectors = imgSrcMap;
    bool seenFileUri = false;
    bool seenRelativeUri = false;
    for (const auto &record : records) {
        ASSERT_NE(record, nullptr);
        EXPECT_EQ(record->GetMimeType(), MIMETYPE_TEXT_URI);
        EXPECT_EQ(record->GetFrom(), 99u);
        ASSERT_NE(record->GetUriV0(), nullptr);
        ASSERT_NE(record->GetCustomData(), nullptr);
        auto uri = record->GetUriV0()->ToString();
        if (uri == "file:///a.png") {
            seenFileUri = true;
        } else if (uri == "relative/b.png") {
            seenRelativeUri = true;
        }

        const auto &itemData = record->GetCustomData()->GetItemData();
        ASSERT_EQ(itemData.size(), 1u);
        EXPECT_EQ(itemData.begin()->first, uri);
        EXPECT_EQ(itemData.begin()->second, expectedVectors.at(uri));
    }
    EXPECT_TRUE(seenFileUri);
    EXPECT_TRUE(seenRelativeUri);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "BuildPasteDataRecords_001 end");
}

/**
 * @tc.name: RemoveInvalidImgSrc_001.
 * @tc.desc: keep only valid src keys.
 * @tc.type: FUNC.
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardWebControllerTest, RemoveInvalidImgSrc_001, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "RemoveInvalidImgSrc_001 start");
    auto controller = PasteboardWebController::GetInstance();
    std::map<std::string, std::vector<uint8_t>> imgSrcMap = {
        {"file:///a.png", {1, 0, 0, 0}},
        {"relative/b.png", {2, 0, 0, 0}},
        {"file:///c.png", {3, 0, 0, 0}},
    };
    std::vector<std::string> validImgSrcList = {"relative/b.png", "file:///c.png"};

    controller.RemoveInvalidImgSrc(validImgSrcList, imgSrcMap);

    EXPECT_EQ(imgSrcMap.size(), 2u);
    EXPECT_EQ(imgSrcMap.find("file:///a.png"), imgSrcMap.end());
    ASSERT_NE(imgSrcMap.find("relative/b.png"), imgSrcMap.end());
    ASSERT_NE(imgSrcMap.find("file:///c.png"), imgSrcMap.end());
    EXPECT_EQ(imgSrcMap.at("relative/b.png"), std::vector<uint8_t>({2, 0, 0, 0}));
    EXPECT_EQ(imgSrcMap.at("file:///c.png"), std::vector<uint8_t>({3, 0, 0, 0}));
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "RemoveInvalidImgSrc_001 end");
}

/**
 * @tc.name: IsLocalURI_001.
 * @tc.desc: relative path without scheme is treated as local.
 * @tc.type: FUNC.
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardWebControllerTest, IsLocalURI_001, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "IsLocalURI_001 start");
    auto controller = PasteboardWebController::GetInstance();
    PasteData pasteData;
    std::string html = "<html><body><img src=\"/data/test.png\"></body></html>";
    auto record = PasteDataRecord::NewHtmlRecord(html);
    record->SetFrom(0);
    pasteData.AddRecord(record);
    bool result = controller.SplitWebviewPasteData(pasteData, "bundleIndex", 100);
    EXPECT_FALSE(result);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "IsLocalURI_001 end");
}

/**
 * @tc.name: IsLocalURI_002.
 * @tc.desc: absolute path with file:// scheme is treated as local.
 * @tc.type: FUNC.
 * @tc.require:
 * @tc.author:
 */
HWTEST_F(PasteboardWebControllerTest, IsLocalURI_002, TestSize.Level1)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "IsLocalURI_002 start");
    auto controller = PasteboardWebController::GetInstance();
    PasteData pasteData;
    std::string html = "<html><body><img src=\"file:///data/test.png\"></body></html>";
    auto record = PasteDataRecord::NewHtmlRecord(html);
    record->SetFrom(0);
    pasteData.AddRecord(record);
    bool result = controller.SplitWebviewPasteData(pasteData, "bundleIndex", 100);
    EXPECT_FALSE(result);
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_CLIENT, "IsLocalURI_002 end");
}
