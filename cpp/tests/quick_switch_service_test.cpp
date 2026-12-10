#include <limits>
#include <QtTest>

#include "features/quick_switch/quick_switch_keys.h"
#include "features/quick_switch/quick_switch_service_impl.h"
#include "platform/native_gateway.h"
#include "app/activation_coordinator.h"

class QuickSwitchServiceTest final : public QObject {
    Q_OBJECT

#ifdef Q_OS_WIN
    static LRESULT keyboardEvent(QuickSwitchService::Impl& impl, WPARAM message,
                                 DWORD virtualKey, DWORD flags = 0)
    {
        KBDLLHOOKSTRUCT key{};
        key.vkCode = virtualKey;
        key.flags = flags;
        return impl.handleKeyboardEvent(message, reinterpret_cast<LPARAM>(&key));
    }
#endif

private slots:
    void mouseClicksAnywhereSuppressAutomaticActivation_data()
    {
#ifdef Q_OS_WIN
        QTest::addColumn<int>("downMessage");
        QTest::addColumn<int>("upMessage");
        QTest::addColumn<int>("buttonIndex");
        QTest::addColumn<quint32>("mouseData");
        QTest::newRow("left") << int(WM_LBUTTONDOWN) << int(WM_LBUTTONUP)
                              << 0 << quint32{0};
        QTest::newRow("right") << int(WM_RBUTTONDOWN) << int(WM_RBUTTONUP)
                               << 1 << quint32{0};
        QTest::newRow("middle") << int(WM_MBUTTONDOWN) << int(WM_MBUTTONUP)
                                << 2 << quint32{0};
        QTest::newRow("mouse4") << int(WM_XBUTTONDOWN) << int(WM_XBUTTONUP)
                                << 3 << quint32{XBUTTON1 << 16};
        QTest::newRow("mouse5") << int(WM_XBUTTONDOWN) << int(WM_XBUTTONUP)
                                << 4 << quint32{XBUTTON2 << 16};
#endif
    }

    void mouseClicksAnywhereSuppressAutomaticActivation()
    {
#ifdef Q_OS_WIN
        QFETCH(int, downMessage);
        QFETCH(int, upMessage);
        QFETCH(int, buttonIndex);
        QFETCH(quint32, mouseData);
        static int activations = 0;
        activations = 0;
        auto functions = NativeFunctions::linked();
        functions.activateWindow = [](std::uintptr_t hwnd, std::uintptr_t* foreground) {
            ++activations;
            *foreground = hwnd;
            return std::int32_t{0};
        };
        NativeGateway gateway(functions);
        ActivationCoordinator activation([&gateway](std::uintptr_t hwnd) { return gateway.activateWindow(hwnd); });
        QuickSwitchService service(activation);
        auto& impl = *service.impl_;
        const auto flushActivation = [&activation] {
            activation.queueAutomaticActivation(1, 123, 0);
            activation.flushAutomaticActivations();
        };
        MSLLHOOKSTRUCT mouse{};
        // Outside any window, so no EVE target can qualify this click.
        mouse.pt = {std::numeric_limits<LONG>::min(), std::numeric_limits<LONG>::min()};
        mouse.mouseData = mouseData;
        const auto parameter = reinterpret_cast<LPARAM>(&mouse);

        impl.handleMouseEvent(WM_MOUSEMOVE, parameter);
        flushActivation();
        QCOMPARE(activations, 1);

        impl.handleMouseEvent(downMessage, parameter);
        QVERIFY(impl.mouseButtonStates[static_cast<std::size_t>(buttonIndex)]);
        flushActivation();
        QCOMPARE(activations, 1);

        impl.handleMouseEvent(upMessage, parameter);
        QVERIFY(!impl.mouseButtonStates[static_cast<std::size_t>(buttonIndex)]);
        flushActivation();
        QCOMPARE(activations, 1);
#else
        QSKIP("Windows input implementation");
#endif
    }

