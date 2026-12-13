#include "cli/commands.hpp"

namespace {
    constexpr std::size_t max_suffix = 9999;

    int hex_value(char c) noexcept {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return -1;
    }

    bool is_free(const std::filesystem::path &candidate, const dm::cli::PathTaken &is_taken) {
        std::filesystem::path part = candidate;
        part += ".part";
        return !is_taken(candidate) && !is_taken(part);
    }
}

namespace dm::cli {
    std::string percent_decode(std::string_view encoded) {
        std::string result;
        result.reserve(encoded.size());
        std::size_t i = 0;
        const std::size_t len = encoded.size();
        while (i < len) {
            if (encoded[i] == '%' && i + 2 < len) {
                const int d1 = hex_value(encoded[i + 1]);
                const int d2 = hex_value(encoded[i + 2]);
                if (d1 != -1 && d2 != -1) {
                    const auto byte = static_cast<char>((d1 << 4) | d2);
                    result.push_back(byte);
                    i += 3;
                    continue;
                }
            }
            result.push_back(encoded[i]);
            i += 1;
        }
        return result;
    }

    std::string file_name_from_url(std::string_view url) {
        url = url.substr(0, url.find_first_of("?#"));
        if (const auto scheme_pos = url.find("://"); scheme_pos != std::string_view::npos) {
            url.remove_prefix(scheme_pos + 3);
            if (const auto path_pos = url.find('/'); path_pos != std::string_view::npos) {
                url.remove_prefix(path_pos);
            } else {
                url = {};
            }
        }
        if (const auto last_slash = url.rfind('/'); last_slash != std::string_view::npos) {
            url.remove_prefix(last_slash + 1);
        }
        std::string filename = percent_decode(url);
        constexpr std::string_view invalid_chars = "<>:\"/\\|?*";
        for (char &c: filename) {
            if (invalid_chars.find(c) != std::string_view::npos) {
                c = '_';
            }
        }
        if (filename.empty() || filename == "." || filename == "..") {
            return "download";
        }
        return filename;
    }

    std::optional<std::filesystem::path> unique_target(const std::filesystem::path &dir,
                                                       std::string_view file_name,
                                                       const PathTaken &is_taken) {
        const std::u8string path_file_name(
            reinterpret_cast<const char8_t *>(file_name.data()),
            file_name.size()
        );
        std::filesystem::path candidate = dir / path_file_name;
        if (is_free(candidate, is_taken)) {
            return candidate;
        }
        const std::filesystem::path name_path(path_file_name);
        for (std::size_t n = 1; n <= max_suffix; ++n) {
            std::filesystem::path numbered = name_path.stem();
            numbered += " (" + std::to_string(n) + ")";
            numbered += name_path.extension();
            candidate = dir / numbered;
            if (is_free(candidate, is_taken)) {
                return candidate;
            }
        }
        return std::nullopt;
    }

    bool TokenizeResult::ok() const noexcept {
        return error.empty();
    }

    TokenizeResult tokenize(std::string_view input) {
        TokenizeResult result;
        std::string current;
        bool in_quotes = false;
        bool has_token = false;

        for (char ch: input) {
            if (ch == '"') {
                in_quotes = !in_quotes;
                has_token = true;
            } else if ((ch == ' ' || ch == '\t') && !in_quotes) {
                if (has_token) {
                    result.tokens.push_back(std::move(current));
                    current.clear();
                    has_token = false;
                }
            } else {
                current.push_back(ch);
                has_token = true;
            }
        }

        if (in_quotes) {
            result.error = "tokenize() failed: unclosed quote, add the closing \"";
            result.tokens.clear();
            return result;
        }
        if (has_token) {
            result.tokens.push_back(std::move(current));
        }
        return result;
    }
}
