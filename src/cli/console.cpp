#include "cli/console.hpp"
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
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
}
