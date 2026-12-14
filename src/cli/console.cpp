#include "cli/console.hpp"
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <atomic>
#include <system_error>
#include <windows.h>

namespace dm::cli {
    ConsoleSession::ConsoleSession() : old_input_cp_(GetConsoleCP()), old_output_cp_(GetConsoleOutputCP()) {
        output_utf8_ = SetConsoleOutputCP(CP_UTF8);
        input_utf8_ = SetConsoleCP(CP_UTF8);
    }

    ConsoleSession::~ConsoleSession() {
        if (input_utf8_) {
            SetConsoleCP(old_input_cp_);
        }
        if (output_utf8_) {
            SetConsoleOutputCP(old_output_cp_);
        }
    }

    bool ConsoleSession::utf8_enabled() const noexcept {
        return input_utf8_ && output_utf8_;
    }

    namespace {
        std::atomic<bool> interrupt_requested{false};

        BOOL WINAPI on_console_event(DWORD event) {
            switch (event) {
                case CTRL_C_EVENT:
                case CTRL_BREAK_EVENT: {
                    if (interrupt_requested.exchange(true)) {
                        return FALSE;
                    }
                    return TRUE;
                }
                default:
                    return FALSE;
            }
        }
    }

    InterruptGuard::InterruptGuard() {
        interrupt_requested = false;
        if (!SetConsoleCtrlHandler(on_console_event, TRUE)) {
            throw std::system_error(static_cast<int>(GetLastError()), std::system_category(),
                                    "SetConsoleCtrlHandler() failed");
        }
    }

    InterruptGuard::~InterruptGuard() {
        SetConsoleCtrlHandler(on_console_event, FALSE);
    }

    bool InterruptGuard::interrupted() const noexcept {
        return interrupt_requested;
    }
}
