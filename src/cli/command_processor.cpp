#include "cli/command_processor.hpp"
#include "app/file_names.hpp"
#include <format>
#include <algorithm>
#include <cctype>

namespace dm::cli {
    namespace {
        bool starts_with_icase(std::string_view str, std::string_view prefix) {
            if (str.size() < prefix.size()) {
                return false;
            }

            return std::equal(
                prefix.begin(), prefix.end(),
                str.begin(),
                [](unsigned char a, unsigned char b) {
                    return std::tolower(a) == std::tolower(b);
                }
            );
        }

        [[nodiscard]] std::string filename_utf8(const std::filesystem::path &path) {
            const auto u8 = path.filename().u8string();
            return std::string(reinterpret_cast<const char *>(u8.data()), u8.size());
        }
    }


    CommandProcessor::CommandProcessor(core::DownloadManager &manager, std::filesystem::path downloads_dir,
                                       app::PathTaken is_taken) : manager_(manager),
                                                                  downloads_dir_(std::move(downloads_dir)),
                                                                  is_taken_(std::move(is_taken)) {
    }

    std::string CommandProcessor::execute(std::string_view line) {
        auto res = tokenize(line);
        if (!res.error.empty()) {
            return res.error;
        }
        if (res.tokens.empty()) {
            return "";
        }
        const auto &command = res.tokens[0];
        auto args = std::span(res.tokens).subspan(1);
        if (command == "add") {
            return add(args);
        }
        if (command == "list") {
            return list();
        }
        if (command == "pause" || command == "resume" || command == "cancel") {
            return task_command(command, args);
        }
        if (command == "help") {
            return help();
        }
        if (command == "exit") {
            exit_requested_ = true;
            return "";
        }
        return "unknown command: " + command + " (try help)";
    }

    bool CommandProcessor::exit_requested() const noexcept {
        return exit_requested_;
    }

    std::string CommandProcessor::add(std::span<const std::string> args) {
        if (args.size() != 1 && args.size() != 2) {
            return "usage: add <url> [file]";
        }
        const auto &url = args[0];
        if (!starts_with_icase(url, "http://") && !starts_with_icase(url, "https://")) {
            return "add: only http:// and https:// URLs are supported";
        }
        auto name = args.size() == 2 ? app::sanitize_file_name(args[1]) : app::file_name_from_url(url);
        const std::u8string path_file_name(
            reinterpret_cast<const char8_t *>(name.data()),
            name.size()
        );
        const auto wanted = downloads_dir_ / path_file_name;
        const auto tasks = manager_.snapshot();

        for (const auto &task: tasks) {
            if (task.target_path == wanted && task.state != core::TaskState::Completed
                && task.state != core::TaskState::Canceled) {
                return std::format("add: task {} already downloads {}", task.id, name);
            }
        }
        std::error_code ec;
        std::filesystem::create_directories(downloads_dir_, ec);
        if (ec) {
            return std::format("add: cannot create the downloads directory: {}", ec.message());
        }
        auto target = app::unique_target(downloads_dir_, name, is_taken_);
        if (!target) {
            return std::format("add: no free file name for {}", name);
        }
        auto id = manager_.add(url, *target);
        return std::format("added {}: {}", id, filename_utf8(*target));
    }

    std::string CommandProcessor::list() {
        const auto tasks = manager_.snapshot();
        if (tasks.empty()) {
            return "no tasks";
        }

        std::string result;
        for (std::size_t i = 0; i < tasks.size(); ++i) {
            if (i > 0) {
                result += '\n';
            }
            result += format_task_row(tasks[i]);
        }
        return result;
    }

    std::string CommandProcessor::task_command(std::string_view name, std::span<const std::string> args) {
        if (args.size() != 1) {
            return "usage: " + std::string(name) + " <id>";
        }
        auto id = parse_task_id(args[0]);
        if (!id) {
            return std::format("{}: \"{}\" is not a task id", name, args[0]);
        }
        bool ok = false;
        if (name == "pause") {
            ok = manager_.pause(*id);
        } else if (name == "resume") {
            ok = manager_.resume(*id);
        } else {
            ok = manager_.cancel(*id);
        }
        if (ok) {
            return std::format("{} {}: done", name, *id);
        }
        return std::format("{}: cannot {} task {}", name, name, *id);
    }

    std::string CommandProcessor::help() const {
        return R"(add <url> [file]   download a file (quote a name with spaces)
list               show all tasks
pause <id>         pause a task
resume <id>        continue a paused or failed task
cancel <id>        cancel a task and delete its .part
help               show this help
exit               quit; unfinished tasks continue next time)";
    }
}
