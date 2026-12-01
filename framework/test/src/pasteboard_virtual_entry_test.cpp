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

#include <gtest/gtest.h>

#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include "pasteboard_hilog.h"
#include "pasteboard_virtual_entry.h"

namespace OHOS::MiscServices {
using namespace testing::ext;

namespace {
constexpr uint32_t HUGE_LEN = 0xFFFFFFFF;
constexpr int64_t TEST_MODIFY_TIME = 100;

template <typename T>
void AppendPod(std::vector<uint8_t> &blob, T val)
{
    const auto *bytes = reinterpret_cast<const uint8_t *>(&val);
    blob.insert(blob.end(), bytes, bytes + sizeof(T));
}

void AppendString(std::vector<uint8_t> &blob, const std::string &val)
{
    AppendPod<uint32_t>(blob, static_cast<uint32_t>(val.size()));
    blob.insert(blob.end(), val.begin(), val.end());
}

void AppendNode(std::vector<uint8_t> &blob, const std::string &id, const std::string &name,
    int32_t type, int64_t size, int64_t modifyTime, uint32_t childCount)
{
    AppendString(blob, id);
    AppendString(blob, name);
    AppendPod(blob, type);
    AppendPod(blob, size);
    AppendPod(blob, modifyTime);
    AppendPod(blob, childCount);
}

FuseNode BuildFileNode(const std::string &id, const std::string &name, int64_t size)
{
    FuseNode node;
    node.id = id;
    node.name = name;
    node.type = 0;
    node.size = size;
    node.modifyTime = TEST_MODIFY_TIME;
    return node;
}

FuseNode BuildDirNode(const std::string &name)
{
    FuseNode node;
    node.name = name;
    node.type = 1;
    node.size = -1;
    node.modifyTime = TEST_MODIFY_TIME;
    return node;
}

std::vector<uint8_t> BuildFileBlob(const std::string &id, const std::string &name,
    int64_t size = 10)
{
    std::vector<uint8_t> blob;
    AppendNode(blob, id, name, 0, size, TEST_MODIFY_TIME, 0);
    return blob;
}

std::vector<uint8_t> BuildDirBlob(const std::string &name)
{
    std::vector<uint8_t> blob;
    AppendNode(blob, "", name, 1, -1, TEST_MODIFY_TIME, 0);
    return blob;
}
} // namespace

class PasteboardVirtualEntryTest : public testing::Test {
public:
    static void SetUpTestCase(void) {}
    static void TearDownTestCase(void) {}
    void SetUp() {}
    void TearDown() {}
};

HWTEST_F(PasteboardVirtualEntryTest, RoundTripTest001, TestSize.Level1)
{
    FuseNode root = BuildDirNode("rootdir");
    root.recordId = 7;
    FuseNode file = BuildFileNode("f1", "a.txt", 100);
    FuseNode sub = BuildDirNode("sub");
    sub.children.push_back(BuildFileNode("f2", "b.txt", 200));
    root.children.push_back(file);
    root.children.push_back(sub);

    auto blob = SerializeTree(root);
    auto back = DeserializeTree(blob);
    ASSERT_NE(back, nullptr);
    EXPECT_EQ(back->name, "rootdir");
    EXPECT_EQ(back->type, 1);
    EXPECT_EQ(back->size, -1);
    EXPECT_EQ(back->recordId, 0u);
    ASSERT_EQ(back->children.size(), 2u);
    EXPECT_EQ(back->children[0].id, "f1");
    EXPECT_EQ(back->children[0].name, "a.txt");
    EXPECT_EQ(back->children[0].type, 0);
    EXPECT_EQ(back->children[0].size, 100);
    ASSERT_EQ(back->children[1].children.size(), 1u);
    EXPECT_EQ(back->children[1].children[0].id, "f2");
    EXPECT_EQ(back->children[1].children[0].size, 200);
    auto reserialized = SerializeTree(*back);
    EXPECT_EQ(reserialized, blob);
}

HWTEST_F(PasteboardVirtualEntryTest, RejectTrailingBytesTest002, TestSize.Level1)
{
    auto blob = BuildFileBlob("f1", "a.txt");
    blob.push_back(0x00);
    EXPECT_EQ(DeserializeTree(blob), nullptr);
}

HWTEST_F(PasteboardVirtualEntryTest, RejectHugeStringLengthTest003, TestSize.Level1)
{
    std::vector<uint8_t> blob;
    AppendPod<uint32_t>(blob, HUGE_LEN);
    EXPECT_EQ(DeserializeTree(blob), nullptr);

    std::vector<uint8_t> blob2;
    AppendPod<uint32_t>(blob2, 0x10000);
    AppendNode(blob2, "", "dir", 1, -1, 100, 0);
    EXPECT_EQ(DeserializeTree(blob2), nullptr);
}

HWTEST_F(PasteboardVirtualEntryTest, RejectInvalidFileNameTest004, TestSize.Level1)
{
    EXPECT_EQ(DeserializeTree(BuildFileBlob("f1", "a/b")), nullptr);
    EXPECT_EQ(DeserializeTree(BuildFileBlob("f1", "a\\b")), nullptr);
    EXPECT_EQ(DeserializeTree(BuildFileBlob("f1", "..")), nullptr);
    EXPECT_EQ(DeserializeTree(BuildFileBlob("f1", ".")), nullptr);
    EXPECT_EQ(DeserializeTree(BuildFileBlob("f1", "")), nullptr);
    std::string longName(256, 'a');
    EXPECT_EQ(DeserializeTree(BuildFileBlob("f1", longName)), nullptr);
}

HWTEST_F(PasteboardVirtualEntryTest, RejectInvalidFileIdTest005, TestSize.Level1)
{
    EXPECT_EQ(DeserializeTree(BuildFileBlob("", "a.txt")), nullptr);
    EXPECT_EQ(DeserializeTree(BuildFileBlob("a/b", "a.txt")), nullptr);
    std::string longId(1025, 'a');
    EXPECT_EQ(DeserializeTree(BuildFileBlob(longId, "a.txt")), nullptr);
    std::string longId2(1025, 'a');
    std::vector<uint8_t> dirBlob;
    AppendNode(dirBlob, longId2, "dir", 1, -1, 100, 0);
    EXPECT_EQ(DeserializeTree(dirBlob), nullptr);
}

HWTEST_F(PasteboardVirtualEntryTest, RejectBadTypeOrSizeTest006, TestSize.Level1)
{
    std::vector<uint8_t> blob;
    AppendNode(blob, "f1", "a.txt", 2, 10, 100, 0);
    EXPECT_EQ(DeserializeTree(blob), nullptr);

    EXPECT_EQ(DeserializeTree(BuildFileBlob("f1", "a.txt", -1)), nullptr);
    EXPECT_NE(DeserializeTree(BuildDirBlob("dir")), nullptr);
}

HWTEST_F(PasteboardVirtualEntryTest, RejectChildCountBudgetTest007, TestSize.Level1)
{
    std::vector<uint8_t> blob;
    AppendNode(blob, "", "dir", 1, -1, 100, MAX_VIRTUAL_FILE_COUNT);
    EXPECT_EQ(DeserializeTree(blob), nullptr);

    std::vector<uint8_t> chainBlob;
    AppendNode(chainBlob, "", "root", 1, -1, 100, 4000);
    AppendNode(chainBlob, "", "child", 1, -1, 100, 4000);
    EXPECT_EQ(DeserializeTree(chainBlob), nullptr);
}

HWTEST_F(PasteboardVirtualEntryTest, ManyChildrenRoundTripTest008, TestSize.Level1)
{
    FuseNode root = BuildDirNode("root");
    for (uint32_t i = 0; i < 100; ++i) {
        root.children.push_back(BuildFileNode("id" + std::to_string(i), "f" + std::to_string(i), i));
    }
    auto blob = SerializeTree(root);
    auto back = DeserializeTree(blob);
    ASSERT_NE(back, nullptr);
    ASSERT_EQ(back->children.size(), 100u);
    EXPECT_EQ(back->children[99].id, "id99");
    EXPECT_EQ(back->children[99].size, 99);
}

HWTEST_F(PasteboardVirtualEntryTest, NodeCountLimitTest009, TestSize.Level1)
{
    constexpr uint32_t maxNodes = 4096;
    FuseNode root = BuildDirNode("root");
    for (uint32_t i = 0; i < maxNodes - 1; ++i) {
        root.children.push_back(BuildFileNode("i" + std::to_string(i), "f" + std::to_string(i), 0));
    }
    auto blob = SerializeTree(root);
    EXPECT_NE(DeserializeTree(blob), nullptr);

    root.children.push_back(BuildFileNode("last", "last", 0));
    blob = SerializeTree(root);
    EXPECT_EQ(DeserializeTree(blob), nullptr);
}

HWTEST_F(PasteboardVirtualEntryTest, DepthLimitTest010, TestSize.Level1)
{
    constexpr uint32_t maxDepth = 64;
    auto wrap = [](FuseNode inner, uint32_t levels) {
        for (uint32_t i = 0; i < levels; ++i) {
            FuseNode dir = BuildDirNode("d" + std::to_string(i));
            dir.children.push_back(std::move(inner));
            inner = std::move(dir);
        }
        return inner;
    };
    FuseNode ok = wrap(BuildFileNode("leaf", "leaf.txt", 1), maxDepth);
    EXPECT_NE(DeserializeTree(SerializeTree(ok)), nullptr);

    FuseNode deep = wrap(BuildFileNode("leaf", "leaf.txt", 1), maxDepth + 1);
    EXPECT_EQ(DeserializeTree(SerializeTree(deep)), nullptr);
}

HWTEST_F(PasteboardVirtualEntryTest, TruncatedBlobTest011, TestSize.Level1)
{
    FuseNode root = BuildDirNode("root");
    root.children.push_back(BuildFileNode("f1", "a.txt", 5));
    auto blob = SerializeTree(root);
    for (size_t cut = 1; cut < blob.size(); ++cut) {
        std::vector<uint8_t> truncated(blob.begin(), blob.begin() + cut);
        EXPECT_EQ(DeserializeTree(truncated), nullptr) << "cut at " << cut;
    }
}

HWTEST_F(PasteboardVirtualEntryTest, EmptyBlobTest012, TestSize.Level1)
{
    std::vector<uint8_t> blob;
    EXPECT_EQ(DeserializeTree(blob), nullptr);
}
} // namespace OHOS::MiscServices
