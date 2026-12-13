#pragma once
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
}
