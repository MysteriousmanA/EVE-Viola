#include "features/quick_switch/quick_switch_service_impl.h"

#include "app/activation_coordinator.h"

#include <Qt>

#ifdef Q_OS_WIN

int QuickSwitchService::Impl::physicalModifiers() const
{
    int modifiers = 0;
    if (physicalKeys[VK_SHIFT] || physicalKeys[VK_LSHIFT] || physicalKeys[VK_RSHIFT]) {
        modifiers |= Qt::ShiftModifier;
    }
    if (physicalKeys[VK_CONTROL] || physicalKeys[VK_LCONTROL] || physicalKeys[VK_RCONTROL]) {
        modifiers |= Qt::ControlModifier;
    }
    if (physicalKeys[VK_MENU] || physicalKeys[VK_LMENU] || physicalKeys[VK_RMENU]) {
        modifiers |= Qt::AltModifier;
    }
    if (physicalKeys[VK_LWIN] || physicalKeys[VK_RWIN]) {
        modifiers |= Qt::MetaModifier;
    }
    return modifiers;
}

LRESULT QuickSwitchService::Impl::handleKeyboardEvent(WPARAM message, LPARAM parameter)
{
    const auto* key = reinterpret_cast<const KBDLLHOOKSTRUCT*>(parameter);
    if (key == nullptr || key->vkCode == 0 || key->vkCode >= 0xFF) {
        return CallNextHookEx(keyboardHookHandle, HC_ACTION, message, parameter);
    }

    const auto callNext = [this, message, parameter] {
        return CallNextHookEx(keyboardHookHandle, HC_ACTION, message, parameter);
    };
    if (key->dwExtraInfo == kTriggerSyntheticInputTag) {
        return callNext();
    }

    const bool keyDown = message == WM_KEYDOWN || message == WM_SYSKEYDOWN;
    const bool keyUp = message == WM_KEYUP || message == WM_SYSKEYUP;
    DWORD virtualKey = key->vkCode;
    const bool extended = (key->flags & LLKHF_EXTENDED) != 0;
    if (virtualKey == VK_SHIFT || virtualKey == VK_CONTROL || virtualKey == VK_MENU) {
        UINT scanCode = key->scanCode;
        if (extended) {
            scanCode |= 0xE000;
        }
        const UINT sidedKey = MapVirtualKeyW(scanCode, MAPVK_VSC_TO_VK_EX);
        if (sidedKey != 0) {
            virtualKey = sidedKey;
        }
    }
    const bool keyExtended = extended;
    const std::size_t index = static_cast<std::size_t>(
        virtualKey * 2 + (keyExtended ? 1 : 0));
    KeyState& state = keyStates[index];
    const bool injected = (key->flags & LLKHF_INJECTED) != 0;
    if (injected && (state == KeyState::TriggerPending || state == KeyState::LogicPassedThrough)) {
        return callNext();
    }
    // Track every key before shortcut/capture handling can consume the event.
    // Auto-repeat must not add another held key to the shared input count.
    bool& pressed = keyboardPressedStates[index];
    if (keyDown && !pressed) {
        pressed = true;
        activation.noteInputPressed();
    } else if (keyUp && pressed) {
        pressed = false;
        activation.noteInputReleased();
    }

    if (!injected && (keyDown || keyUp)) {
        physicalKeys[virtualKey] = keyDown;
    }
    // Decide on the first down only. Preserve pass-through for repeats and up,
    // even if modifiers, focus or bindings change while the key is held.
    if (keyDown && !injected && state == KeyState::Up
        && !captureArmed.load(std::memory_order_acquire)) {
        const auto bindings = logicBindings.load(std::memory_order_acquire);
        if (bindings && !bindings->isEmpty()) {
            const LogicChord chord{static_cast<int>(index), physicalModifiers()};
            const auto shortcut = bindings->constFind(chord);
            if (shortcut != bindings->cend()) {
                state = KeyState::LogicPassedThrough;
                if (const HWND foreground = foregroundEveWindow()) {
                    postLogicShortcut(chord, *shortcut, foreground);
                }
                return callNext();
            }
        }
    }

    if (const auto triggerResult = processTriggerKeyboardEvent(
            virtualKey, keyExtended, index, keyDown, keyUp, injected, message, parameter)) {
        return *triggerResult;
    }

    const int direction = keyboardDirection(index);
    return processInputEvent(
        direction,
        state,
        keyDown,
        keyUp,
        keyboardHookHandle,
        message,
        parameter,
        static_cast<int>(virtualKey),
        keyExtended,
        -1,
        !injected);
}

void QuickSwitchService::Impl::releaseTrackedKeyboardKeys() noexcept
{
    physicalKeys.fill(false);
    for (bool& pressed : keyboardPressedStates) {
        if (pressed) {
            pressed = false;
            activation.noteInputReleased();
        }
    }
}

#endif
