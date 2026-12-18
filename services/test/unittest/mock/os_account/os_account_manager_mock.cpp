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

#include "os_account_manager.h"

namespace OHOS {
namespace AccountSA {
// Link-time override for unit tests: RegisterClientDeathObserver resolves the caller userId via
// OsAccountManager::GetForegroundOsAccountLocalId, which requires the account service. The mock
// keeps tests deterministic and runnable without the service.
ErrCode OsAccountManager::GetForegroundOsAccountLocalId(const uint64_t displayId, int32_t &localId)
{
    (void)displayId;
    localId = 100;
    return ERR_OK;
}
} // namespace AccountSA
} // namespace OHOS
