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

#ifndef UTILS_H
#define UTILS_H
namespace OHOS::MiscServices {
class UtilsInterface {
public:
    UtilsInterface() {}
    virtual ~UtilsInterface() {}
    virtual int32_t GetCurrentAccountId();
};

class UtilsMock : public UtilsInterface {
public:
    static UtilsMock* GetUtilsInterface()
        {
            return mock.load();
        }
        UtilsMock()
        {
            mock = this;
        }
        ~UtilsMock() {}
        MOCK_METHOD(int32_t, GetCurrentAccountId, (), (override));
private:
    static inline std::atomic<UtilsMock*> mock = nullptr;
};

class Utils {
public:
    static constexpr int32_t ERROR_USERID = -1;
    static int32_t GetCurrentAccountId()
    {
        auto utilsInterface = UtilsMock::GetUtilsInterface();
        if (utilsInterface == nullptr) {
            return ERROR_USERID;
        }
        return utilsInterface->GetCurrentAccountId();
    }
};
}
#endif // UTILS_H