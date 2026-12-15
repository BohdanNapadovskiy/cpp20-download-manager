#pragma once
#include "core/types.hpp"
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace dm::cli {

    struct TokenizeResult {
        std::vector<std::string> tokens;
        std::string error;

        bool ok() const noexcept;
    };

    [[nodiscard]] TokenizeResult tokenize(std::string_view input);

    [[nodiscard]] std::optional<core::TaskId> parse_task_id(std::string_view text);

    [[nodiscard]] std::string format_task_row(const core::TaskInfo& task);

}
