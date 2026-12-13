#include "cli/state_saver.hpp"
#include "core/state_store.hpp"


namespace dm::cli {

    StateSaver::StateSaver(std::filesystem::path state_file) : state_file_(std::move(state_file)) {}

    void StateSaver::save(const std::vector<core::TaskInfo> &tasks) {
        auto res = core::save_state(state_file_, tasks);
        std::lock_guard lock(mutex_);
        if (res.success) {
            last_shown_error_.clear();
        } else if (res.error_message != last_shown_error_) {
            pending_error_ = res.error_message;
        }
    }

    std::optional<std::string> StateSaver::take_error() {
        std::lock_guard lock(mutex_);
        if (!pending_error_) {
            return std::nullopt;
        }
        auto message_error = std::move(*pending_error_);
        last_shown_error_ = message_error;
        pending_error_.reset();
        return message_error;
    }
}
