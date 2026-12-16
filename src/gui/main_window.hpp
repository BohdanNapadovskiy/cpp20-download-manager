#pragma once
#include <QMainWindow>
#include <QWidget>
#include <filesystem>

#include "app/state_saver.hpp"
#include "core/download_manager.hpp"

namespace dm::gui {
    class TaskTableModel;

    class MainWindow : public QMainWindow {
        Q_OBJECT

    public:
        MainWindow(core::DownloadManager &manager,
                   app::StateSaver &state_saver,
                   std::filesystem::path downloads_dir,
                   QWidget *parent = nullptr);

    private:
        void refresh();
        core::DownloadManager &manager_;
        app::StateSaver &state_saver_;
        std::filesystem::path downloads_dir_;
        TaskTableModel* model_ = nullptr;
    };
}