    void keyboardInputAnywhereSuppressesAutomaticActivation_data()
    {
#ifdef Q_OS_WIN
        QTest::addColumn<int>("downMessage");
        QTest::addColumn<int>("upMessage");
        QTest::addColumn<quint32>("virtualKey");
        QTest::addColumn<quint32>("scanCode");
        QTest::addColumn<quint32>("flags");
        QTest::addColumn<int>("keyIndex");
        QTest::newRow("typing") << int(WM_KEYDOWN) << int(WM_KEYUP)
                               << quint32{'A'} << quint32{0x1E} << quint32{0} << 'A' * 2;
        QTest::newRow("left-control") << int(WM_KEYDOWN) << int(WM_KEYUP)
                                     << quint32{VK_CONTROL} << quint32{0x1D}
                                     << quint32{0} << VK_LCONTROL * 2;
        QTest::newRow("right-alt-system-key") << int(WM_SYSKEYDOWN) << int(WM_SYSKEYUP)
                                            << quint32{VK_MENU} << quint32{0x38}
                                            << quint32{LLKHF_EXTENDED} << VK_RMENU * 2 + 1;
        QTest::newRow("windows-key") << int(WM_KEYDOWN) << int(WM_KEYUP)
                                    << quint32{VK_LWIN} << quint32{0x5B}
                                    << quint32{LLKHF_EXTENDED} << VK_LWIN * 2 + 1;
        QTest::newRow("function-key") << int(WM_KEYDOWN) << int(WM_KEYUP)
                                     << quint32{VK_F12} << quint32{0x58} << quint32{0}
                                     << VK_F12 * 2;
        QTest::newRow("enter") << int(WM_KEYDOWN) << int(WM_KEYUP)
                              << quint32{VK_RETURN} << quint32{0x1C} << quint32{0}
                              << VK_RETURN * 2;
        QTest::newRow("numpad-enter") << int(WM_KEYDOWN) << int(WM_KEYUP)
                                     << quint32{VK_RETURN} << quint32{0x1C}
                                     << quint32{LLKHF_EXTENDED} << VK_RETURN * 2 + 1;
        QTest::newRow("unicode-input") << int(WM_KEYDOWN) << int(WM_KEYUP)
                                      << quint32{VK_PACKET} << quint32{0} << quint32{0}
                                      << VK_PACKET * 2;
        QTest::newRow("injected-input") << int(WM_KEYDOWN) << int(WM_KEYUP)
                                       << quint32{'A'} << quint32{0x1E}
                                       << quint32{LLKHF_INJECTED} << 'A' * 2;
#endif
    }

    void keyboardInputAnywhereSuppressesAutomaticActivation()
    {
#ifdef Q_OS_WIN
        QFETCH(int, downMessage);
        QFETCH(int, upMessage);
        QFETCH(quint32, virtualKey);
        QFETCH(quint32, scanCode);
        QFETCH(quint32, flags);
        QFETCH(int, keyIndex);
        static int activations = 0;
        activations = 0;
        auto functions = NativeFunctions::linked();
        functions.activateWindow = [](std::uintptr_t hwnd, std::uintptr_t* foreground) {
            ++activations;
            *foreground = hwnd;
            return std::int32_t{0};
        };
        NativeGateway gateway(functions);
        ActivationCoordinator activation([&gateway](std::uintptr_t hwnd) { return gateway.activateWindow(hwnd); });
        activation.setAutomaticActivationMouseQuietPeriodMs(100);
        QuickSwitchService service(activation);
        auto& impl = *service.impl_;
        const auto flushActivation = [&activation] {
            activation.queueAutomaticActivation(1, 123, 0);
            activation.flushAutomaticActivations();
        };
        KBDLLHOOKSTRUCT key{};
        key.vkCode = virtualKey;
        key.scanCode = scanCode;
        key.flags = flags;
        const auto parameter = reinterpret_cast<LPARAM>(&key);

        flushActivation();
        QCOMPARE(activations, 1);
        // No switch keys are configured: ordinary input must still be tracked.
        impl.handleKeyboardEvent(downMessage, parameter);
        impl.handleKeyboardEvent(downMessage, parameter);
        QVERIFY(impl.keyboardPressedStates[static_cast<std::size_t>(keyIndex)]);
        QTest::qWait(150);
        flushActivation();
        QCOMPARE(activations, 1);

        impl.handleKeyboardEvent(upMessage, parameter);
        QVERIFY(!impl.keyboardPressedStates[static_cast<std::size_t>(keyIndex)]);
        flushActivation();
        QCOMPARE(activations, 1);
        QTest::qWait(150);
        flushActivation();
        QCOMPARE(activations, 2);
#else
        QSKIP("Windows input implementation");
#endif
    }

