#pragma once
#include "app/file_names.hpp"
#include "core/download_manager.hpp"
#include <optional>
#include <filesystem>

namespace dm::app {
    struct AddResult {
        std::optional<core::TaskId> id{};
        std::filesystem::path target{};
        std::string error{};

       [[nodiscard]] bool ok() const;
    };

    [[nodiscard]] AddResult add_download(core::DownloadManager &manager, const std::filesystem::path &downloads_dir,
                           std::string_view url, std::optional<std::string_view> file_name, const PathTaken &is_taken);
}
