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

#ifndef INPUT_EVENT_CALLBACK_H
#define INPUT_EVENT_CALLBACK_H

#include <map>
#include <memory>
#include <shared_mutex>

#include "common/block_object.h"
#include "input_manager.h"

namespace OHOS::MiscServices {
class PasteboardService;

class InputEventCallback : public MMI::IInputEventConsumer {
public:
    enum InputType : int32_t {
        INPUTTYPE_PASTE = 0,
        INPUTTYPE_PRESYNC,
    };
    InputEventCallback(int32_t inputType = INPUTTYPE_PASTE, PasteboardService *pasteboardService = nullptr)
        : inputType_(inputType), pasteboardService_(pasteboardService) {};
    void OnInputEvent(std::shared_ptr<MMI::KeyEvent> keyEvent) const override;
    void OnInputEvent(std::shared_ptr<MMI::PointerEvent> pointerEvent) const override;
    void OnInputEvent(std::shared_ptr<MMI::AxisEvent> axisEvent) const override;
    void OnKeyInputEventForPaste(std::shared_ptr<MMI::KeyEvent> keyEvent) const;
    bool IsCtrlVProcess(uint32_t callingPid, bool isFocused);
    void Clear();

private:
    static constexpr uint32_t WAIT_TIME_OUT = 100;
    mutable int32_t windowPid_ = -1;
    mutable uint64_t actionTime_ = 0;
    mutable std::shared_mutex inputEventMutex_;
    mutable std::shared_mutex blockMapMutex_;
    mutable std::map<uint32_t, std::shared_ptr<BlockObject<int32_t>>> blockMap_;
    int32_t inputType_ = INPUTTYPE_PASTE;
    PasteboardService *pasteboardService_ = nullptr;
};
} // namespace OHOS::MiscServices
#endif // INPUT_EVENT_CALLBACK_H