    void keyboardAndMouseShareQuietPeriodAndCleanupReleasesHeldKeys()
    {
#ifdef Q_OS_WIN
        static int activations = 0;
        activations = 0;
        auto functions = NativeFunctions::linked();
        functions.activateWindow = [](std::uintptr_t hwnd, std::uintptr_t* foreground) {
            ++activations;
            *foreground = hwnd;
            return std::int32_t{0};
        };
        NativeGateway gateway(functions);
        ActivationCoordinator activation([&gateway](std::uintptr_t hwnd) { return gateway.activateWindow(hwnd); });
        activation.setAutomaticActivationMouseQuietPeriodMs(100);
        QuickSwitchService service(activation);
        auto& impl = *service.impl_;
        const auto flushActivation = [&activation] {
            activation.queueAutomaticActivation(1, 123, 0);
            activation.flushAutomaticActivations();
        };
        KBDLLHOOKSTRUCT key{};
        const auto keyboardParameter = reinterpret_cast<LPARAM>(&key);
        MSLLHOOKSTRUCT mouse{};
        const auto mouseParameter = reinterpret_cast<LPARAM>(&mouse);

        key.vkCode = 'A';
        impl.handleKeyboardEvent(WM_KEYDOWN, keyboardParameter);
        key.vkCode = 'B';
        impl.handleKeyboardEvent(WM_KEYDOWN, keyboardParameter);
        impl.handleMouseEvent(WM_LBUTTONDOWN, mouseParameter);
        key.vkCode = 'A';
        impl.handleKeyboardEvent(WM_KEYUP, keyboardParameter);
        QTest::qWait(150);
        flushActivation();
        QCOMPARE(activations, 0);

        key.vkCode = 'B';
        impl.handleKeyboardEvent(WM_KEYUP, keyboardParameter);
        QTest::qWait(150);
        flushActivation();
        QCOMPARE(activations, 0);
        impl.handleMouseEvent(WM_LBUTTONUP, mouseParameter);
        flushActivation();
        QCOMPARE(activations, 0);
        QTest::qWait(150);
        flushActivation();
        QCOMPARE(activations, 1);

        impl.handleKeyboardEvent(WM_KEYDOWN, keyboardParameter);
        impl.releaseTrackedKeyboardKeys();
        impl.releaseTrackedKeyboardKeys();
        QVERIFY(!impl.keyboardPressedStates['B' * 2]);
        flushActivation();
        QCOMPARE(activations, 1);
        QTest::qWait(150);
        flushActivation();
        QCOMPARE(activations, 2);
#else
        QSKIP("Windows input implementation");
#endif
    }

    void syntheticTriggerInputDoesNotReleasePhysicallyHeldKeys()
    {
#ifdef Q_OS_WIN
        ActivationCoordinator activation([](std::uintptr_t hwnd) { return hwnd; });
        QuickSwitchService service(activation);
        auto& impl = *service.impl_;
        KBDLLHOOKSTRUCT key{};
        key.vkCode = 'A';
        const auto parameter = reinterpret_cast<LPARAM>(&key);
        impl.handleKeyboardEvent(WM_KEYDOWN, parameter);
        QVERIFY(impl.keyboardPressedStates['A' * 2]);
        key.flags = LLKHF_INJECTED;
        key.dwExtraInfo = impl.kTriggerSyntheticInputTag;
        impl.handleKeyboardEvent(WM_KEYUP, parameter);
        QVERIFY(impl.keyboardPressedStates['A' * 2]);
        key.flags = 0;
        key.dwExtraInfo = 0;
        impl.handleKeyboardEvent(WM_KEYUP, parameter);
        QVERIFY(!impl.keyboardPressedStates['A' * 2]);
#else
        QSKIP("Windows input implementation");
#endif
    }

