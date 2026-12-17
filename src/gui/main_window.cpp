#include "gui/main_window.hpp"
#include "gui/task_table_model.hpp"
#include "app/add_download.hpp"
#include "gui/progress_delegate.hpp"
#include <QStatusBar>
#include <QTableView>
#include <QTimer>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QPushButton>
#include <QLineEdit>
#include <QMessageBox>
#include <QHeaderView>
#include <QItemSelectionModel>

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
        auto *central = new QWidget(this);
        auto *main_layout = new QVBoxLayout(central);
        auto *top = new QHBoxLayout();
        url_edit_ = new QLineEdit(central);
        url_edit_->setPlaceholderText("URL (http:// or https://)");
        name_edit_ = new QLineEdit(central);
        name_edit_->setPlaceholderText("file name (optional)");
        auto *add_button = new QPushButton("Add", central);
        connect(add_button, &QPushButton::clicked, this, &MainWindow::on_add);
        connect(url_edit_, &QLineEdit::returnPressed, this, &MainWindow::on_add);
        top->addWidget(url_edit_);
        top->addWidget(name_edit_);
        top->addWidget(add_button);
        main_layout->addLayout(top);
        view_ = new QTableView(central);
        main_layout->addWidget(view_);
        view_->setModel(model_);
        auto *header = view_->horizontalHeader();
        header->setSectionResizeMode(QHeaderView::ResizeToContents);
        header->setSectionResizeMode(TaskTableModel::File, QHeaderView::Stretch);
        view_->setItemDelegateForColumn(TaskTableModel::Progress, new ProgressDelegate(view_));
        header->setSectionResizeMode(TaskTableModel::Progress, QHeaderView::Fixed);
        header->resizeSection(TaskTableModel::Progress, 120);
        view_->verticalHeader()->setVisible(false);
        view_->setSelectionMode(QAbstractItemView::SingleSelection);
        view_->setSelectionBehavior(QAbstractItemView::SelectRows);
        auto *bottom = new QHBoxLayout();
        auto *pause_button = new QPushButton("Pause", central);
        auto *resume_button = new QPushButton("Resume", central);
        auto *cancel_button = new QPushButton("Cancel", central);
        bottom->addWidget(pause_button);
        bottom->addWidget(resume_button);
        bottom->addWidget(cancel_button);
        bottom->addStretch();
        main_layout->addLayout(bottom);
        connect(pause_button, &QPushButton::clicked, this, &MainWindow::on_pause);
        connect(resume_button, &QPushButton::clicked, this, &MainWindow::on_resume);
        connect(cancel_button, &QPushButton::clicked, this, &MainWindow::on_cancel);
        setCentralWidget(central);
        auto *timer = new QTimer(this);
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

    void MainWindow::on_add() {
        const std::string url = url_edit_->text().trimmed().toStdString();
        const std::string name = name_edit_->text().trimmed().toStdString();
        const auto file_name = name.empty() ? std::nullopt : std::optional<std::string_view>(name);
        const auto result = app::add_download(manager_, downloads_dir_, url, file_name, app::taken_on_disk);
        if (!result.ok()) {
            QMessageBox::warning(this, "Add", QString::fromStdString(result.error));
            return;
        }
        url_edit_->clear();
        name_edit_->clear();
        statusBar()->showMessage(
            QString("added %1: %2").arg(*result.id).arg(QString::fromStdWString(result.target.filename())));
        refresh();
    }

    void MainWindow::on_pause() {
        const auto id = selected_task();
        if (!id) {
            QMessageBox::information(this, "Pause", "select a task first");
            return;
        }
        if (!manager_.pause(*id)) {
            QMessageBox::warning(this, "Pause", QString("cannot pause task: %1").arg(*id));
            return;
        }
        refresh();
    }

    void MainWindow::on_resume() {
        const auto id = selected_task();
        if (!id) {
            QMessageBox::information(this, "Resume", "select a task first");
            return;
        }
        if (!manager_.resume(*id)) {
            QMessageBox::warning(this, "Resume", QString("cannot resume task: %1").arg(*id));
            return;
        }
        refresh();
    }

    void MainWindow::on_cancel() {
        const auto id = selected_task();
        if (!id) {
            QMessageBox::information(this, "Cancel", "select a task first");
            return;
        }
        if (!manager_.cancel(*id)) {
            QMessageBox::warning(this, "Cancel", QString("cannot cancel task: %1").arg(*id));
            return;
        }
        refresh();
    }

    std::optional<core::TaskId> MainWindow::selected_task() const {
        auto rows = view_->selectionModel()->selectedRows();
        if (rows.empty()) {
            return std::nullopt;
        }
        return model_->task_id(rows.first().row());
    }
}
