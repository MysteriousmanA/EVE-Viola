#include "features/quick_switch/quick_switch_service_impl.h"

bool QuickSwitchService::isTriggerSwitchHoldActive(quint64 sessionId) const
{
#ifdef Q_OS_WIN
    return sessionId != 0
        && impl_->activeTriggerSession.load(std::memory_order_acquire) == sessionId;
#else
    Q_UNUSED(sessionId);
    return false;
#endif
}

#ifdef Q_OS_WIN

void QuickSwitchService::Impl::beginTriggerHold(std::size_t index, HWND foreground)
{
    const quint64 sessionId = nextTriggerSessionId++;
    keyStates[index] = KeyState::TriggerPending;
    triggerHolds[index] = {
        sessionId, foreground, std::chrono::steady_clock::now(), keyboardDirection(index)};
    activeTriggerSession.store(sessionId, std::memory_order_release);
    if (captureArmed.load(std::memory_order_acquire)
        || triggerSwitchKeyIndex.load(std::memory_order_acquire) != static_cast<int>(index)) {
        activeTriggerSession.store(0, std::memory_order_release);
    }
    postTriggerHoldStarted(sessionId, foreground);
}

bool QuickSwitchService::Impl::finishTriggerHold(
    const TriggerHold& hold, bool heldLongEnough, bool foregroundStillMatches, bool cancelled)
{
    const bool tap = !heldLongEnough && foregroundStillMatches && !cancelled;
    if (tap && hold.direction != kNoDirection) {
        postSwitch(hold.direction == kNextDirection, hold.foreground);
    }
    postTriggerHoldEnded(
        hold.sessionId, heldLongEnough, foregroundStillMatches, cancelled, hold.foreground);
    return tap && hold.direction == kNoDirection;
}

std::optional<LRESULT> QuickSwitchService::Impl::processTriggerKeyboardEvent(
    DWORD virtualKey, bool keyExtended, std::size_t index,
    bool keyDown, bool keyUp, bool injected, WPARAM message, LPARAM parameter)
{
    KeyState& state = keyStates[index];
    const auto callNext = [this, message, parameter] {
        return CallNextHookEx(keyboardHookHandle, HC_ACTION, message, parameter);
    };
    if (state == KeyState::TriggerPending) {
        if (keyDown) {
            return 1;
        }
        if (!keyUp) {
            return callNext();
        }

        const TriggerHold hold = triggerHolds[index];
        // Invalidate the UI timer before checking the foreground or queuing the release.
        // A release from an old binding must leave a newer hold intact.
        quint64 expected = hold.sessionId;
        const bool cancelled = !activeTriggerSession.compare_exchange_strong(
            expected, 0, std::memory_order_acq_rel);
        const bool heldLongEnough = std::chrono::steady_clock::now() - hold.startedAt
            >= std::chrono::milliseconds(kTriggerSwitchHoldDurationMs);
        const bool foregroundStillMatches = hold.foreground != nullptr
            && GetForegroundWindow() == hold.foreground
            && isEveClientWindow(hold.foreground);
        const std::size_t virtualKeyIndex = static_cast<std::size_t>(virtualKey * 2);
        captureIgnoreUntilUp[virtualKeyIndex].store(
            false, std::memory_order_relaxed);
        captureIgnoreUntilUp[virtualKeyIndex + 1].store(
            false, std::memory_order_relaxed);
        state = KeyState::Up;

        const bool replay = finishTriggerHold(hold, heldLongEnough, foregroundStillMatches, cancelled);
        if (replay && GetForegroundWindow() == hold.foreground) {
            INPUT events[2]{};
            events[0].type = INPUT_KEYBOARD;
            events[0].ki.wVk = static_cast<WORD>(virtualKey);
            events[0].ki.dwFlags = keyExtended ? KEYEVENTF_EXTENDEDKEY : 0;
            events[0].ki.dwExtraInfo = kTriggerSyntheticInputTag;
            events[1] = events[0];
            events[1].ki.dwFlags |= KEYEVENTF_KEYUP;
            static_cast<void>(SendInput(2, events, static_cast<int>(sizeof(INPUT))));
        }
        return 1;
    }

    const int triggerIndex = triggerSwitchKeyIndex.load(std::memory_order_acquire);
    if (keyDown && state == KeyState::Up
        && static_cast<int>(index) == triggerIndex
        && !injected
        && !captureArmed.load(std::memory_order_acquire)) {
        const auto modifierPressed = [virtualKey](int generic, int left, int right) {
            if (virtualKey == generic || virtualKey == left || virtualKey == right) {
                return false;
            }
            return ((GetAsyncKeyState(generic) | GetAsyncKeyState(left)
                     | GetAsyncKeyState(right)) & 0x8000) != 0;
        };
        const bool hasModifier = modifierPressed(VK_SHIFT, VK_LSHIFT, VK_RSHIFT)
            || modifierPressed(VK_CONTROL, VK_LCONTROL, VK_RCONTROL)
            || modifierPressed(VK_MENU, VK_LMENU, VK_RMENU)
            || ((virtualKey != VK_LWIN && virtualKey != VK_RWIN)
                && ((GetAsyncKeyState(VK_LWIN) | GetAsyncKeyState(VK_RWIN))
                    & 0x8000) != 0);
        if (hasModifier) {
            state = KeyState::PassedThrough;
            return callNext();
        }

        const HWND foreground = GetForegroundWindow();
        if (!isEveClientWindow(foreground)) {
            state = KeyState::PassedThrough;
            return callNext();
        }

        beginTriggerHold(index, foreground);
        return 1;
    }
    return std::nullopt;
}

#endif