    void mappingsKeepKeyboardIdentitiesSeparateAndPreviousWinsConflicts()
    {
#ifdef Q_OS_WIN
        ActivationCoordinator activation([](std::uintptr_t hwnd) { return hwnd; });
        QuickSwitchService service(activation);
        auto& impl = *service.impl_;
        const QString normalEnter = quickSwitchKeyboardKey(VK_RETURN, false);
        const QString extendedEnter = quickSwitchKeyboardKey(VK_RETURN, true);
        service.updateKeys({normalEnter, QStringLiteral("Mouse4")},
                           {normalEnter, extendedEnter, QStringLiteral("Mouse4"),
                            QStringLiteral("Mouse5")});
        QCOMPARE(impl.keyboardDirection(VK_RETURN * 2), int(impl.kPreviousDirection));
        QCOMPARE(impl.keyboardDirection(VK_RETURN * 2 + 1), int(impl.kNextDirection));
        QCOMPARE(impl.mouseDirection(0), int(impl.kPreviousDirection));
        QCOMPARE(impl.mouseDirection(1), int(impl.kNextDirection));
        impl.switchMappingVersion.fetch_add(1);
        QCOMPARE(impl.keyboardDirection(VK_RETURN * 2), int(impl.kNoDirection));
        QCOMPARE(impl.mouseDirection(0), int(impl.kNoDirection));
        impl.switchMappingVersion.fetch_add(1);
        service.updateKeys({}, {});
        QCOMPARE(impl.keyboardDirection(VK_RETURN * 2), int(impl.kNoDirection));
        QCOMPARE(impl.mouseDirection(0), int(impl.kNoDirection));
        service.updateTriggerSwitchKey(QStringLiteral("Mouse4"));
        QCOMPARE(impl.triggerSwitchKeyIndex.load(), VK_SPACE * 2);
        service.updateTriggerSwitchKey(extendedEnter);
        QCOMPARE(impl.triggerSwitchKeyIndex.load(), VK_RETURN * 2 + 1);
#else
        QSKIP("Windows input implementation");
#endif
    }

    void logicShortcutPassesThroughSwitchAndHoldConflictsOncePerPress()
    {
#ifdef Q_OS_WIN
        ActivationCoordinator activation([](std::uintptr_t hwnd) { return hwnd; });
        QuickSwitchService service(activation);
        auto& impl = *service.impl_;
        impl.foregroundEveWindow = [] { return reinterpret_cast<HWND>(quintptr{123}); };
        const auto space = quickSwitchKeyboardKey(VK_SPACE, false);
        service.updateKeys({space}, {});
        service.updateTriggerSwitchKey(space);
        service.updateLogicShortcuts({{space, 0, 0, 7}, {space, Qt::ControlModifier, 7, 8, true}});
        QSignalSpy logic(&service, &QuickSwitchService::logicShortcutPressed);
        QSignalSpy switched(&service, &QuickSwitchService::switchRequested);
        QSignalSpy held(&service, &QuickSwitchService::triggerSwitchHoldStarted);

        keyboardEvent(impl, WM_KEYDOWN, VK_SPACE);
        QVERIFY(impl.keyStates[VK_SPACE * 2] == QuickSwitchService::Impl::KeyState::LogicPassedThrough);
        keyboardEvent(impl, WM_KEYDOWN, VK_RCONTROL, LLKHF_EXTENDED);
        keyboardEvent(impl, WM_KEYUP, VK_SPACE, LLKHF_INJECTED);
        keyboardEvent(impl, WM_KEYDOWN, VK_SPACE);
        keyboardEvent(impl, WM_KEYUP, VK_SPACE);
        QVERIFY(impl.keyStates[VK_SPACE * 2] == QuickSwitchService::Impl::KeyState::Up);
        keyboardEvent(impl, WM_KEYDOWN, VK_SPACE);
        keyboardEvent(impl, WM_KEYUP, VK_SPACE);
        keyboardEvent(impl, WM_KEYUP, VK_RCONTROL, LLKHF_EXTENDED);
        QCOMPARE(logic.count(), 0);
        QTRY_COMPARE(logic.count(), 2);
        QCOMPARE(logic.first()[0].toInt(), 0);
        QCOMPARE(logic.first()[1].toInt(), 7);
        QCOMPARE(logic.first()[2].value<quintptr>(), quintptr{123});
        QVERIFY(!logic.first()[3].toBool());
        QCOMPARE(logic.last()[0].toInt(), 7);
        QCOMPARE(logic.last()[1].toInt(), 8);
        QVERIFY(logic.last()[3].toBool());
        QCOMPARE(switched.count(), 0);
        QCOMPARE(held.count(), 0);

        // Without a matching rule the same key keeps its normal switch behavior.
        service.updateLogicShortcuts({});
        service.updateTriggerSwitchKey(quickSwitchKeyboardKey(VK_F12, false));
        QCOMPARE(keyboardEvent(impl, WM_KEYDOWN, VK_SPACE), LRESULT{1});
        QCOMPARE(keyboardEvent(impl, WM_KEYUP, VK_SPACE), LRESULT{1});
        QTRY_COMPARE(switched.count(), 1);
        QCOMPARE(logic.count(), 2);
#else
        QSKIP("Windows input implementation");
#endif
    }

