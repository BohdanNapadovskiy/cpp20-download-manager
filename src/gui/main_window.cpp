#include "gui/main_window.hpp"
#include "gui/task_table_model.hpp"
#include <QStatusBar>
#include <QTableView>
#include <QTimer>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QPushButton>
#include <QLineEdit>
#include <QMessageBox>
#include <QHeaderView>

#include "app/add_download.hpp"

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
        view_->verticalHeader()->setVisible(false);
        view_->setSelectionMode(QAbstractItemView::SingleSelection);
        view_->setSelectionBehavior(QAbstractItemView::SelectRows);
        auto *bottom = new QHBoxLayout();
        main_layout->addLayout(bottom);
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
        statusBar()->showMessage(QString("added %1: %2").arg(*result.id).arg(QString::fromStdWString(result.target.filename())));
        refresh();
    }
}
