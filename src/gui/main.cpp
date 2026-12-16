#include "gui/main_window.hpp"
#include "core/curl_global.hpp"
#include "app/state_saver.hpp"
#include "core/download_manager.hpp"
#include "core/state_store.hpp"

#include <QApplication>
#include <QMessageBox>
#include <QString>
#include <QStatusBar>
#include <exception>
#include <vector>
#include <filesystem>

namespace {
    constexpr std::size_t thread_count = 3;
}

int main(int argc, char *argv[]) {
    QApplication app(argc, argv);
    try {
        dm::core::CurlGlobal curl;
        const std::filesystem::path downloads_dir = "downloads";
        const std::filesystem::path state_file = downloads_dir / "state.json";
        auto loaded = dm::core::load_state(state_file);
        QString load_state_error;
        if (!loaded.success) {
            load_state_error = QString::fromStdString(loaded.error_message);
        }
        dm::app::StateSaver saver(state_file);
        dm::core::DownloadManager manager(dm::core::download_once, thread_count, dm::core::RetryPolicy{},
                                          [&saver](const std::vector<dm::core::TaskInfo> &tasks) {
                                              saver.save(tasks);
                                          });
        auto restored = manager.restore(std::move(loaded.tasks));
        dm::gui::MainWindow window(manager, saver, downloads_dir);
        window.show();
        if (restored > 0) {
            window.statusBar()->showMessage(QString("restored %1 tasks").arg(restored));
        }
        if (!load_state_error.isEmpty()) {
            window.statusBar()->showMessage(load_state_error);
        }
        return app.exec();
    } catch (const std::exception &e) {
        QMessageBox::critical(nullptr, "Download Manager", QString::fromUtf8(e.what()));
        return 1;
    }
}
