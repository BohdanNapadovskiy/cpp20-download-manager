#include "app/format.hpp"
#include <array>
#include <format>

namespace dm::app {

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

    std::optional<int> progress_percent(std::uint64_t downloaded, std::uint64_t total) {
        if (total == 0) {
            return std::nullopt;
        }
        if (downloaded >= total) {
            return 100;
        }
        const std::uint64_t percent = (downloaded * 100) / total;
        return static_cast<int>(percent);
    }

    std::string format_progress(std::uint64_t downloaded, std::uint64_t total) {
        const auto percent = progress_percent(downloaded, total);
        if (!percent) {
            return "?";
        }
        return std::format("{}%", *percent);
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
}
