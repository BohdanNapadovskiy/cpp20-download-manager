#include "gui/task_table_model.hpp"
#include "app/format.hpp"
#include <format>
#include <string>
#include <QString>
#include <QVariant>
#include <QColor>

namespace dm::gui {
    namespace {
        QVariant display_text(const core::TaskInfo &task, int column) {
            switch (column) {
                case TaskTableModel::ID:
                    return task.id;
                case TaskTableModel::File:
                    return QString::fromStdWString(task.target_path.filename().wstring());
                case TaskTableModel::State: {
                    auto text = std::string(app::state_name(task.state));
                    if (task.state == core::TaskState::Retrying) {
                        text += std::format(" #{}", task.attempt);
                    }
                    return QString::fromStdString(text);
                }
                case TaskTableModel::Size: {
                    const auto total_str = (task.total_bytes == 0)
                                               ? "?"
                                               : app::format_bytes(task.total_bytes);
                    return QString::fromStdString(
                        std::format("{} / {}", app::format_bytes(task.downloaded_bytes), total_str));
                }
                case TaskTableModel::Progress:
                    return QString::fromStdString(app::format_progress(task.downloaded_bytes, task.total_bytes));
                case TaskTableModel::Speed:
                    return QString::fromStdString(app::format_speed(task.speed_bps));
                default:
                    return QVariant{};
            }
        }
    }


    TaskTableModel::TaskTableModel(QObject *parent) : QAbstractTableModel(parent) {
    }

    int TaskTableModel::rowCount(const QModelIndex &parent) const {
        if (parent.isValid()) {
            return 0;
        }
        return static_cast<int>(rows_.size());
    }

    int TaskTableModel::columnCount(const QModelIndex &parent) const {
        if (parent.isValid()) {
            return 0;
        }
        return ColumnCount;
    }

    QVariant TaskTableModel::data(const QModelIndex &index, int role) const {
        if (!index.isValid()) {
            return QVariant{};
        }
        const auto &task = rows_.at(static_cast<std::size_t>(index.row()));
        const auto column = index.column();
        switch (role) {
            case Qt::DisplayRole:
                return display_text(task, column);
            case Qt::ToolTipRole:
                if (column == TaskTableModel::State && task.state == core::TaskState::Failed
                    && !task.error_message.empty()) {
                    return QString::fromStdString(task.error_message);
                }
                return QVariant{};
            case Qt::ForegroundRole:
                if (task.state == core::TaskState::Failed) {
                    return QColor(Qt::red);
                }
                if (task.state == core::TaskState::Canceled || task.state == core::TaskState::Completed) {
                    return QColor(Qt::gray);
                }
                return QVariant{};
            case Qt::UserRole: {
                if (column != TaskTableModel::Progress) {
                    return QVariant{};
                }
                if (const auto percent = app::progress_percent(task.downloaded_bytes, task.total_bytes)) {
                    return QVariant{*percent};
                }
                return QVariant{};
            }
            default:
                return QVariant{};
        }
    }

    QVariant TaskTableModel::headerData(int section, Qt::Orientation orientation, int role) const {
        if (orientation != Qt::Horizontal || role != Qt::DisplayRole) {
            return QVariant{};
        }
        switch (section) {
            case Column::ID:
                return QStringLiteral("ID");
            case Column::File:
                return QStringLiteral("File");
            case Column::State:
                return QStringLiteral("State");
            case Column::Size:
                return QStringLiteral("Size");
            case Column::Progress:
                return QStringLiteral("Progress");
            case Column::Speed:
                return QStringLiteral("Speed");
            default:
                return QVariant{};
        }
    }

    std::optional<core::TaskId> TaskTableModel::task_id(int row) const {
        if (row < 0 || row >= static_cast<int>(rows_.size())) {
            return std::nullopt;
        }
        return rows_[static_cast<std::size_t>(row)].id;
    }

    void TaskTableModel::update(std::vector<core::TaskInfo> tasks) {
        const int old = static_cast<int>(rows_.size());
        if (static_cast<int>(tasks.size()) > old) {
            beginInsertRows(QModelIndex(), old, static_cast<int>(tasks.size() - 1));
            rows_ = std::move(tasks);
            endInsertRows();
        } else {
            rows_ = std::move(tasks);
        }
        if (old > 0) {
            dataChanged(index(0, 0), index(old - 1, ColumnCount - 1));
        }
    }
}
