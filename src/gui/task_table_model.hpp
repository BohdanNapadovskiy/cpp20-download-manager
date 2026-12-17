#pragma once
#include <QAbstractTableModel>
#include <vector>
#include <optional>
#include "core/types.hpp"

namespace dm::gui {
    class TaskTableModel : public QAbstractTableModel {
        Q_OBJECT

    public:
        enum Column : int { ID, File, State, Size, Progress, Speed, ColumnCount };
        explicit TaskTableModel(QObject* parent = nullptr);
        [[nodiscard]] int rowCount(const QModelIndex& parent = QModelIndex()) const override;
        [[nodiscard]] int columnCount(const QModelIndex& parent = QModelIndex()) const override;
        [[nodiscard]] QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
        [[nodiscard]] QVariant headerData(int section, Qt::Orientation orientation, int role = Qt::DisplayRole) const override;
        [[nodiscard]] std::optional<core::TaskId> task_id(int row) const;
        void update(std::vector<core::TaskInfo> tasks);
    private:
        std::vector<core::TaskInfo> rows_;
    };
}
