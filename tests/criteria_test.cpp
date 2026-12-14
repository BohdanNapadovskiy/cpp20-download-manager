#include "core/download_manager.hpp"
#include "core/http_transfer.hpp"
#include "core/state_store.hpp"
#include "test_printers.hpp"
#include "test_sandbox.hpp"
#include "test_server.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <functional>
#include <future>
#include <iterator>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

namespace fs = std::filesystem;
using namespace std::chrono_literals;

using dm::core::DownloadManager;
using dm::core::RetryPolicy;
using dm::core::TaskId;
using dm::core::TaskInfo;
using dm::core::TaskState;

// The readiness criteria of README ("Критерій готовності"), checked end to end: the manager with
// the real download_once, a local HTTP server and real files, nothing faked.
//   * after resuming, the file is byte for byte the original: after a pause, after the program
//     stopped mid-download and started again from state.json, and after it was killed (state.json
//     still says "Downloading");
//   * no more downloads run at the same time than the manager has workers: counted on the
//     server, and the limit is actually reached;
//   * destroying the manager stops running downloads and joins the workers promptly, and the
//     received bytes stay in the .part files for the next run.
// Routes:
//   /gated    1 MiB with an ETag, honours Range; sends the first half and then waits until the
//             test opens the gate, so a download can be stopped at a known point
//   /slow     1 MiB, honours Range, sent in pieces with short pauses; counts how many responses
//             are being sent at the same time
//   /endless  announces 1 GiB and keeps sending until the client goes away
namespace {
    constexpr std::size_t file_size = 1024 * 1024;
    constexpr std::size_t gate_at = file_size / 2;
    constexpr std::size_t chunk_size = 16 * 1024;           // file_size is a multiple of it
    constexpr std::size_t endless_size = 1024 * file_size;
    constexpr auto timeout = 30s;            // a whole download, generous for a busy machine
    constexpr auto stop_deadline = 5s;       // curl's progress callback runs at least once a second
    const std::string etag = "\"v1\"";

    std::string read_file(const fs::path& path) {
        std::ifstream in(path, std::ios::binary);
        return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    }

    std::uintmax_t size_or_zero(const fs::path& path) {
        std::error_code ec;
        const auto size = fs::file_size(path, ec);
        return ec ? 0 : size;
    }

    fs::path part_of(fs::path target) {
        target += ".part";
        return target;
    }

    // Short delays: a test must not wait seconds if a request happens to fail once.
    RetryPolicy fast_retries() {
        return RetryPolicy{.max_attempts = 5, .initial_delay = 50ms, .max_delay = 200ms};
    }

    class CriteriaTest : public dm::test::SandboxTest {
    protected:
        void SetUp() override {
            SandboxTest::SetUp();
            auto& server = server_.server();

            server.Get("/gated", [this](const httplib::Request& req, httplib::Response& res) {
                record(req);
                res.set_header("ETag", etag);
                res.set_content_provider(
                        content_.size(), "application/octet-stream",
                        [this](std::size_t offset, std::size_t length, httplib::DataSink& sink) {
                            while (offset >= gate_at && !gate_open_ && !stopping_) {
                                if (!sink.is_writable()) {
                                    return false;
                                }
                                std::this_thread::sleep_for(10ms);
                            }
                            if (stopping_) {
                                return false;
                            }
                            // Never past the gate in one piece: the half before it arrives whole.
                            std::size_t size = std::min(chunk_size, length);
                            if (offset < gate_at) {
                                size = std::min(size, gate_at - offset);
                            }
                            return sink.write(content_.data() + offset, size);
                        });
            });

            server.Get("/slow", [this](const httplib::Request& req, httplib::Response& res) {
                record(req);
                // The response stops counting just before its last piece is written, so the
                // client cannot start its next download while this one still counts.
                auto counted = std::make_shared<std::atomic<bool>>(true);
                enter();
                res.set_content_provider(
                        content_.size(), "application/octet-stream",
                        [this, counted](std::size_t offset, std::size_t length, httplib::DataSink& sink) {
                            if (stopping_) {
                                return false;
                            }
                            std::this_thread::sleep_for(2ms);
                            const std::size_t size = std::min(chunk_size, length);
                            if (offset + size >= content_.size() && counted->exchange(false)) {
                                leave();
                            }
                            return sink.write(content_.data() + offset, size);
                        },
                        [this, counted](bool) {
                            if (counted->exchange(false)) {
                                leave();
                            }
                        });
            });

            server.Get("/endless", [this](const httplib::Request& req, httplib::Response& res) {
                record(req);
                res.set_content_provider(
                        endless_size, "application/octet-stream",
                        [this](std::size_t offset, std::size_t length, httplib::DataSink& sink) {
                            if (stopping_) {
                                return false;
                            }
                            std::this_thread::sleep_for(2ms);
                            const std::size_t start = offset % content_.size();
                            return sink.write(content_.data() + start, std::min(chunk_size, length));
                        });
            });

            server_.start();
        }