    void logicShortcutRequiresExactPhysicalModifiersAndKeyboardIdentity()
    {
#ifdef Q_OS_WIN
        ActivationCoordinator activation([](std::uintptr_t hwnd) { return hwnd; });
        QuickSwitchService service(activation);
        auto& impl = *service.impl_;
        impl.foregroundEveWindow = [] { return reinterpret_cast<HWND>(quintptr{123}); };
        const int modifiers = Qt::ControlModifier | Qt::ShiftModifier | Qt::AltModifier;
        service.updateLogicShortcuts({{quickSwitchKeyboardKey(VK_RETURN, true), modifiers, 4, 0}});
        QSignalSpy logic(&service, &QuickSwitchService::logicShortcutPressed);
        const auto pressEnter = [&](DWORD flags) {
            keyboardEvent(impl, WM_SYSKEYDOWN, VK_RETURN, flags);
            keyboardEvent(impl, WM_SYSKEYUP, VK_RETURN, flags);
        };

        keyboardEvent(impl, WM_KEYDOWN, VK_LSHIFT);
        keyboardEvent(impl, WM_SYSKEYDOWN, VK_RMENU, LLKHF_EXTENDED);
        keyboardEvent(impl, WM_KEYDOWN, VK_LCONTROL, LLKHF_INJECTED);
        pressEnter(LLKHF_EXTENDED); // Injected Ctrl does not complete the chord.
        keyboardEvent(impl, WM_KEYUP, VK_LCONTROL, LLKHF_INJECTED);
        keyboardEvent(impl, WM_KEYDOWN, VK_LCONTROL);
        keyboardEvent(impl, WM_KEYDOWN, VK_RCONTROL, LLKHF_EXTENDED);
        keyboardEvent(impl, WM_KEYUP, VK_LCONTROL);
        pressEnter(0); // Normal Enter differs from keypad Enter.
        keyboardEvent(impl, WM_KEYDOWN, VK_LWIN, LLKHF_EXTENDED);
        pressEnter(LLKHF_EXTENDED); // Extra modifier.
        keyboardEvent(impl, WM_KEYUP, VK_LWIN, LLKHF_EXTENDED);
        QCoreApplication::processEvents();
        QCOMPARE(logic.count(), 0);
        pressEnter(LLKHF_EXTENDED);
        QTRY_COMPARE(logic.count(), 1);
        QCOMPARE(logic.first()[0].toInt(), 4);
        QCOMPARE(logic.first()[1].toInt(), 0);
#else
        QSKIP("Windows input implementation");
#endif
    }

