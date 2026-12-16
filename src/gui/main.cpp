#include "gui/main_window.hpp"
#include "core/curl_global.hpp"
#include "app/state_saver.hpp"
#include "core/download_manager.hpp"
#include "core/state_store.hpp"
#include "app/defaults.hpp"

#include <QApplication>
#include <QMessageBox>
#include <QString>
#include <QStatusBar>
#include <exception>
#include <vector>
#include <filesystem>

int main(int argc, char *argv[]) {
    QApplication app(argc, argv);
    try {
        dm::core::CurlGlobal curl;
        const auto json_file = std::filesystem::path(dm::app::downloads_dir) / dm::app::state_file_name;
        auto loaded = dm::core::load_state(json_file);
        QString load_state_error;
        if (!loaded.success) {
            load_state_error = QString::fromStdString(loaded.error_message);
        }
        dm::app::StateSaver saver(json_file);
        dm::core::DownloadManager manager(dm::core::download_once, dm::app::default_thread_count, dm::core::RetryPolicy{},
                                          [&saver](const std::vector<dm::core::TaskInfo> &tasks) {
                                              saver.save(tasks);
                                          });
        auto restored = manager.restore(std::move(loaded.tasks));
        dm::gui::MainWindow window(manager, saver, dm::app::downloads_dir);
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
