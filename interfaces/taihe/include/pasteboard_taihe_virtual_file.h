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

#ifndef PASTEBOARD_TAIHE_VIRTUAL_FILE_H
#define PASTEBOARD_TAIHE_VIRTUAL_FILE_H

#include <cstdint>
#include <map>
#include <memory>
#include <string>

#include "ipasteboard_fuse_getter.h"
#include "ohos.pasteboard.pasteboard.VirtualFileInfo.proj.1.hpp"
#include "paste_data_entry.h"

namespace OHOS {
namespace MiscServices {
class PasteData;

inline constexpr const char *VIRTUAL_FILE_UTD = "general.virtual-file";
inline constexpr const char *VIRTUAL_FILE_MIMETYPE = "text/uri";

std::map<uint32_t, OHOS::sptr<IPasteboardFuseGetter>> CollectFuseGetters(const PasteData &pasteData);
bool BuildVirtualFileEntry(const std::string &mimeType,
    const ::ohos::pasteboard::pasteboard::VirtualFileInfo &vfi,
    std::shared_ptr<PasteDataEntry> &entry, OHOS::sptr<IPasteboardFuseGetter> &fuseGetter);
} // namespace MiscServices
} // namespace OHOS
#endif // PASTEBOARD_TAIHE_VIRTUAL_FILE_H
