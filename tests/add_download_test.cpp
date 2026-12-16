#include "app/add_download.hpp"
#include "core/download_manager.hpp"
#include "fake_executor.hpp"
#include "test_printers.hpp"
#include "test_sandbox.hpp"

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace fs = std::filesystem;

using dm::app::add_download;
using dm::app::AddResult;
using dm::app::PathTaken;
using dm::core::DownloadManager;
using dm::core::TaskId;
using dm::core::TaskInfo;
using dm::core::TaskState;
using dm::test::FakeExecutor;

// Behaviour checked by these tests (step 6.1a, README "Поведінка": "Куди зберігати", "GUI"):
// add_download() holds the rules both interfaces share, and its result says exactly what happened.
//   * success: ok(), the id of the new task, and the real target (directory, name, " (1)" when
//     taken) that the manager got together with the URL exactly as given; no error text;
//   * the name comes from the URL, or from the given name sanitized by the same rules, so the file
//     always lands in the downloads directory; an empty given name becomes "download";
//   * a file or its .part on disk gets a " (1)" suffix; the directory is created when missing;
//   * refusals add nothing and give no id and no target, only a reason: not http/https (in any
//     case), a task in the queue (also paused) for the same file, a directory that cannot be
//     created, no free name. Completed and canceled tasks do not block their name.
// The manager has no workers here, so tasks stay where add_download put them.
namespace {
    std::string utf8(const char8_t* text) {
        return reinterpret_cast<const char*>(text);
    }

    bool contains(const std::string& text, const std::string& part) {
        return text.find(part) != std::string::npos;
    }

    class AddDownloadTest : public dm::test::SandboxTest {
    protected:
        void SetUp() override {
            SandboxTest::SetUp();
            manager_.emplace(fake_.executor(), 0);
        }

        void TearDown() override {
            manager_.reset();
            SandboxTest::TearDown();
        }

        fs::path downloads() const { return sandbox() / "downloads"; }

        AddResult add(std::string_view url, std::optional<std::string_view> name = std::nullopt) {
            return add(url, name, on_disk_);
        }

        AddResult add(std::string_view url, std::optional<std::string_view> name, const PathTaken& is_taken) {
            return add_download(*manager_, downloads(), url, name, is_taken);
        }

        std::vector<TaskInfo> tasks() const { return manager_->snapshot(); }

        // Every refusal looks the same from outside: a reason, and nothing else changed.
        void expect_refused(const AddResult& result, std::size_t tasks_before) const {
            EXPECT_FALSE(result.ok());
            EXPECT_FALSE(result.id.has_value()) << "a refusal must not look like a new task";
            EXPECT_TRUE(result.target.empty()) << "nothing was added, so there is no target";
            EXPECT_FALSE(result.error.empty()) << "the user needs to know why";
            EXPECT_EQ(tasks().size(), tasks_before);
        }

        static void touch(const fs::path& path) {
            fs::create_directories(path.parent_path());
            std::ofstream(path) << "already here";
        }

        const PathTaken on_disk_ = [](const fs::path& path) {
            std::error_code ec;
            return fs::exists(path, ec) || ec;
        };
        FakeExecutor fake_;
        std::optional<DownloadManager> manager_;
    };

    // --- success -------------------------------------------------------------------------------

    TEST_F(AddDownloadTest, SuccessGivesTheIdAndTheRealTarget) {
        const AddResult result = add("https://example.com/files/report.pdf?v=2");

        ASSERT_TRUE(result.ok()) << result.error;
        ASSERT_TRUE(result.id.has_value());
        EXPECT_EQ(result.target, downloads() / "report.pdf");
        EXPECT_TRUE(result.error.empty());

        ASSERT_EQ(tasks().size(), 1u);
        EXPECT_EQ(tasks()[0].id, *result.id);
        EXPECT_EQ(tasks()[0].url, "https://example.com/files/report.pdf?v=2") << "the URL goes in exactly as given";
        EXPECT_EQ(tasks()[0].target_path, result.target) << "the target is what the manager got";
    }

    TEST_F(AddDownloadTest, EachTaskGetsItsOwnId) {
        const AddResult first = add("https://example.com/a.zip");
        const AddResult second = add("https://example.com/b.zip");

        ASSERT_TRUE(first.ok() && second.ok());
        EXPECT_NE(*first.id, *second.id);
    }

    // --- the name ------------------------------------------------------------------------------

    TEST_F(AddDownloadTest, GivenNameIsUsedInsteadOfTheUrl) {
        const AddResult result = add("https://example.com/a.zip", "my file.zip");

        ASSERT_TRUE(result.ok()) << result.error;
        EXPECT_EQ(result.target, downloads() / "my file.zip");
    }

    TEST_F(AddDownloadTest, GivenNameCannotLeaveTheDownloadsDirectory) {
        const AddResult result = add("https://example.com/a.zip", "../../evil.txt");

        ASSERT_TRUE(result.ok()) << result.error;
        EXPECT_EQ(result.target.parent_path(), downloads());
        EXPECT_EQ(result.target, downloads() / ".._.._evil.txt");
    }

    TEST_F(AddDownloadTest, EmptyGivenNameBecomesDownload) {
        const AddResult result = add("https://example.com/a.zip", "");

        ASSERT_TRUE(result.ok()) << result.error;
        EXPECT_EQ(result.target, downloads() / "download") << "an empty name, not the name from the URL";
    }

