#pragma once
#include "core/types.hpp"
#include <filesystem>
#include <mutex>
#include <vector>
#include <optional>
#include <string>

namespace dm::cli {
    class StateSaver {
    public:
        StateSaver(const StateSaver&) = delete;
        StateSaver& operator=(const StateSaver&) = delete;
        explicit StateSaver(std::filesystem::path state_file);
        void save(const std::vector<core::TaskInfo> &tasks);
        [[nodiscard]] std::optional<std::string> take_error();
    private:
        std::filesystem::path state_file_;
        std::mutex mutex_;
        std::optional<std::string> pending_error_;
        std::string last_shown_error_;
    };
}
