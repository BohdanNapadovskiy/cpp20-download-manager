#pragma once
#include <cstddef>
#include <string_view>

namespace dm::app {
    inline constexpr std::size_t default_thread_count = 3;
    inline constexpr std::string_view downloads_dir = "downloads";
    inline constexpr std::string_view state_file_name = "state.json";
}
