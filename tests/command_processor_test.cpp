#include "cli/command_processor.hpp"
#include "core/download_manager.hpp"
#include "fake_executor.hpp"
#include "test_printers.hpp"
#include "test_sandbox.hpp"

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <system_error>
#include <vector>

namespace fs = std::filesystem;

using dm::cli::CommandProcessor;
using dm::core::DownloadManager;
using dm::core::TaskId;
using dm::core::TaskInfo;
using dm::core::TaskState;
using dm::test::FakeExecutor;

// Behaviour checked by these tests (step 5½, README "Поведінка": "Інтерфейс", "Куди зберігати"):
//   * a blank line does nothing; an unclosed quote and an unknown command are reported (the
//     unknown command by name, with a hint about help); help names every command; exit asks the
//     console to stop;
//   * add <url> [file] takes the name from the URL or the given (sanitized) name, creates the
//     downloads directory, adds " (1)" when the file or its .part exists, refuses a URL that is
//     not http/https (scheme in any case), refuses a second active task for the same file, and
//     reports a wrong number of arguments;
//   * list shows every task, in id order, or says that there are none;
//   * pause/resume/cancel <id> change the task; an unknown id, a word, a task in the wrong state
//     or a wrong number of arguments change nothing and are reported differently from success.
// The manager has no workers here, so tasks stay where the commands put them; nothing is
// downloaded. The exact wording of the replies is not checked, only their meaning.
namespace {
    bool contains(const std::string& text, const std::string& part) {
        return text.find(part) != std::string::npos;
    }

    class CommandProcessorTest : public dm::test::SandboxTest {
    protected:
        void SetUp() override {
            SandboxTest::SetUp();
            manager_.emplace(fake_.executor(), 0);
            commands_.emplace(*manager_, downloads(), [](const fs::path& path) {
                std::error_code ec;
                return fs::exists(path, ec) || ec;   // an unreadable path counts as taken
            });
        }

        void TearDown() override {
            commands_.reset();
            manager_.reset();
            SandboxTest::TearDown();
        }

        fs::path downloads() const { return sandbox() / "downloads"; }

        std::string run(const std::string& line) { return commands_->execute(line); }

        std::vector<TaskInfo> tasks() const { return manager_->snapshot(); }

        std::optional<TaskInfo> task(TaskId id) const {
            for (const TaskInfo& info : tasks()) {
                if (info.id == id) {
                    return info;
                }
            }
            return std::nullopt;
        }

        FakeExecutor fake_;
        std::optional<DownloadManager> manager_;
        std::optional<CommandProcessor> commands_;
    };

    // --- the line itself -------------------------------------------------------------------------

    TEST_F(CommandProcessorTest, BlankLineDoesNothing) {
        EXPECT_EQ(run(""), "");
        EXPECT_EQ(run("   "), "");
        EXPECT_FALSE(commands_->exit_requested());
    }

