#pragma once

#include <functional>

struct ApplicationServices;

class ApplicationShutdown final {
public:
    explicit ApplicationShutdown(ApplicationServices& services) : services_(services) {}

    enum class Result { Hide, Busy, WaitingForCapture, Closed };

    void requestQuit() noexcept { quitRequested_ = true; }
    [[nodiscard]] bool quitRequested() const noexcept { return quitRequested_; }
    [[nodiscard]] bool closing() const noexcept
    {
        return phase_ != Phase::Running && phase_ != Phase::CheckingTray;
    }
    [[nodiscard]] bool waitingForCapture() const noexcept { return phase_ == Phase::Draining; }
    [[nodiscard]] Result close(bool trayVisible, const std::function<void()>& disableEditing);
    void dispose();
    [[noreturn]] static void forceQuit();

private:
    void clearWorkspace();
    enum class Phase { Running, CheckingTray, Stopping, Draining, Clearing, Closed };
    ApplicationServices& services_;
    Phase phase_{Phase::Running};
    bool quitRequested_{false};
};
