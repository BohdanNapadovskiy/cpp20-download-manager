#pragma once
#include <string>
#include <string_view>

namespace dm::cli {
    [[nodiscard]] std::string percent_decode(std::string_view encoded);
    [[nodiscard]] std::string file_name_from_url(std::string_view url);
}
