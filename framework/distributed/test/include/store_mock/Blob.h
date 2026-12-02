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

#ifndef BLOB_H
#define BLOB_H
#include <string>
#include <cstdint>
#include <cstddef>
#include <memory>

namespace OHOS::DistributedKv {
class Blob {
public:
    /**
     * @brief Constructor.
     */
    Blob();

    /**
     * @brief Destructor.
     */
    ~Blob() = default;

    /**
     * @brief Copy constructor for Blob.
     */
    Blob(const Blob &blob);

    /**
     * @brief Operator =.
     */
    Blob &operator=(const Blob &blob);

    /**
     * @brief Move constructor for Blob.
     */
    Blob(Blob &&blob);

    /**
     * @brief Operator =.
     */
    Blob &operator=(Blob &&blob);

    /**
     * @brief Construct a Blob use std::string.
    */
    Blob(const std::string &str);

    /**
     * @brief Operator =.
     */
    Blob &operator=(const std::string &str);

    /**
     * @brief Construct a Blob use char pointer and len.
    */
    Blob(const char *str, size_t n);

    /**
     * @brief Construct a Blob use char pointer.
    */
    Blob(const char *str);

    /**
     * @brief Operator =.
     */
    Blob &operator=(const char *str);

    /**
     * @brief Construct a Blob use std::vector<uint8_t>.
    */
    Blob(const std::vector<uint8_t> &bytes);

    /**
     * @brief Construct a Blob use std::vector<uint8_t>.
    */
    Blob(std::vector<uint8_t> &&bytes);
    std::string ToString() const;
    size_t Size() const;

    const std::vector<uint8_t> &Data() const;

    bool StartsWith(const Blob &blob) const;
private:
    std::vector<uint8_t> blob_;
};
} // namespace DistributedKv
# endif //BLOB_H