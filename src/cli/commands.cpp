#include "cli/commands.hpp"
#include "app/format.hpp"
#include <format>
#include <charconv>


namespace {
    [[nodiscard]] std::string filename_utf8(const std::filesystem::path &path) {
        const auto u8 = path.filename().u8string();
        return std::string(reinterpret_cast<const char *>(u8.data()), u8.size());
    }
}

namespace dm::cli {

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


    std::string format_task_row(const core::TaskInfo &task) {
        std::string status_str;
        if (task.state == core::TaskState::Retrying) {
            status_str = std::format("Retrying #{}", task.attempt);
        } else {
            status_str = std::string(app::state_name(task.state));
        }
        const std::string total_str = (task.total_bytes == 0) ? "?" : app::format_bytes(task.total_bytes);
        const std::string size_col = std::format("{} / {}", app::format_bytes(task.downloaded_bytes), total_str);

        const std::string progress_col = app::format_progress(task.downloaded_bytes, task.total_bytes);
        const std::string speed_col = app::format_speed(task.speed_bps);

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

}