        void TearDown() override {
            stopping_ = true;           // ends a held or endless response before the managers go
            restarted_.reset();
            manager_.reset();
            server_.stop();
            SandboxTest::TearDown();
        }

        fs::path target(const std::string& name) const { return sandbox() / name; }
        fs::path state_file() const { return sandbox() / "state.json"; }
        std::string url(const std::string& path) const { return server_.url(path); }

        DownloadManager& start_manager(std::size_t threads) {
            manager_.emplace(dm::core::download_once, threads, fast_retries(),
                             [this](const std::vector<TaskInfo>& tasks) {
                                 (void)dm::core::save_state(state_file(), tasks);
                             });
            return *manager_;
        }

        void open_gate() { gate_open_ = true; }

        // Polls snapshot() until the task satisfies `condition`; false after the timeout.
        static bool wait_until(const DownloadManager& manager, TaskId id,
                               const std::function<bool(const TaskInfo&)>& condition) {
            const auto deadline = std::chrono::steady_clock::now() + timeout;
            while (std::chrono::steady_clock::now() < deadline) {
                for (const TaskInfo& info : manager.snapshot()) {
                    if (info.id == id && condition(info)) {
                        return true;
                    }
                }
                std::this_thread::sleep_for(5ms);
            }
            return false;
        }

        static bool wait_for_state(const DownloadManager& manager, TaskId id, TaskState state) {
            return wait_until(manager, id, [state](const TaskInfo& info) { return info.state == state; });
        }

        static std::optional<TaskInfo> find(const DownloadManager& manager, TaskId id) {
            for (const TaskInfo& info : manager.snapshot()) {
                if (info.id == id) {
                    return info;
                }
            }
            return std::nullopt;
        }

        struct Seen {
            std::string range;
            std::string if_range;
        };

        std::vector<Seen> requests() const {
            std::scoped_lock lock(mutex_);
            return requests_;
        }

        int max_active() const {
            std::scoped_lock lock(mutex_);
            return max_active_;
        }

        const std::string content_ = dm::test::make_content(file_size);
        std::optional<DownloadManager> manager_;
        std::optional<DownloadManager> restarted_;
        std::atomic<bool> stopping_{false};

    private:
        void record(const httplib::Request& req) {
            std::scoped_lock lock(mutex_);
            requests_.push_back({req.get_header_value("Range"), req.get_header_value("If-Range")});
        }

        void enter() {
            std::scoped_lock lock(mutex_);
            ++active_;
            max_active_ = std::max(max_active_, active_);
        }

        void leave() {
            std::scoped_lock lock(mutex_);
            --active_;
        }

        dm::test::TestServer server_;
        std::atomic<bool> gate_open_{false};
        mutable std::mutex mutex_;
        std::vector<Seen> requests_;
        int active_ = 0;
        int max_active_ = 0;
    };

    // --- after resuming, the file is the original ---------------------------------------------

    TEST_F(CriteriaTest, FileResumedAfterPauseIsTheOriginal) {
        DownloadManager& manager = start_manager(1);
        const TaskId id = manager.add(url("/gated"), target("file.bin"));
        ASSERT_TRUE(wait_until(manager, id, [](const TaskInfo& info) { return info.downloaded_bytes >= gate_at; }));

        ASSERT_TRUE(manager.pause(id));
        ASSERT_TRUE(wait_for_state(manager, id, TaskState::Paused));
        ASSERT_EQ(size_or_zero(part_of(target("file.bin"))), gate_at) << "the first half waits in the .part";

        open_gate();
        ASSERT_TRUE(manager.resume(id));
        ASSERT_TRUE(wait_for_state(manager, id, TaskState::Completed)) << find(manager, id)->error_message;

        EXPECT_TRUE(read_file(target("file.bin")) == content_) << "the file must be byte for byte the original";
        EXPECT_FALSE(fs::exists(part_of(target("file.bin"))));
        const auto seen = requests();
        ASSERT_EQ(seen.size(), 2u);
        EXPECT_EQ(seen[1].range, "bytes=" + std::to_string(gate_at) + "-") << "only the rest is asked for";
        EXPECT_EQ(seen[1].if_range, etag);
    }

    TEST_F(CriteriaTest, FileResumedAfterRestartIsTheOriginal) {
        TaskId id = 0;
        {
            DownloadManager& first_run = start_manager(1);
            id = first_run.add(url("/gated"), target("file.bin"));
            ASSERT_TRUE(wait_until(first_run, id, [](const TaskInfo& info) { return info.downloaded_bytes >= gate_at; }));
        }
        manager_.reset();   // the program ends mid-download
        ASSERT_EQ(size_or_zero(part_of(target("file.bin"))), gate_at) << "the first half stays on disk";

        const auto loaded = dm::core::load_state(state_file());
        ASSERT_TRUE(loaded.success) << loaded.error_message;
        ASSERT_EQ(loaded.tasks.size(), 1u);

        open_gate();
        restarted_.emplace(dm::core::download_once, 1, fast_retries());
        ASSERT_EQ(restarted_->restore(loaded.tasks), 1u);
        ASSERT_TRUE(wait_for_state(*restarted_, id, TaskState::Completed))
                << "a task that was downloading must continue after a restart: "
                << ::testing::PrintToString(find(*restarted_, id)->state);

        EXPECT_TRUE(read_file(target("file.bin")) == content_) << "the file must be byte for byte the original";
        const auto seen = requests();
        ASSERT_EQ(seen.size(), 2u);
        EXPECT_EQ(seen[1].range, "bytes=" + std::to_string(gate_at) + "-") << "only the rest is asked for";
        EXPECT_EQ(seen[1].if_range, etag) << "the validator survives the restart in state.json";
    }

