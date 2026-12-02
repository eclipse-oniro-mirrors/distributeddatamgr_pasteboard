/*
 * Copyright (c) 2025 Huawei Device Co., Ltd.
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

#ifndef PASTEBOARD_OS_ACCOUNT_MOCK_H
#define PASTEBOARD_OS_ACCOUNT_MOCK_H
#include <gmock/gmock.h>
#include "os_account.h"
#include "os_account_manager.h"

namespace OHOS {
namespace AccountSA {

class PasteboardOsAccount {
public:
    PasteboardOsAccount() = default;
    virtual ~PasteboardOsAccount() = default;
    virtual ErrCode IsOsAccountDeactivating(const int id, bool &isDeactivating) = 0;
    static inline std::shared_ptr<PasteboardOsAccount> pasteboardOsAccount = nullptr;
};

class OsAccountMock : public PasteboardOsAccount {
public:
    MOCK_METHOD(ErrCode, IsOsAccountDeactivating, (const int, bool &));
};
}  // namespace AccountSA
}  // namespace OHOS
#endif // PASTEBOARD_OS_ACCOUNT_MOCK_H