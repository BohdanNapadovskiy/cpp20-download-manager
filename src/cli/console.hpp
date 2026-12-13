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
}
