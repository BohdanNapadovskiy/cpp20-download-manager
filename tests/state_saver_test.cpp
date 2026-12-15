#include "app/state_saver.hpp"
#include "core/state_store.hpp"
#include "test_sandbox.hpp"

#include <gtest/gtest.h>

#include <atomic>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <thread>
#include <vector>

namespace fs = std::filesystem;

using dm::app::StateSaver;
using dm::core::TaskInfo;
using dm::core::TaskState;

// Behaviour checked by these tests (step 5½, README "Поведінка", "Повідомлення про помилки"):
//   * save() writes the tasks to the state file; a successful save leaves no error to show;
//   * a failed save leaves its message for take_error(), which gives it once and then nothing;
//   * the same message failing again and again is shown once, not after every command;
//   * after a successful save the next failure counts as new and is shown again;
//   * an error that happened is shown even if a later save succeeded before it was taken;
//   * save() (a worker thread) and take_error() (the console) may run at the same time.
// A save is made to fail by a regular file standing where the directory of the state file
// should be; removing that file makes the next save succeed.
namespace {
    class StateSaverTest : public dm::test::SandboxTest {
    protected:
        fs::path good_file() const { return sandbox() / "downloads" / "state.json"; }

        // The state file inside "blocked"; saving there fails while "blocked" is a file.
        fs::path blocked_file() const { return blocker() / "state.json"; }
        fs::path blocker() const { return sandbox() / "blocked"; }

        void block() const { std::ofstream(blocker()) << "a file where a directory should be"; }
        void unblock() const { fs::remove(blocker()); }

        static std::vector<TaskInfo> tasks() {
            return {TaskInfo{.id = 1, .url = "https://example.com/a.bin", .state = TaskState::Queued,
                             .target_path = "a.bin"}};
        }
    };

    // --- success ---------------------------------------------------------------------------

    TEST_F(StateSaverTest, NothingToShowBeforeAnySave) {
        StateSaver saver(good_file());
        EXPECT_EQ(saver.take_error(), std::nullopt);
    }

    TEST_F(StateSaverTest, SuccessfulSaveWritesTheFileAndLeavesNoError) {
        StateSaver saver(good_file());

        saver.save(tasks());

        EXPECT_EQ(saver.take_error(), std::nullopt);
        const auto loaded = dm::core::load_state(good_file());
        ASSERT_TRUE(loaded.success) << loaded.error_message;
        ASSERT_EQ(loaded.tasks.size(), 1u);
        EXPECT_EQ(loaded.tasks[0].id, 1u);
    }

    // --- failure -----------------------------------------------------------------------------

    TEST_F(StateSaverTest, FailedSaveIsShownOnce) {
        block();
        StateSaver saver(blocked_file());

        saver.save(tasks());

        const auto error = saver.take_error();
        ASSERT_TRUE(error.has_value()) << "the user must learn that the state was not saved";
        EXPECT_FALSE(error->empty());
        EXPECT_EQ(saver.take_error(), std::nullopt) << "shown before one command, not before every one";
    }

    TEST_F(StateSaverTest, SameErrorAgainAndAgainIsShownOnce) {
        block();
        StateSaver saver(blocked_file());
        saver.save(tasks());
        ASSERT_TRUE(saver.take_error().has_value());

        saver.save(tasks());
        saver.save(tasks());

        EXPECT_EQ(saver.take_error(), std::nullopt) << "a full disk must not repeat itself after every command";
    }

    TEST_F(StateSaverTest, SeveralFailuresBeforeTakingGiveOneMessage) {
        block();
        StateSaver saver(blocked_file());
        saver.save(tasks());
        saver.save(tasks());
        saver.save(tasks());

        EXPECT_TRUE(saver.take_error().has_value());
        EXPECT_EQ(saver.take_error(), std::nullopt);
    }

    TEST_F(StateSaverTest, FailureAfterASuccessIsShownAgain) {
        block();
        StateSaver saver(blocked_file());
        saver.save(tasks());
        ASSERT_TRUE(saver.take_error().has_value());

        unblock();
        saver.save(tasks());
        ASSERT_EQ(saver.take_error(), std::nullopt) << "the problem went away";

        fs::remove_all(blocker());
        block();
        saver.save(tasks());
        EXPECT_TRUE(saver.take_error().has_value()) << "it came back: that is news for the user";
    }

    TEST_F(StateSaverTest, ErrorIsShownEvenIfALaterSaveSucceeded) {
        block();
        StateSaver saver(blocked_file());
        saver.save(tasks());

        unblock();
        saver.save(tasks());

        EXPECT_TRUE(saver.take_error().has_value()) << "the state was not saved for a while; say so once";
        EXPECT_EQ(saver.take_error(), std::nullopt);
    }

    // --- threads -------------------------------------------------------------------------------

    // The manager calls save() from a worker while the console calls take_error(): this is a
    // smoke test (a data race would need a sanitizer to be seen reliably), but it must not crash.
    TEST_F(StateSaverTest, SaveAndTakeErrorMayRunAtTheSameTime) {
        block();
        StateSaver saver(blocked_file());
        std::atomic<bool> done{false};
        std::thread worker([&] {
            for (int i = 0; i < 200; ++i) {
                saver.save(tasks());
            }
            done = true;
        });

        int shown = 0;
        while (!done) {
            if (saver.take_error()) {
                ++shown;
            }
        }
        worker.join();
        if (saver.take_error()) {
            ++shown;
        }

        EXPECT_EQ(shown, 1) << "one and the same error, shown exactly once";
    }
}
