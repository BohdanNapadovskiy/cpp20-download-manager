#pragma once

namespace dm::cli {
    class ConsoleSession {
    public:
        ConsoleSession();
        ~ConsoleSession();
        ConsoleSession(const ConsoleSession&) = delete;
        ConsoleSession& operator=(const ConsoleSession&) = delete;
        ConsoleSession(ConsoleSession&&) = delete;
        ConsoleSession& operator=(ConsoleSession&&) = delete;
        bool utf8_enabled() const noexcept;
    private:
        unsigned int old_input_cp_ = 0;
        unsigned int old_output_cp_ = 0;
        bool input_utf8_ = false;
        bool output_utf8_ = false;
    };

    // Поки об'єкт живий, перший Ctrl+C (Ctrl+Break) лише ставить прапорець, другий завершує процес.
    // Прапорець і обробник спільні для всієї програми, тож об'єкт має бути один (у main).
    class InterruptGuard {
    public:
        InterruptGuard();
        ~InterruptGuard();
        InterruptGuard(const InterruptGuard&) = delete;
        InterruptGuard& operator=(const InterruptGuard&) = delete;
        InterruptGuard(InterruptGuard&&) = delete;
        InterruptGuard& operator=(InterruptGuard&&) = delete;
        [[nodiscard]] bool interrupted() const noexcept;
    };
}