    // A killed process (closed console window, second Ctrl+C) leaves state.json as it was at the
    // last change: the task is still "Downloading" there. After a restart it must be queued again.
    TEST_F(CriteriaTest, FileResumedAfterAKilledProcessIsTheOriginal) {
        TaskId id = 0;
        std::string state_when_killed;
        {
            DownloadManager& first_run = start_manager(1);
            id = first_run.add(url("/gated"), target("file.bin"));
            ASSERT_TRUE(wait_until(first_run, id, [](const TaskInfo& info) { return info.downloaded_bytes >= gate_at; }));
            state_when_killed = read_file(state_file());
        }
        manager_.reset();
        std::ofstream(state_file(), std::ios::binary | std::ios::trunc) << state_when_killed;   // as if never shut down

        ASSERT_NE(state_when_killed.find("\"Downloading\""), std::string::npos)
                << "the state a killed process leaves behind:\n" << state_when_killed;

        const auto loaded = dm::core::load_state(state_file());
        ASSERT_TRUE(loaded.success) << loaded.error_message;
        ASSERT_EQ(loaded.tasks.size(), 1u);

        open_gate();
        restarted_.emplace(dm::core::download_once, 1, fast_retries());
        ASSERT_EQ(restarted_->restore(loaded.tasks), 1u);
        ASSERT_TRUE(wait_for_state(*restarted_, id, TaskState::Completed))
                << "README: a task that was downloading is queued again after a restart, now "
                << ::testing::PrintToString(find(*restarted_, id)->state);

        EXPECT_TRUE(read_file(target("file.bin")) == content_) << "the file must be byte for byte the original";
        const auto seen = requests();
        ASSERT_EQ(seen.size(), 2u);
        EXPECT_EQ(seen[1].range, "bytes=" + std::to_string(gate_at) + "-") << "only the rest is asked for";
    }

    // --- the limit of parallel downloads ------------------------------------------------------

    TEST_F(CriteriaTest, ParallelDownloadsNeverExceedTheLimit) {
        constexpr std::size_t threads = 3;
        constexpr int tasks = 10;
        DownloadManager& manager = start_manager(threads);
        std::vector<TaskId> ids;
        for (int i = 0; i < tasks; ++i) {
            ids.push_back(manager.add(url("/slow"), target("file" + std::to_string(i) + ".bin")));
        }

        for (const TaskId id : ids) {
            ASSERT_TRUE(wait_for_state(manager, id, TaskState::Completed)) << "task " << id;
        }

        EXPECT_EQ(max_active(), static_cast<int>(threads))
                << "never more than the limit, and with 10 tasks the limit is reached";
        for (int i = 0; i < tasks; ++i) {
            EXPECT_TRUE(read_file(target("file" + std::to_string(i) + ".bin")) == content_) << "file " << i;
        }
    }

    // --- shutting down -----------------------------------------------------------------------

    TEST_F(CriteriaTest, DestroyingTheManagerStopsAndJoinsRunningDownloads) {
        DownloadManager& manager = start_manager(3);
        std::vector<TaskId> ids;
        for (int i = 0; i < 3; ++i) {
            ids.push_back(manager.add(url("/endless"), target("big" + std::to_string(i) + ".bin")));
        }
        for (const TaskId id : ids) {
            ASSERT_TRUE(wait_until(manager, id, [](const TaskInfo& info) { return info.downloaded_bytes > 0; }));
        }

        // The destructor runs on another thread, so a destructor that never returns fails the
        // test instead of hanging it. If it does hang, the server is stopped to end the downloads,
        // so the test can still finish.
        const auto started = std::chrono::steady_clock::now();
        auto destroyed = std::async(std::launch::async, [this] { manager_.reset(); });
        const bool in_time = destroyed.wait_for(stop_deadline) == std::future_status::ready;
        if (!in_time) {
            stopping_ = true;
        }
        destroyed.get();
        const auto elapsed = std::chrono::steady_clock::now() - started;

        EXPECT_TRUE(in_time) << "the destructor took "
                             << std::chrono::duration_cast<std::chrono::milliseconds>(elapsed).count()
                             << " ms; running downloads must be interrupted, not waited for";
        for (int i = 0; i < 3; ++i) {
            EXPECT_GT(size_or_zero(part_of(target("big" + std::to_string(i) + ".bin"))), 0u)
                    << "the received bytes stay for the next run";
        }
    }
}