    void logicShortcutSkipsOtherWindowsCaptureInjectionAndStaleBindings()
    {
#ifdef Q_OS_WIN
        ActivationCoordinator activation([](std::uintptr_t hwnd) { return hwnd; });
        QuickSwitchService service(activation);
        auto& impl = *service.impl_;
        const auto key = quickSwitchKeyboardKey(VK_F5, false);
        service.updateLogicShortcuts({{key, 0, 2, 3}});
        QSignalSpy logic(&service, &QuickSwitchService::logicShortcutPressed);
        QSignalSpy captured(&service, &QuickSwitchService::inputCaptured);
        impl.foregroundEveWindow = []() -> HWND { return nullptr; };
        keyboardEvent(impl, WM_KEYDOWN, VK_F5);
        impl.foregroundEveWindow = [] { return reinterpret_cast<HWND>(quintptr{456}); };
        keyboardEvent(impl, WM_KEYDOWN, VK_F5);
        keyboardEvent(impl, WM_KEYUP, VK_F5);
        keyboardEvent(impl, WM_KEYDOWN, VK_F5, LLKHF_INJECTED);
        keyboardEvent(impl, WM_KEYUP, VK_F5, LLKHF_INJECTED);
        impl.captureArmed.store(true);
        QCOMPARE(keyboardEvent(impl, WM_KEYDOWN, VK_F5), LRESULT{1});
        QCOMPARE(keyboardEvent(impl, WM_KEYUP, VK_F5), LRESULT{1});
        QTRY_COMPARE(captured.count(), 1);
        QCOMPARE(logic.count(), 0);

        keyboardEvent(impl, WM_KEYDOWN, VK_F5);
        service.updateLogicShortcuts({{key, 0, kLegacyAnyLogicRule, 3}});
        keyboardEvent(impl, WM_KEYDOWN, VK_F5);
        keyboardEvent(impl, WM_KEYUP, VK_F5);
        QCoreApplication::processEvents();
        QCOMPARE(logic.count(), 0);
        keyboardEvent(impl, WM_KEYDOWN, VK_F5);
        keyboardEvent(impl, WM_KEYUP, VK_F5);
        QTRY_COMPARE(logic.count(), 1);
        QCOMPARE(logic.first()[0].toInt(), kLegacyAnyLogicRule);
        QCOMPARE(logic.first()[1].toInt(), 3);
        keyboardEvent(impl, WM_KEYDOWN, VK_F5);
        keyboardEvent(impl, WM_KEYUP, VK_F5);
        service.updateLogicShortcuts({{key, 0, kLegacyAnyLogicRule, 4}});
        QCoreApplication::processEvents();
        QCOMPARE(logic.count(), 1);
#else
        QSKIP("Windows input implementation");
#endif
    }

    void capturedKeyIsConsumedOnceAndBothIdentitiesAreClearedOnRelease()
    {
#ifdef Q_OS_WIN
        ActivationCoordinator activation([](std::uintptr_t hwnd) { return hwnd; });
        QuickSwitchService service(activation);
        auto& impl = *service.impl_;
        QSignalSpy captured(&service, &QuickSwitchService::inputCaptured);
        auto state = QuickSwitchService::Impl::KeyState::Up;
        impl.captureArmed.store(true);
        QCOMPARE(impl.processInputEvent(impl.kNoDirection, state, true, false,
                                       nullptr, WM_KEYDOWN, 0, VK_PRIOR, true), LRESULT{1});
        QVERIFY(state == QuickSwitchService::Impl::KeyState::Captured);
        QVERIFY(!impl.captureArmed.load());
        QCOMPARE(impl.processInputEvent(impl.kNoDirection, state, true, false,
                                       nullptr, WM_KEYDOWN, 0, VK_PRIOR, true), LRESULT{1});
        impl.captureIgnoreUntilUp[VK_PRIOR * 2].store(true);
        impl.captureIgnoreUntilUp[VK_PRIOR * 2 + 1].store(true);
        QCOMPARE(impl.processInputEvent(impl.kNoDirection, state, false, true,
                                       nullptr, WM_KEYUP, 0, VK_PRIOR, true), LRESULT{1});
        QVERIFY(state == QuickSwitchService::Impl::KeyState::Up);
        QVERIFY(!impl.captureIgnoreUntilUp[VK_PRIOR * 2].load());
        QVERIFY(!impl.captureIgnoreUntilUp[VK_PRIOR * 2 + 1].load());
        QTRY_COMPARE(captured.count(), 1);
        QCOMPARE(captured.first().first().toString(), QStringLiteral("PageUp"));
#else
        QSKIP("Windows input implementation");
#endif
    }

