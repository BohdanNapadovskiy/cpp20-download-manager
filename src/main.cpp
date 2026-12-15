#include "cli/command_processor.hpp"
#include "cli/console.hpp"
#include "app/state_saver.hpp"
#include "core/curl_global.hpp"
#include "core/download_manager.hpp"
#include "core/state_store.hpp"

#include <exception>
#include <filesystem>
#include <iostream>
#include <string>
#include <system_error>
#include <vector>

namespace {
    constexpr std::size_t thread_count = 3;
}

int main() {
    try {
        dm::core::CurlGlobal curl_global;
        dm::cli::ConsoleSession console;
        // Раніше за менеджер, тож знищиться пізніше: Ctrl+C під час зупинки потоків ще перехоплюється.
        dm::cli::InterruptGuard interrupt;

        const std::filesystem::path downloads_dir = "downloads";
        const std::filesystem::path state_file = downloads_dir / "state.json";

        // Читаємо до створення менеджера: restore() викличе слухача, і той перезапише state.json.
        auto loaded = dm::core::load_state(state_file);
        if (!loaded.success) {
            std::cout << loaded.error_message << "\nstarting with an empty task list\n";
        }

        // saver оголошений перед менеджером, тож знищиться після нього:
        // потоки менеджера викликають слухача аж до свого завершення.
        dm::app::StateSaver saver(state_file);
        dm::core::DownloadManager manager(
            dm::core::download_once, thread_count, dm::core::RetryPolicy{},
            [&saver](const std::vector<dm::core::TaskInfo> &tasks) { saver.save(tasks); });

        if (const auto restored = manager.restore(std::move(loaded.tasks)); restored > 0) {
            std::cout << "restored " << restored << " tasks\n";
        }

        dm::cli::CommandProcessor commands(manager, downloads_dir, [](const std::filesystem::path &path) {
            std::error_code ec;
            return std::filesystem::exists(path, ec) || ec;
        });

        std::cout << "type help for the list of commands\n";
        std::string line;
        while (!interrupt.interrupted()) {
            std::cout << "> " << std::flush;
            if (!std::getline(std::cin, line)) {
                break;
            }
            const std::string reply = commands.execute(line);
            if (const auto error = saver.take_error()) {
                std::cout << *error << '\n';
            }
            if (!reply.empty()) {
                std::cout << reply << '\n';
            }
            if (commands.exit_requested()) {
                break;
            }
        }
        // Завжди: обробник Ctrl+C працює в іншому потоці й може поставити прапорець уже після виходу з циклу.
        std::cout << "stopping..." << std::endl;
        return 0;
    } catch (const std::exception &e) {
        std::cerr << e.what() << "\n";
        return 1;
    }
}
