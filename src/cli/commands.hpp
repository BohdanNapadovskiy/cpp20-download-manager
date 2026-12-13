#pragma once
#include "core/types.hpp"
#include <filesystem>
#include <functional>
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

    using PathTaken = std::function<bool(const std::filesystem::path &)>;

    [[nodiscard]] std::optional<std::filesystem::path> unique_target(const std::filesystem::path &dir,
                                                                     std::string_view file_name,
                                                                     const PathTaken &is_taken);

    [[nodiscard]] std::string percent_decode(std::string_view encoded);

    [[nodiscard]] std::string file_name_from_url(std::string_view url);

    [[nodiscard]] TokenizeResult tokenize(std::string_view input);

    [[nodiscard]] std::optional<core::TaskId> parse_task_id(std::string_view text);

    [[nodiscard]] std::string format_bytes(std::uint64_t bytes);

    [[nodiscard]] std::string format_progress(std::uint64_t downloaded, std::uint64_t total);

    [[nodiscard]] std::string format_speed(std::uint64_t bytes_per_second);

    [[nodiscard]] std::string_view state_name(core::TaskState state) noexcept;

    [[nodiscard]] std::string format_task_row(const core::TaskInfo& task);

    [[nodiscard]] std::string sanitize_file_name(std::string_view name);
}