    void injectedCaptureIsSkippedAndMouseCaptureUsesTheSameNotificationPath()
    {
#ifdef Q_OS_WIN
        ActivationCoordinator activation([](std::uintptr_t hwnd) { return hwnd; });
        QuickSwitchService service(activation);
        auto& impl = *service.impl_;
        QSignalSpy captured(&service, &QuickSwitchService::inputCaptured);
        auto state = QuickSwitchService::Impl::KeyState::Up;
        impl.captureArmed.store(true);
        QVERIFY(!impl.captureKeyDown(state, nullptr, WM_KEYDOWN, 0,
                                     VK_SPACE, false, -1, false).has_value());
        QVERIFY(impl.captureArmed.load());
        QVERIFY(state == QuickSwitchService::Impl::KeyState::Up);
        const auto result = impl.captureKeyDown(state, nullptr, WM_XBUTTONDOWN, 0,
                                               -1, false, impl.kMouse4Token, true);
        QVERIFY(result.has_value());
        QCOMPARE(*result, LRESULT{1});
        QTRY_COMPARE(captured.count(), 1);
        QCOMPARE(captured.first().first().toString(), QStringLiteral("Mouse4"));
#else
        QSKIP("Windows input implementation");
#endif
    }

    void triggerHoldConsumesRepeatsAndEndsOnce()
    {
#ifdef Q_OS_WIN
        ActivationCoordinator activation([](std::uintptr_t hwnd) { return hwnd; });
        QuickSwitchService service(activation);
        auto& impl = *service.impl_;
        const std::size_t index = VK_SPACE * 2;
        QSignalSpy started(&service, &QuickSwitchService::triggerSwitchHoldStarted);
        QSignalSpy ended(&service, &QuickSwitchService::triggerSwitchHoldEnded);
        QSignalSpy switched(&service, &QuickSwitchService::switchRequested);
        QVERIFY(!service.isTriggerSwitchHoldActive(0));
        impl.beginTriggerHold(index, nullptr);
        const quint64 session = impl.triggerHolds[index].sessionId;
        impl.triggerHolds[index].startedAt -= std::chrono::milliseconds(kTriggerSwitchHoldDurationMs);
        impl.captureIgnoreUntilUp[index].store(true);
        impl.captureIgnoreUntilUp[index + 1].store(true);
        KBDLLHOOKSTRUCT key{};
        key.vkCode = VK_SPACE;
        const auto parameter = reinterpret_cast<LPARAM>(&key);
        QCOMPARE(impl.handleKeyboardEvent(WM_KEYDOWN, parameter), LRESULT{1});
        QCOMPARE(impl.handleKeyboardEvent(WM_KEYDOWN, parameter), LRESULT{1});
        key.flags = LLKHF_INJECTED;
        impl.handleKeyboardEvent(WM_KEYUP, parameter);
        QVERIFY(impl.keyboardPressedStates[index]);
        QVERIFY(service.isTriggerSwitchHoldActive(session));
        key.flags = 0;
        QCOMPARE(impl.handleKeyboardEvent(WM_KEYUP, parameter), LRESULT{1});
        // The hook invalidates the timer even before queued UI signals are delivered.
        QVERIFY(!service.isTriggerSwitchHoldActive(session));
        QCOMPARE(ended.count(), 0);
        QVERIFY(impl.keyStates[index] == QuickSwitchService::Impl::KeyState::Up);
        QVERIFY(!impl.captureIgnoreUntilUp[index].load());
        QVERIFY(!impl.captureIgnoreUntilUp[index + 1].load());
        QTRY_COMPARE(ended.count(), 1);
        QCOMPARE(started.count(), 1);
        QCOMPARE(started.first()[0].toULongLong(), session);
        QCOMPARE(ended.first()[0].toULongLong(), session);
        QCOMPARE(ended.first()[1].toBool(), true);
        QCOMPARE(ended.first()[2].toBool(), false);
        QCOMPARE(ended.first()[3].toBool(), false);
        QCOMPARE(ended.first()[4].value<quintptr>(), quintptr{0});
        QCOMPARE(switched.count(), 0);
#else
        QSKIP("Windows input implementation");
#endif
    }

