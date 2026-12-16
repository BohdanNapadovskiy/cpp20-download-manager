#include "gui/main_window.hpp"

namespace dm::gui {
    MainWindow::MainWindow(core::DownloadManager &manager,
                           app::StateSaver &state_saver,
                           std::filesystem::path downloads_dir,
                           QWidget *parent)
        : QMainWindow(parent),
          manager_(manager),
          state_saver_(state_saver),
          downloads_dir_(std::move(downloads_dir)) {
        setWindowTitle("Download Manager");
        resize(800, 400);
    }
}
