#include "cli/commands.hpp"
#include <format>
#include <charconv>
#include <array>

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

    [[nodiscard]] std::string filename_utf8(const std::filesystem::path &path) {
        const auto u8 = path.filename().u8string();
        return std::string(reinterpret_cast<const char *>(u8.data()), u8.size());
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
        return sanitize_file_name(filename);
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

    std::optional<core::TaskId> parse_task_id(std::string_view text) {
        core::TaskId id = 0;
        auto res = std::from_chars(text.data(), text.data() + text.size(),
                                   id);
        if (res.ec == std::errc{} && res.ptr == text.data() + text.size()) {
            return id;
        }
        return std::nullopt;
    }

    std::string format_bytes(std::uint64_t bytes) {
        if (bytes < 1024) {
            return std::format("{} B", bytes);
        }
        constexpr std::array<std::string_view, 5> units{"B", "KB", "MB", "GB", "TB"};
        double value = static_cast<double>(bytes);
        std::size_t unit_idx = 0;
        while (value >= 1023.95 && unit_idx + 1 < units.size()) {
            value /= 1024.0;
            ++unit_idx;
        }
        return std::format("{:.1f} {}", value, units[unit_idx]);
    }

    std::string format_progress(std::uint64_t downloaded, std::uint64_t total) {
        if (total == 0) {
            return "?";
        }
        if (downloaded >= total) {
            return "100%";
        }
        const std::uint64_t percent = (downloaded * 100) / total;
        return std::format("{}%", percent);
    }

    std::string format_speed(std::uint64_t bytes_per_second) {
        return format_bytes(bytes_per_second) + "/s";
    }

    std::string_view state_name(core::TaskState state) noexcept {
        switch (state) {
            case core::TaskState::Queued:
                return "Queued";
            case core::TaskState::Downloading:
                return "Downloading";
            case core::TaskState::Paused:
                return "Paused";
            case core::TaskState::Canceled:
                return "Canceled";
            case core::TaskState::Failed:
                return "Failed";
            case core::TaskState::Retrying:
                return "Retrying";
            case core::TaskState::Completed:
                return "Completed";
        }
        return "Unknown state";
    }

    std::string format_task_row(const core::TaskInfo &task) {
        std::string status_str;
        if (task.state == core::TaskState::Retrying) {
            status_str = std::format("Retrying #{}", task.attempt);
        } else {
            status_str = std::string(state_name(task.state));
        }
        const std::string total_str = (task.total_bytes == 0) ? "?" : format_bytes(task.total_bytes);
        const std::string size_col = std::format("{} / {}", format_bytes(task.downloaded_bytes), total_str);

        const std::string progress_col = format_progress(task.downloaded_bytes, task.total_bytes);
        const std::string speed_col = format_speed(task.speed_bps);

        const std::string name = filename_utf8(task.target_path);

        std::string row = std::format(
            "{:>4}  {:<12}  {:<19}  {:>4}  {:<11}  {}",
            task.id,
            status_str,
            size_col,
            progress_col,
            speed_col,
            name
        );

        if (task.state == core::TaskState::Failed && !task.error_message.empty()) {
            row += std::format("  ({})", task.error_message);
        }
        return row;
    }

    std::string sanitize_file_name(std::string_view filename) {
        std::string str_file_name{filename};
        constexpr std::string_view invalid_chars = "<>:\"/\\|?*";
        for (char &c: str_file_name) {
            if (invalid_chars.find(c) != std::string_view::npos) {
                c = '_';
            }
        }
        if (str_file_name.empty() || str_file_name == "." || str_file_name == "..") {
            return "download";
        }
        return str_file_name;
    }
}
