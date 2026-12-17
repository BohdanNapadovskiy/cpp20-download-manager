#include "gui/task_table_model.hpp"
#include "app/format.hpp"
#include <format>
#include <string>
#include <QString>
#include <QVariant>


namespace dm::gui {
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
        if (role != Qt::DisplayRole) {
            return QVariant{};
        }
        const auto &task = rows_.at(static_cast<std::size_t>(index.row()));
        switch (index.column()) {
            case Column::ID:
                return task.id;
            case Column::File:
                return QString::fromStdWString(task.target_path.filename().wstring());
            case Column::State: {
                auto text = std::string(app::state_name(task.state));
                if (task.state == core::TaskState::Retrying) {
                    text += std::format(" #{}", task.attempt);
                }
                return QString::fromStdString(text);
            }
            case Column::Size: {
                const auto total_str = (task.total_bytes == 0)
                                           ? "?"
                                           : app::format_bytes(task.total_bytes);
                return QString::fromStdString(
                    std::format("{} / {}", app::format_bytes(task.downloaded_bytes), total_str));
            }
            case Column::Progress:
                return QString::fromStdString(app::format_progress(task.downloaded_bytes, task.total_bytes));
            case Column::Speed:
                return QString::fromStdString(app::format_speed(task.speed_bps));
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
