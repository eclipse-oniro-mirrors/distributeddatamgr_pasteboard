/*
 * Copyright (c) 2022-2023 Huawei Device Co., Ltd.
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
#include "utils.h"
#include "ohos_account_kits.h"
#include "os_account_manager.h"
#include "pasteboard_hilog.h"
#include "securec.h"

namespace OHOS::MiscServices {
std::atomic<uint32_t> Utils::index_ = 0;
constexpr size_t FRAME_NUMBER_MAX_LEN = 3;

std::string Utils::GetStoreEventKey(const std::string &deviceId, bool isRequest)
{
    std::string key = isRequest ? REQUEST_PREFIX : RESPONSE_PREFIX;
    key.append(SPLIT)
        .append(deviceId);
    return key;
}

// DATA_peerNetworkId_seqId_frameNum_frameId
std::string Utils::GetDataKey(const Event &event, uint32_t frame)
{
    std::string dataKey = DATA_PREFIX;
    dataKey.append(SPLIT)
        .append(event.deviceId)
        .append(SPLIT)
        .append(std::to_string(event.seqId))
        .append(SPLIT)
        .append(std::to_string(event.frameNum))
        .append(SPLIT)
        .append(std::to_string(frame));
    return dataKey;
}

// DATA_peerNetworkId_seqId
std::string Utils::GetDataPrefix(const Event &event)
{
    std::string dataKey = DATA_PREFIX;
    dataKey.append(SPLIT)
        .append(event.deviceId)
        .append(SPLIT)
        .append(std::to_string(event.seqId));
    return dataKey;
}

// ENTRY_peerNetworkId_seqId_recordId_utdId_frameNum_frameId
std::string Utils::GetEntryKey(const Event &event, uint32_t recordId, const std::string &utdId, uint32_t frame)
{
    std::string dataKey = ENTRY_PREFIX;
    dataKey.append(SPLIT)
        .append(event.deviceId)
        .append(SPLIT)
        .append(std::to_string(event.seqId))
        .append(SPLIT)
        .append(std::to_string(recordId))
        .append(SPLIT)
        .append(utdId)
        .append(SPLIT)
        .append(std::to_string(event.frameNum))
        .append(SPLIT)
        .append(std::to_string(frame));
    return dataKey;
}

// ENTRY_peerNetworkId_seqId_recordId_utdId
std::string Utils::GetEntryPrefix(const Event &event, uint32_t recordId, const std::string &utdId)
{
    std::string dataKey = ENTRY_PREFIX;
    dataKey.append(SPLIT)
        .append(event.deviceId)
        .append(SPLIT)
        .append(std::to_string(event.seqId))
        .append(SPLIT)
        .append(std::to_string(recordId))
        .append(SPLIT)
        .append(utdId);
    return dataKey;
}

bool Utils::IsDigit(const std::string &s)
{
    for (char c : s) {
        if (!isdigit(c)) {
            return false;
        }
    }
    return true;
}

int Utils::GetFrameNumFromDataKey(const std::string &key)
{
    auto values = Split(key, SPLIT);
    if (values.size() > FRAME_NUMBER_INDEX) {
        if (values[FRAME_NUMBER_INDEX].length() > 0 &&
            values[FRAME_NUMBER_INDEX].length() <= FRAME_NUMBER_MAX_LEN && IsDigit(values[FRAME_NUMBER_INDEX])) {
            return std::atoi(values[FRAME_NUMBER_INDEX].c_str());
        }
    }
    return 0;
}

std::vector<std::string> Utils::Split(const std::string &source, const std::string &pattern)
{
    std::vector<std::string> values;
    size_t pos = 0;
    size_t nextPos = 0;
    size_t patternSize = pattern.size();
    while (nextPos != std::string::npos) {
        nextPos = source.find(pattern, pos);
        if (nextPos == pos) {
            pos = pos + patternSize;
            continue;
        }
        values.push_back(source.substr(pos, nextPos - pos));
        PASTEBOARD_CHECK_AND_RETURN_RET_LOGD(nextPos != std::string::npos && SIZE_MAX - patternSize >= nextPos,
            values, PASTEBOARD_MODULE_COMMON, "Overflow error");
        pos = nextPos + patternSize;
    }
    return values;
}

std::string Utils::GetAllDataPrefix(const Utils::Event &event)
{
    std::string evtKey = std::string(DATA_PREFIX).append(SPLIT).append(event.deviceId);
    return evtKey;
}

std::vector<Utils::Entry> Utils::Marshal(const Event &event, const std::vector<uint8_t> &data)
{
    std::vector<Entry> entries(event.frameNum);
    size_t remain = data.size();
    size_t offset = 0;
    for (uint8_t i = 0; i < event.frameNum; ++i) {
        Entry &entry = entries[i];
        entry.key = GetDataKey(event, i);
        size_t pkgLen = std::min(remain, MAX_VALUE_SIZE);
        entry.value = std::vector<uint8_t>(data.begin() + offset, data.begin() + offset + pkgLen);
        offset += pkgLen;
        remain -= pkgLen;
    }
    return entries;
}

std::vector<Utils::Entry> Utils::Marshal(const Event &event, uint32_t recordId, const std::string &utdId,
    const std::vector<uint8_t> &data)
{
    std::vector<Entry> entries(event.frameNum);
    size_t remain = data.size();
    size_t offset = 0;
    for (uint8_t i = 0; i < event.frameNum; ++i) {
        Entry &entry = entries[i];
        entry.key = GetEntryKey(event, recordId, utdId, i);
        size_t pkgLen = std::min(remain, MAX_VALUE_SIZE);
        entry.value = std::vector<uint8_t>(data.begin() + offset, data.begin() + offset + pkgLen);
        offset += pkgLen;
        remain -= pkgLen;
    }
    return entries;
}

std::vector<uint8_t> Utils::Unmarshal(std::vector<Entry> &entries)
{
    std::vector<uint8_t> rawData(0);
    rawData.reserve(entries.size() * MAX_VALUE_SIZE);
    SortEntries(entries);
    for (auto &entry : entries) {
        rawData.insert(rawData.end(), entry.value.Data().begin(), entry.value.Data().end());
    }
    return rawData;
}

void Utils::SortEntries(std::vector<Entry> &entries)
{
    auto cmp = [](const Entry& curr, const Entry& prev) -> bool {
        if (curr.key.Data().size() < prev.key.Data().size()) {
            return true;
        } else if (curr.key.Data().size() > prev.key.Data().size()) {
            return false;
        } else {
            std::string currStr(curr.key.Data().begin(), curr.key.Data().end());
            std::string prevStr(prev.key.Data().begin(), prev.key.Data().end());
            return currStr < prevStr;
        }
    };
    std::sort(entries.begin(), entries.end(), cmp);
}

bool Utils::Encode(const SendInfoBrief& sendInfoBrief, uint8_t *buf)
{
    auto timeStamp = sendInfoBrief.seqId;
    auto size =  sizeof(timeStamp) + sizeof(sendInfoBrief.dataDescription) + sizeof(sendInfoBrief.dataSize) +
        sizeof(sendInfoBrief.version) + sizeof(sendInfoBrief.accountHash);
    size_t offset = 0;
    bool ret = true;
    ret = ret && Write(buf, size, offset, timeStamp);
    ret = ret && Write(buf, size, offset, sendInfoBrief.dataDescription);
    ret = ret && Write(buf, size, offset, sendInfoBrief.dataSize);
    ret = ret && Write(buf, size, offset, sendInfoBrief.version);
    ret = ret && Write(buf, size, offset, sendInfoBrief.accountHash);
    return ret;
}

bool Utils::Decode(SendInfoBrief& sendInfoBrief, const uint8_t *buf, uint32_t dataLen)
{
    size_t offset = 0;
    auto size =  sizeof(sendInfoBrief.seqId) + sizeof(sendInfoBrief.dataDescription) + sizeof(sendInfoBrief.dataSize) +
        sizeof(sendInfoBrief.version) + sizeof(sendInfoBrief.accountHash);
    bool ret = true;
    ret = ret && Read(buf, size, offset, sendInfoBrief.seqId);
    ret = ret && Read(buf, size, offset, sendInfoBrief.dataDescription);
    if (dataLen >= ClipPara::MessageLen::LENGTH_DEFAULT) {
        ret = ret && Read(buf, size, offset, sendInfoBrief.dataSize);
        ret = ret && Read(buf, size, offset, sendInfoBrief.version);
        ret = ret && Read(buf, size, offset, sendInfoBrief.accountHash);
        return ret;
    }
    if (dataLen == ClipPara::MessageLen::LENGTH_FIVE) {
        ret = ret && Read(buf, size, offset, sendInfoBrief.dataSize);
        ret = ret && Read(buf, size, offset, sendInfoBrief.version);
        sendInfoBrief.accountHash = 0;
        return ret;
    }
    if (dataLen == ClipPara::MessageLen::LENGTH_FOUR) {
        ret = ret && Read(buf, size, offset, sendInfoBrief.dataSize);
        sendInfoBrief.version = ClipPlugin::InfoType::DEFAULT;
        sendInfoBrief.accountHash = 0;
        return ret;
    }
    if (dataLen == ClipPara::MessageLen::LENGTH_THREE) {
        sendInfoBrief.dataSize = MIN_LOCAL_CAPACITY;
        sendInfoBrief.version = ClipPlugin::InfoType::DEFAULT;
        sendInfoBrief.accountHash = 0;
        return ret;
    }
    return false;
}

bool Utils::Write(uint8_t *buf, size_t size, size_t &offset, uint8_t value)
{
    if (offset + sizeof(value) > size) {
        return false;
    }
    *(buf + offset) = value;
    offset += sizeof(value);
    return true;
}

bool Utils::Write(uint8_t *buf, size_t size, size_t &offset, uint16_t value)
{
    if (offset + sizeof(value) > size) {
        return false;
    }
    auto tmp = buf + offset;
    *tmp++ = value & 0xFF;
    // Shift the upper bits right by 8 bits.
    *tmp++ = (value >> 8) & 0xFF;
    offset += sizeof(value);
    return true;
}

bool Utils::Read(const uint8_t *buf, size_t size, size_t &offset, uint16_t &value)
{
    if (offset + sizeof(value) > size) {
        return false;
    }
    auto low = buf + offset;
    auto high = buf + offset + 1;
    // Shift the upper bits right by 8 bits.
    value = (*low) | ((*high) << 8);
    offset += sizeof(value);
    return true;
}

bool Utils::Read(const uint8_t *buf, size_t size, size_t &offset, uint8_t &value)
{
    if (offset + sizeof(value) > size) {
        return false;
    }
    value = *(buf + offset);
    offset += sizeof(value);
    return true;
}

std::string Utils::AnonymousDeviceId(std::string deviceId)
{
    constexpr uint32_t DEVICE_ID_MIN_LEN = 10;
    constexpr uint32_t HALF = DEVICE_ID_MIN_LEN / 2;
    if (deviceId.empty() || deviceId.length() < DEVICE_ID_MIN_LEN) {
        return "unknown";
    }
    return deviceId.substr(0, HALF) + "**" + deviceId.substr(deviceId.length() - HALF);
}

int32_t Utils::GetCurrentAccountId()
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "query active user start");
    std::vector<int32_t> accountIds;
    auto ret = AccountSA::OsAccountManager::QueryActiveOsAccountIds(accountIds);
    if (ret != ERR_OK || accountIds.empty()) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "query active user failed errCode=%{public}d", ret);
        return ERROR_USERID;
    }
    return accountIds.front();
}

int64_t Utils::GetTimeMsByClockId(clockid_t clockId)
{
    struct timespec tv = { 0 };
    if (clock_gettime(clockId, &tv) < 0) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "clock_gettime failed,");
        return 0;
    }
    return tv.tv_sec * MILLI_TO_SEC + tv.tv_nsec / NANO_TO_MILLI;
}

int64_t Utils::GetBootTimeMs(void)
{
    return GetTimeMsByClockId(CLOCK_BOOTTIME);
}

int64_t Utils::GetBootTimeSeconds(void)
{
    return GetTimeMsByClockId(CLOCK_BOOTTIME) / MILLI_TO_SEC;
}

uint16_t Utils::GetAccountHashByUserId(int32_t userId)
{
    constexpr size_t HB_SHORT_ACCOUNT_HASH_LEN = 2;
    constexpr size_t HB_SHORT_ACCOUNT_HASH_BYTE_LEN = HB_SHORT_ACCOUNT_HASH_LEN * 2;
    constexpr uint8_t HEX_BASE = 10;
    constexpr uint8_t BITS_PER_NIBBLE = 4;
    constexpr uint8_t BITS_PER_BYTE = 8;
    AccountSA::OhosAccountInfo info;
    auto ret = AccountSA::OhosAccountKits::GetInstance().GetOsAccountDistributedInfo(userId, info);
    if (ret != ERR_OK) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "GetOsAccountDistributedInfo failed, ret=%{public}d", ret);
        return 0;
    }
    if (info.uid_.length() < HB_SHORT_ACCOUNT_HASH_BYTE_LEN) {
        PASTEBOARD_HILOGE(PASTEBOARD_MODULE_SERVICE, "uid_ too short, length=%{public}zu", info.uid_.length());
        return 0;
    }
    uint16_t accountHash = 0;
    for (size_t i = 0; i < HB_SHORT_ACCOUNT_HASH_BYTE_LEN; i++) {
        char c = info.uid_[i];
        uint8_t nibble = 0;
        if (c >= '0' && c <= '9') {
            nibble = c - '0';
        } else if (c >= 'a' && c <= 'f') {
            nibble = c - 'a' + HEX_BASE;
        } else if (c >= 'A' && c <= 'F') {
            nibble = c - 'A' + HEX_BASE;
        }
        accountHash = (accountHash << BITS_PER_NIBBLE) | nibble;
    }
    return accountHash;
}

void Utils::FillUidHash(uint8_t* uidHash, uint16_t accountHash)
{
    constexpr uint8_t BITS_PER_BYTE = 8;
    if (uidHash == nullptr) {
        return;
    }
    uidHash[0] = (accountHash >> BITS_PER_BYTE) & 0xFF;
    uidHash[1] = accountHash & 0xFF;
}

uint16_t Utils::ExtractAccountHash(const uint8_t* uidHash)
{
    constexpr uint8_t BITS_PER_BYTE = 8;
    if (uidHash == nullptr) {
        return 0;
    }
    return (static_cast<uint16_t>(uidHash[0]) << BITS_PER_BYTE) | static_cast<uint16_t>(uidHash[1]);
}
} // namespace OHOS::MiscServices