    void releasingCancelledBindingDoesNotEndNewHold()
    {
#ifdef Q_OS_WIN
        ActivationCoordinator activation([](std::uintptr_t hwnd) { return hwnd; });
        QuickSwitchService service(activation);
        auto& impl = *service.impl_;
        QSignalSpy ended(&service, &QuickSwitchService::triggerSwitchHoldEnded);
        impl.beginTriggerHold(VK_SPACE * 2, nullptr);
        const quint64 first = impl.triggerHolds[VK_SPACE * 2].sessionId;
        service.updateTriggerSwitchKey(quickSwitchKeyboardKey(VK_SPACE, false));
        QVERIFY(service.isTriggerSwitchHoldActive(first));
        service.updateTriggerSwitchKey(quickSwitchKeyboardKey(VK_F12, false));
        QVERIFY(!service.isTriggerSwitchHoldActive(first));
        impl.beginTriggerHold(VK_F12 * 2, nullptr);
        const quint64 second = impl.triggerHolds[VK_F12 * 2].sessionId;
        QVERIFY(second != first);
        impl.processTriggerKeyboardEvent(
            VK_SPACE, false, VK_SPACE * 2, false, true, false, WM_KEYUP, 0);
        QVERIFY(service.isTriggerSwitchHoldActive(second));
        QTRY_COMPARE(ended.count(), 1);
        QCOMPARE(ended.first()[0].toULongLong(), first);
        QVERIFY(ended.first()[3].toBool());
        impl.armCapture();
        service.cancelCapture();
        QVERIFY(!service.isTriggerSwitchHoldActive(second));
        impl.processTriggerKeyboardEvent(
            VK_F12, false, VK_F12 * 2, false, true, false, WM_KEYUP, 0);
        QTRY_COMPARE(ended.count(), 2);
        QCOMPARE(ended.last()[0].toULongLong(), second);
        QVERIFY(ended.last()[3].toBool());
#else
        QSKIP("Windows input implementation");
#endif
    }

    void onlyAnUnboundTapInTheOriginalWindowReplays()
    {
#ifdef Q_OS_WIN
        ActivationCoordinator activation([](std::uintptr_t hwnd) { return hwnd; });
        QuickSwitchService service(activation);
        auto& impl = *service.impl_;
        QSignalSpy switched(&service, &QuickSwitchService::switchRequested);
        QSignalSpy ended(&service, &QuickSwitchService::triggerSwitchHoldEnded);
        QuickSwitchService::Impl::TriggerHold hold{};
        hold.foreground = reinterpret_cast<HWND>(quintptr{123});
        QVERIFY(impl.finishTriggerHold(hold, false, true, false));
        QVERIFY(!impl.finishTriggerHold(hold, true, true, false));
        QVERIFY(!impl.finishTriggerHold(hold, false, false, false));
        QVERIFY(!impl.finishTriggerHold(hold, false, true, true));
        hold.direction = impl.kPreviousDirection;
        QVERIFY(!impl.finishTriggerHold(hold, false, true, false));
        QVERIFY(!impl.finishTriggerHold(hold, true, true, false));
        QVERIFY(!impl.finishTriggerHold(hold, false, false, false));
        QVERIFY(!impl.finishTriggerHold(hold, false, true, true));
        QTRY_COMPARE(ended.count(), 8);
        QCOMPARE(switched.count(), 1);
        QCOMPARE(switched.first()[0].toBool(), false);
        QCOMPARE(switched.first()[1].value<quintptr>(), quintptr{123});
#else
        QSKIP("Windows input implementation");
#endif
    }

    void queuedSignalsDoNotOutliveTheService()
    {
#ifdef Q_OS_WIN
        ActivationCoordinator activation([](std::uintptr_t hwnd) { return hwnd; });
        auto service = std::make_unique<QuickSwitchService>(activation);
        QSignalSpy captured(service.get(), &QuickSwitchService::inputCaptured);
        QSignalSpy logic(service.get(), &QuickSwitchService::logicShortcutPressed);
        service->updateLogicShortcuts({{quickSwitchKeyboardKey(VK_F5, false), 0, 0, 1}});
        service->impl_->foregroundEveWindow = [] { return reinterpret_cast<HWND>(quintptr{123}); };
        keyboardEvent(*service->impl_, WM_KEYDOWN, VK_F5);
        keyboardEvent(*service->impl_, WM_KEYUP, VK_F5);
        service->impl_->postInputCaptured(QStringLiteral("Mouse4"));
        QCOMPARE(captured.count(), 0);
        QCOMPARE(logic.count(), 0);
        service.reset();
        QCoreApplication::processEvents();
        QCOMPARE(captured.count(), 0);
        QCOMPARE(logic.count(), 0);
#else
        QSKIP("Windows input implementation");
#endif
    }
};

QTEST_GUILESS_MAIN(QuickSwitchServiceTest)
#include "quick_switch_service_test.moc"
