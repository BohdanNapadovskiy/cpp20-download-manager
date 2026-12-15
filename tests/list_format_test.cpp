#include "cli/commands.hpp"
#include "app/format.hpp"
#include <gtest/gtest.h>

#include <filesystem>
#include <optional>
#include <string>

namespace fs = std::filesystem;

using dm::app::format_bytes;
using dm::app::format_progress;
using dm::app::format_speed;
using dm::cli::format_task_row;
using dm::cli::parse_task_id;
using dm::app::state_name;
using dm::core::TaskId;
using dm::core::TaskInfo;
using dm::core::TaskState;

// Behaviour checked by these tests (step 5½, the "list", "pause", "resume" and "cancel" commands):
//   * parse_task_id accepts only a whole decimal number that fits a TaskId: no sign, no tail,
//     no overflow, not empty;
//   * format_bytes shows bytes below 1 KB as a whole number, larger sizes with one decimal in
//     KB, MB, GB, TB (1024 each), switching unit when the rounded value would reach 1024;
//   * format_progress gives a whole percent rounded down, "?" when the size is unknown, and
//     never more than 100%; format_speed is a size per second;
//   * state_name names every state; format_task_row shows the id, the state (with the attempt
//     when retrying), the progress, the speed, the file name and, for a failed task, the reason.
// The row is checked by its parts, not by exact spacing, so the column widths may change.
namespace {
    std::string utf8(const char8_t* text) {
        return reinterpret_cast<const char*>(text);
    }

    bool contains(const std::string& text, const std::string& part) {
        return text.find(part) != std::string::npos;
    }

    // --- parse_task_id -------------------------------------------------------------------------

    TEST(ParseTaskIdTest, WholeNumberIsAnId) {
        EXPECT_EQ(parse_task_id("7"), std::optional<TaskId>(7));
        EXPECT_EQ(parse_task_id("123456"), std::optional<TaskId>(123456));
    }

    TEST(ParseTaskIdTest, LeadingZerosAreAllowed) {
        EXPECT_EQ(parse_task_id("0042"), std::optional<TaskId>(42));
    }

    TEST(ParseTaskIdTest, LargestIdFits) {
        EXPECT_EQ(parse_task_id("18446744073709551615"), std::optional<TaskId>(18446744073709551615u));
    }

    TEST(ParseTaskIdTest, EmptyTextIsNoId) {
        EXPECT_EQ(parse_task_id(""), std::nullopt);
    }

    TEST(ParseTaskIdTest, WordIsNoId) {
        EXPECT_EQ(parse_task_id("abc"), std::nullopt);
    }

    TEST(ParseTaskIdTest, SignIsNotAccepted) {
        EXPECT_EQ(parse_task_id("-5"), std::nullopt) << "-5 must not turn into a huge unsigned id";
        EXPECT_EQ(parse_task_id("+5"), std::nullopt);
    }

    TEST(ParseTaskIdTest, NumberWithATailIsNoId) {
        EXPECT_EQ(parse_task_id("12abc"), std::nullopt) << "pausing task 12 by mistake would be worse";
        EXPECT_EQ(parse_task_id("7 "), std::nullopt);
        EXPECT_EQ(parse_task_id("1.5"), std::nullopt);
    }

    TEST(ParseTaskIdTest, TooLargeNumberIsNoId) {
        EXPECT_EQ(parse_task_id("18446744073709551616"), std::nullopt) << "one more than the largest TaskId";
        EXPECT_EQ(parse_task_id("99999999999999999999999"), std::nullopt);
    }

    // --- format_bytes / format_speed -------------------------------------------------------------

    TEST(FormatBytesTest, BytesBelowAKilobyteAreWhole) {
        EXPECT_EQ(format_bytes(0), "0 B");
        EXPECT_EQ(format_bytes(512), "512 B");
        EXPECT_EQ(format_bytes(1023), "1023 B");
    }

    TEST(FormatBytesTest, KilobytesHaveOneDecimal) {
        EXPECT_EQ(format_bytes(1024), "1.0 KB");
        EXPECT_EQ(format_bytes(1536), "1.5 KB");
    }

    TEST(FormatBytesTest, LargerUnits) {
        EXPECT_EQ(format_bytes(1024 * 1024), "1.0 MB");
        EXPECT_EQ(format_bytes(5ull * 1024 * 1024 * 1024), "5.0 GB");
        EXPECT_EQ(format_bytes(3ull * 1024 * 1024 * 1024 * 1024), "3.0 TB");
    }

    TEST(FormatBytesTest, TerabytesAreTheLargestUnit) {
        EXPECT_EQ(format_bytes(2048ull * 1024 * 1024 * 1024 * 1024), "2048.0 TB");
    }

    TEST(FormatBytesTest, ValueThatRoundsTo1024MovesToTheNextUnit) {
        EXPECT_EQ(format_bytes(1024 * 1024 - 1), "1.0 MB") << "not 1024.0 KB";
    }

    TEST(FormatSpeedTest, SpeedIsASizePerSecond) {
        EXPECT_EQ(format_speed(0), "0 B/s");
        EXPECT_EQ(format_speed(1536), "1.5 KB/s");
    }

