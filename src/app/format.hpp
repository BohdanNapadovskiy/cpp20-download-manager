#pragma once
#include "core/types.hpp"
#include <string>
#include <string_view>
#include <cstdint>
#include <optional>

namespace dm::app {
    [[nodiscard]] std::string format_bytes(std::uint64_t bytes);

    [[nodiscard]] std::optional<int> progress_percent(std::uint64_t downloaded, std::uint64_t total);

    [[nodiscard]] std::string format_progress(std::uint64_t downloaded, std::uint64_t total);

    [[nodiscard]] std::string format_speed(std::uint64_t bytes_per_second);

    [[nodiscard]] std::string_view state_name(core::TaskState state) noexcept;

}
