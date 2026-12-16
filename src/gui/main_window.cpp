#include "gui/main_window.hpp"
#include "gui/task_table_model.hpp"
#include <QStatusBar>
#include <QTableView>
#include <QTimer>

namespace dm::gui {
    MainWindow::MainWindow(core::DownloadManager &manager,
                           app::StateSaver &state_saver,
                           std::filesystem::path downloads_dir,
                           QWidget *parent)
        : QMainWindow(parent),
          manager_(manager),
          state_saver_(state_saver),
          downloads_dir_(std::move(downloads_dir)) {
        model_ = new TaskTableModel(this);
        auto* view = new QTableView(this);
        view->setModel(model_);
        view->setSelectionMode(QAbstractItemView::SingleSelection);
        view->setSelectionBehavior(QAbstractItemView::SelectRows);
        setCentralWidget(view);
        auto* timer = new QTimer(this);
        connect(timer, &QTimer::timeout, this, &MainWindow::refresh);
        timer->start(200);
        refresh();
        setWindowTitle("Download Manager");
        resize(800, 400);
    }

    void MainWindow::refresh() {
        model_->update(manager_.snapshot());
        if (const auto error = state_saver_.take_error()) {
            statusBar()->showMessage(QString::fromStdString(*error));
        }
    }
}
