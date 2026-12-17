#pragma once
#include <QMainWindow>
#include <QWidget>
#include <filesystem>
#include <optional>

#include "app/state_saver.hpp"
#include "core/download_manager.hpp"

class QLineEdit;
class QTableView;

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
        void on_add();
        void on_pause();
        void on_resume();
        void on_cancel();
        [[nodiscard]] std::optional<core::TaskId> selected_task() const;

        core::DownloadManager &manager_;
        app::StateSaver &state_saver_;
        std::filesystem::path downloads_dir_;
        TaskTableModel *model_ = nullptr;
        QTableView *view_ = nullptr;
        QLineEdit *url_edit_ = nullptr;
        QLineEdit *name_edit_ = nullptr;
    };
}