    // --- format_progress -----------------------------------------------------------------------

    TEST(FormatProgressTest, UnknownSizeIsAQuestionMark) {
        EXPECT_EQ(format_progress(0, 0), "?");
        EXPECT_EQ(format_progress(500, 0), "?") << "a chunked answer has no size; no division by zero";
    }

    TEST(FormatProgressTest, WholePercentRoundedDown) {
        EXPECT_EQ(format_progress(0, 1000), "0%");
        EXPECT_EQ(format_progress(456, 1000), "45%");
        EXPECT_EQ(format_progress(999, 1000), "99%") << "100% only when everything is there";
    }

    TEST(FormatProgressTest, CompleteIsAHundredPercent) {
        EXPECT_EQ(format_progress(1000, 1000), "100%");
    }

    TEST(FormatProgressTest, NeverMoreThanAHundredPercent) {
        EXPECT_EQ(format_progress(1200, 1000), "100%");
    }

    // --- state_name ----------------------------------------------------------------------------

    TEST(StateNameTest, EveryStateHasItsOwnName) {
        const TaskState states[] = {TaskState::Queued, TaskState::Downloading, TaskState::Paused,
                                    TaskState::Canceled, TaskState::Failed, TaskState::Retrying,
                                    TaskState::Completed};
        for (const TaskState a : states) {
            EXPECT_FALSE(state_name(a).empty());
            for (const TaskState b : states) {
                if (a != b) {
                    EXPECT_NE(state_name(a), state_name(b)) << "two states look the same in list";
                }
            }
        }
    }

    // --- format_task_row -----------------------------------------------------------------------

    TaskInfo task(TaskId id, TaskState state, const fs::path& target) {
        return TaskInfo{.id = id, .url = "https://example.com/x", .state = state, .target_path = target};
    }

    TEST(FormatTaskRowTest, DownloadingRowShowsEveryColumn) {
        TaskInfo info = task(7, TaskState::Downloading, fs::path("downloads") / "report.pdf");
        info.downloaded_bytes = 512 * 1024;
        info.total_bytes = 1024 * 1024;
        info.speed_bps = 1536;

        const std::string row = format_task_row(info);

        EXPECT_TRUE(contains(row, "7")) << row;
        EXPECT_TRUE(contains(row, std::string(state_name(TaskState::Downloading)))) << row;
        EXPECT_TRUE(contains(row, "512.0 KB")) << row;
        EXPECT_TRUE(contains(row, "1.0 MB")) << row;
        EXPECT_TRUE(contains(row, "50%")) << row;
        EXPECT_TRUE(contains(row, "1.5 KB/s")) << row;
        EXPECT_TRUE(contains(row, "report.pdf")) << row;
    }

    TEST(FormatTaskRowTest, RowShowsOnlyTheFileNameNotTheDirectory) {
        const std::string row = format_task_row(task(1, TaskState::Queued, fs::path("downloads") / "a.zip"));

        EXPECT_TRUE(contains(row, "a.zip")) << row;
        EXPECT_FALSE(contains(row, "downloads")) << row;
    }

    TEST(FormatTaskRowTest, UnknownSizeShowsQuestionMarks) {
        TaskInfo info = task(2, TaskState::Downloading, "a.zip");
        info.downloaded_bytes = 2048;

        const std::string row = format_task_row(info);

        EXPECT_TRUE(contains(row, "2.0 KB")) << row;
        EXPECT_TRUE(contains(row, "?")) << row;
    }

    TEST(FormatTaskRowTest, RetryingRowShowsTheAttempt) {
        TaskInfo info = task(3, TaskState::Retrying, "a.zip");
        info.attempt = 2;

        const std::string row = format_task_row(info);

        EXPECT_TRUE(contains(row, std::string(state_name(TaskState::Retrying)))) << row;
        EXPECT_TRUE(contains(row, "#2")) << row;
    }

    TEST(FormatTaskRowTest, FailedRowShowsTheReason) {
        TaskInfo info = task(4, TaskState::Failed, "a.zip");
        info.error_message = "download_once() failed: server responded with HTTP 404";

        const std::string row = format_task_row(info);

        EXPECT_TRUE(contains(row, std::string(state_name(TaskState::Failed)))) << row;
        EXPECT_TRUE(contains(row, info.error_message)) << "the user needs to know why";
    }

    TEST(FormatTaskRowTest, OtherStatesDoNotShowAnOldMessage) {
        TaskInfo info = task(5, TaskState::Paused, "a.zip");
        info.error_message = "download_once() aborted: stop requested";

        EXPECT_FALSE(contains(format_task_row(info), info.error_message))
                << "a paused task is not an error";
    }

    TEST(FormatTaskRowTest, CyrillicFileNameIsIntact) {
        const fs::path target = fs::path("downloads") / fs::path(std::u8string(u8"звіт за рік.pdf"));

        EXPECT_TRUE(contains(format_task_row(task(6, TaskState::Queued, target)), utf8(u8"звіт за рік.pdf")));
    }
}
