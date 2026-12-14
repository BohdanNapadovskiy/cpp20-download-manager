#pragma once
#include "cli/commands.hpp"
#include "core/download_manager.hpp"
#include <span>
namespace dm::cli {
    class CommandProcessor {
    public:
        CommandProcessor(core::DownloadManager& manager, std::filesystem::path downloads_dir, PathTaken is_taken);
        [[nodiscard]] std::string execute(std::string_view line);
        [[nodiscard]] bool exit_requested() const noexcept;
    private:
        core::DownloadManager& manager_;
        std::filesystem::path downloads_dir_;
        PathTaken is_taken_;
        bool exit_requested_ = false;
        std::string add(std::span<const std::string> args);
        std::string list();
        std::string task_command(std::string_view name, std::span<const std::string> args);
        std::string help() const;
    };

}