    TEST_F(CommandProcessorTest, UnclosedQuoteIsReported) {
        EXPECT_FALSE(run(R"(add https://example.com/a.zip "my file)").empty());
        EXPECT_TRUE(tasks().empty()) << "nothing is added from a line that could not be read";
    }

    TEST_F(CommandProcessorTest, UnknownCommandIsNamedWithAHint) {
        const std::string reply = run("lsit");
        EXPECT_TRUE(contains(reply, "lsit")) << reply;
        EXPECT_TRUE(contains(reply, "help")) << reply;
    }

    TEST_F(CommandProcessorTest, HelpNamesEveryCommand) {
        const std::string reply = run("help");
        for (const char* command : {"add", "list", "pause", "resume", "cancel", "help", "exit"}) {
            EXPECT_TRUE(contains(reply, command)) << command << " is missing from:\n" << reply;
        }
    }

    TEST_F(CommandProcessorTest, ExitAsksTheConsoleToStop) {
        EXPECT_FALSE(commands_->exit_requested());
        (void)run("exit");
        EXPECT_TRUE(commands_->exit_requested());
    }

    // --- add ---------------------------------------------------------------------------------------

    TEST_F(CommandProcessorTest, AddTakesTheNameFromTheUrl) {
        const std::string reply = run("add https://example.com/files/report.pdf?v=2");

        ASSERT_EQ(tasks().size(), 1u) << reply;
        const TaskInfo added = tasks()[0];
        EXPECT_EQ(added.url, "https://example.com/files/report.pdf?v=2");
        EXPECT_EQ(added.target_path, downloads() / "report.pdf");
        EXPECT_TRUE(contains(reply, std::to_string(added.id))) << "the user needs the id for pause/resume";
        EXPECT_TRUE(contains(reply, "report.pdf")) << reply;
    }

    TEST_F(CommandProcessorTest, AddUsesTheGivenName) {
        (void)run(R"(add https://example.com/a.zip "my file.zip")");

        ASSERT_EQ(tasks().size(), 1u);
        EXPECT_EQ(tasks()[0].target_path, downloads() / "my file.zip");
    }

    TEST_F(CommandProcessorTest, GivenNameCannotLeaveTheDownloadsDirectory) {
        (void)run("add https://example.com/a.zip ../../evil.txt");

        ASSERT_EQ(tasks().size(), 1u);
        EXPECT_EQ(tasks()[0].target_path.parent_path(), downloads());
        EXPECT_EQ(tasks()[0].target_path, downloads() / ".._.._evil.txt");
    }

    TEST_F(CommandProcessorTest, AddCreatesTheDownloadsDirectory) {
        ASSERT_FALSE(fs::exists(downloads()));

        (void)run("add https://example.com/a.zip");

        EXPECT_TRUE(fs::is_directory(downloads())) << "the .part needs a directory to be written to";
    }

    TEST_F(CommandProcessorTest, ExistingFileGetsANumber) {
        fs::create_directories(downloads());
        std::ofstream(downloads() / "report.pdf") << "an older download";

        (void)run("add https://example.com/report.pdf");

        ASSERT_EQ(tasks().size(), 1u);
        EXPECT_EQ(tasks()[0].target_path, downloads() / "report (1).pdf");
    }

    TEST_F(CommandProcessorTest, SecondActiveTaskForTheSameFileIsRefused) {
        (void)run("add https://example.com/report.pdf");
        const std::string reply = run("add https://example.com/report.pdf");

        EXPECT_EQ(tasks().size(), 1u) << "README: a task for the same file in the queue is an error";
        EXPECT_FALSE(reply.empty());
    }

    TEST_F(CommandProcessorTest, FinishedTaskDoesNotBlockTheName) {
        fs::create_directories(downloads());
        std::ofstream(downloads() / "report.pdf") << "finished earlier";
        TaskInfo done{.id = 5, .url = "https://example.com/report.pdf", .state = TaskState::Completed,
                      .target_path = downloads() / "report.pdf"};
        ASSERT_EQ(manager_->restore({done}), 1u);

        (void)run("add https://example.com/report.pdf");

        ASSERT_EQ(tasks().size(), 2u) << "downloading a finished file again is allowed";
        EXPECT_EQ(tasks()[1].target_path, downloads() / "report (1).pdf");
    }

    TEST_F(CommandProcessorTest, OnlyHttpAndHttpsAreAccepted) {
        EXPECT_FALSE(run("add file:///C:/Windows/win.ini").empty());
        EXPECT_FALSE(run("add ftp://example.com/a.zip").empty());
        EXPECT_FALSE(run("add example.com/a.zip").empty());
        EXPECT_TRUE(tasks().empty()) << "file:// would copy a local file";
    }

    TEST_F(CommandProcessorTest, SchemeIsAcceptedInAnyCase) {
        (void)run("add HTTPS://example.com/a.zip");
        (void)run("add Http://example.com/b.zip");

        EXPECT_EQ(tasks().size(), 2u);
    }

    TEST_F(CommandProcessorTest, AddWithAWrongNumberOfArgumentsIsReported) {
        EXPECT_FALSE(run("add").empty());
        EXPECT_FALSE(run("add https://example.com/a.zip b.zip c.zip").empty());
        EXPECT_TRUE(tasks().empty());
    }

    // --- list --------------------------------------------------------------------------------------

    TEST_F(CommandProcessorTest, ListWithoutTasksSaysSo) {
        const std::string reply = run("list");
        EXPECT_FALSE(reply.empty()) << "an empty reply looks like the command was ignored";
    }

    TEST_F(CommandProcessorTest, ListShowsEveryTaskInIdOrder) {
        (void)run("add https://example.com/first.zip");
        (void)run("add https://example.com/second.zip");
        (void)run("add https://example.com/third.zip");

        const std::string reply = run("list");

        const auto first = reply.find("first.zip");
        const auto second = reply.find("second.zip");
        const auto third = reply.find("third.zip");
        ASSERT_NE(first, std::string::npos) << reply;
        ASSERT_NE(second, std::string::npos) << reply;
        ASSERT_NE(third, std::string::npos) << reply;
        EXPECT_LT(first, second);
        EXPECT_LT(second, third);
    }

    // --- pause / resume / cancel -------------------------------------------------------------------

    TEST_F(CommandProcessorTest, PauseResumeAndCancelChangeTheTask) {
        (void)run("add https://example.com/a.zip");
        ASSERT_EQ(tasks().size(), 1u);
        const TaskId id = tasks()[0].id;
        const std::string number = std::to_string(id);

        EXPECT_FALSE(run("pause " + number).empty());
        EXPECT_EQ(task(id)->state, TaskState::Paused);

        EXPECT_FALSE(run("resume " + number).empty());
        EXPECT_EQ(task(id)->state, TaskState::Queued);

        EXPECT_FALSE(run("cancel " + number).empty());
        EXPECT_EQ(task(id)->state, TaskState::Canceled);
    }

    TEST_F(CommandProcessorTest, UnknownIdChangesNothingAndIsReported) {
        (void)run("add https://example.com/a.zip");
        ASSERT_TRUE(task(1).has_value());
        const std::string ok = run("pause 1");
        (void)run("resume 1");

        const std::string reply = run("pause 99");

        EXPECT_FALSE(reply.empty());
        EXPECT_NE(reply, ok) << "a failure must not look like a success";
        EXPECT_EQ(task(1)->state, TaskState::Queued);
    }

    TEST_F(CommandProcessorTest, WordInsteadOfAnIdIsReported) {
        (void)run("add https://example.com/a.zip");
        ASSERT_TRUE(task(1).has_value());

        for (const char* id : {"abc", "-1", "1x"}) {
            EXPECT_FALSE(run(std::string("pause ") + id).empty()) << id;
        }
        EXPECT_EQ(task(1)->state, TaskState::Queued) << "1x must not pause task 1";
    }

    TEST_F(CommandProcessorTest, WrongStateIsReportedDifferentlyFromSuccess) {
        (void)run("add https://example.com/a.zip");
        (void)run("add https://example.com/b.zip");
        ASSERT_TRUE(task(2).has_value());
        (void)run("pause 2");
        const std::string ok = run("resume 2");

        const std::string reply = run("resume 1");   // task 1 is queued, not paused

        EXPECT_FALSE(reply.empty());
        EXPECT_NE(reply, ok);
        EXPECT_EQ(task(1)->state, TaskState::Queued);
    }

    TEST_F(CommandProcessorTest, MissingOrExtraIdIsReported) {
        (void)run("add https://example.com/a.zip");
        ASSERT_TRUE(task(1).has_value());

        EXPECT_FALSE(run("pause").empty());
        EXPECT_FALSE(run("cancel 1 2").empty());
        EXPECT_EQ(task(1)->state, TaskState::Queued) << "cancel 1 2 must not cancel task 1";
    }
}
