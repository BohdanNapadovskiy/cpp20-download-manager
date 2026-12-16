#pragma once
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <filesystem>

namespace dm::app {
    using PathTaken = std::function<bool(const std::filesystem::path &)>;

    [[nodiscard]] std::optional<std::filesystem::path> unique_target(const std::filesystem::path &dir,
                                                                     std::string_view file_name,
                                                                     const PathTaken &is_taken);

    [[nodiscard]] std::string percent_decode(std::string_view encoded);

    [[nodiscard]] std::string file_name_from_url(std::string_view url);

    [[nodiscard]] std::string sanitize_file_name(std::string_view name);

    [[nodiscard]] bool taken_on_disk(const std::filesystem::path& path);
}