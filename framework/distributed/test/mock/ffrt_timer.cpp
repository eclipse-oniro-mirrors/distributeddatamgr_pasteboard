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

#include "ffrt/ffrt_utils.h"
#include "pasteboard_hilog.h"
namespace OHOS {
namespace MiscServices {
FFRTTimer::FFRTTimer() : queue_("ffrt_timer")
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "FFRTTimer::FFRTTimer");
}

FFRTTimer::FFRTTimer(const std::string &timer_name) : queue_(timer_name.c_str())
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "FFRTTimer::FFRTTimer timer_name");
}

FFRTTimer::~FFRTTimer()
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "FFRTTimer::~FFRTTimer");
}

void FFRTTimer::SetTimer(const std::string &timerId, FFRTTask &task, uint32_t delayMs)
{
    (void)timerId;
    (void)task;
    (void)delayMs;
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "FFRTTimer::SetTimer");
}

void FFRTTimer::CancelAllTimer()
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "FFRTTimer::CancelAllTimer");
}

void FFRTTimer::CancelTimer(const std::string &timerId)
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "FFRTTimer::CancelTimer");
}

uint32_t FFRTTimer::GetTaskId(const std::string &timerId)
{
    (void)timerId;
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "FFRTTimer::GetTaskId");
    return 0;
}

void FFRTTimer::CancelAllTimerInner()
{
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "FFRTTimer::CancelAllTimerInner");
}

void FFRTTimer::CancelTimerInner(const std::string &timerId)
{
    (void)timerId;
    PASTEBOARD_HILOGI(PASTEBOARD_MODULE_SERVICE, "FFRTTimer::CancelTimerInner");
}
}
}