    TEST_F(AddDownloadTest, CyrillicNameIsIntact) {
        const std::string name = utf8(u8"звіт за рік.pdf");

        const AddResult result = add("https://example.com/a.pdf", name);

        ASSERT_TRUE(result.ok()) << result.error;
        EXPECT_EQ(result.target, downloads() / fs::path(std::u8string(u8"звіт за рік.pdf")));
    }

    // --- the file on disk ------------------------------------------------------------------------

    TEST_F(AddDownloadTest, DownloadsDirectoryIsCreated) {
        ASSERT_FALSE(fs::exists(downloads()));

        ASSERT_TRUE(add("https://example.com/a.zip").ok());

        EXPECT_TRUE(fs::is_directory(downloads()));
    }

    TEST_F(AddDownloadTest, ExistingFileGetsANumberAndTheTargetSaysSo) {
        touch(downloads() / "report.pdf");

        const AddResult result = add("https://example.com/report.pdf");

        ASSERT_TRUE(result.ok()) << result.error;
        EXPECT_EQ(result.target, downloads() / "report (1).pdf") << "the caller shows this name, not the wanted one";
        EXPECT_EQ(tasks()[0].target_path, result.target);
    }

    TEST_F(AddDownloadTest, ExistingPartFileCountsAsTaken) {
        touch(downloads() / "report.pdf.part");

        const AddResult result = add("https://example.com/report.pdf");

        ASSERT_TRUE(result.ok()) << result.error;
        EXPECT_EQ(result.target, downloads() / "report (1).pdf");
    }

    // --- refusals ------------------------------------------------------------------------------

    TEST_F(AddDownloadTest, OnlyHttpAndHttpsAreAccepted) {
        for (const char* url : {"file:///C:/Windows/win.ini", "ftp://example.com/a.zip", "example.com/a.zip",
                                "http:/example.com/a.zip", ""}) {
            SCOPED_TRACE(url);
            expect_refused(add(url), 0);
        }
        EXPECT_FALSE(fs::exists(downloads())) << "a refused URL creates nothing on disk";
    }

    TEST_F(AddDownloadTest, SchemeIsAcceptedInAnyCase) {
        EXPECT_TRUE(add("HTTPS://example.com/a.zip").ok());
        EXPECT_TRUE(add("Http://example.com/b.zip").ok());
    }

    TEST_F(AddDownloadTest, QueuedTaskForTheSameFileRefusesTheSecond) {
        const AddResult first = add("https://example.com/report.pdf");
        ASSERT_TRUE(first.ok());

        const AddResult second = add("https://mirror.example.com/report.pdf");

        expect_refused(second, 1);
        EXPECT_TRUE(contains(second.error, std::to_string(*first.id))) << "which task: " << second.error;
        EXPECT_TRUE(contains(second.error, "report.pdf")) << second.error;
    }

    TEST_F(AddDownloadTest, PausedTaskForTheSameFileRefusesTheSecond) {
        const AddResult first = add("https://example.com/report.pdf");
        ASSERT_TRUE(first.ok());
        ASSERT_TRUE(manager_->pause(*first.id));

        expect_refused(add("https://example.com/report.pdf"), 1);
    }

    TEST_F(AddDownloadTest, SameFileUnderAnotherNameIsNoDuplicate) {
        ASSERT_TRUE(add("https://example.com/report.pdf").ok());

        const AddResult second = add("https://example.com/report.pdf", "copy.pdf");

        EXPECT_TRUE(second.ok()) << "the duplicate rule is about the target file, not the URL";
    }

    TEST_F(AddDownloadTest, CompletedTaskDoesNotBlockItsName) {
        touch(downloads() / "report.pdf");
        TaskInfo done{.id = 5, .url = "https://example.com/report.pdf", .state = TaskState::Completed,
                      .target_path = downloads() / "report.pdf"};
        ASSERT_EQ(manager_->restore({done}), 1u);

        const AddResult result = add("https://example.com/report.pdf");

        ASSERT_TRUE(result.ok()) << result.error;
        EXPECT_EQ(result.target, downloads() / "report (1).pdf") << "the finished file stays untouched";
    }

    TEST_F(AddDownloadTest, CanceledTaskDoesNotBlockItsName) {
        const AddResult first = add("https://example.com/report.pdf");
        ASSERT_TRUE(first.ok());
        ASSERT_TRUE(manager_->cancel(*first.id));

        const AddResult again = add("https://example.com/report.pdf");

        ASSERT_TRUE(again.ok()) << again.error;
        EXPECT_EQ(again.target, downloads() / "report.pdf");
    }

    TEST_F(AddDownloadTest, DirectoryThatCannotBeCreatedIsReported) {
        touch(sandbox() / "blocker");   // a file where the parent directory should be
        const fs::path dir = sandbox() / "blocker" / "downloads";

        const AddResult result = add_download(*manager_, dir, "https://example.com/a.zip", std::nullopt, on_disk_);

        expect_refused(result, 0);
    }

    TEST_F(AddDownloadTest, NoFreeNameIsReported) {
        const PathTaken everything = [](const fs::path&) { return true; };

        const AddResult result = add("https://example.com/a.zip", std::nullopt, everything);

        expect_refused(result, 0);
        EXPECT_TRUE(contains(result.error, "a.zip")) << result.error;
    }
}
