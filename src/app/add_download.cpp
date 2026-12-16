#include "app/add_download.hpp"
#include <algorithm>
#include <cctype>
#include <format>
#include <string>
#include <system_error>

namespace dm::app {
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
    }

    bool AddResult::ok() const {
        return id.has_value();
    }

    AddResult add_download(core::DownloadManager &manager, const std::filesystem::path &downloads_dir,
                           std::string_view url, std::optional<std::string_view> file_name, const PathTaken &is_taken) {
        if (!starts_with_icase(url, "http://") && !starts_with_icase(url, "https://")) {
            return AddResult{.error = "only http:// and https:// URLs are supported"};
        }
        std::string name{};
        if (file_name != std::nullopt) {
            name = sanitize_file_name(*file_name);
        } else {
            name = file_name_from_url(url);
        }

        const std::u8string path_file_name(
            reinterpret_cast<const char8_t *>(name.data()),
            name.size()
        );
        const auto wanted = downloads_dir / path_file_name;
        const auto tasks = manager.snapshot();

        for (const auto &task: tasks) {
            if (task.target_path == wanted && task.state != core::TaskState::Completed
                && task.state != core::TaskState::Canceled) {
                return AddResult{.error = std::format("task {} already downloads {}", task.id, name)};
            }
        }
        std::error_code ec;
        std::filesystem::create_directories(downloads_dir, ec);
        if (ec) {
            return AddResult{.error = std::format("cannot create the downloads directory: {}", ec.message())};
        }
        auto target = unique_target(downloads_dir, name, is_taken);
        if (!target) {
            return AddResult{.error = std::format("no free file name for {}", name)};
        }
        auto id = manager.add(std::string(url), *target);
        return AddResult{.id = id, .target = *target};
    }
}
