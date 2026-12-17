#include "gui/progress_delegate.hpp"
#include <QPainter>
#include <QStyleOptionProgressBar>
#include <QApplication>
#include <QStyle>

namespace dm::gui {
    ProgressDelegate::ProgressDelegate(QObject *parent) : QStyledItemDelegate(parent) {
    }

    void ProgressDelegate::paint(QPainter *painter, const QStyleOptionViewItem &option,
                                 const QModelIndex &index) const {
        const auto value = index.data(Qt::UserRole);
        if (!value.isValid()) {
            QStyledItemDelegate::paint(painter, option, index);
            return;
        }
        const auto percent = value.toInt();
        if (option.state.testFlag(QStyle::State_Selected)) {
            painter->fillRect(option.rect, option.palette.highlight());
        }
        QStyleOptionProgressBar bar;
        bar.rect = option.rect.adjusted(2, 2, -2, -2);
        bar.minimum = 0;
        bar.maximum = 100;
        bar.progress = percent;
        bar.text = QString("%1%").arg(percent);
        bar.textVisible = true;
        bar.textAlignment = Qt::AlignCenter;
        bar.state = option.state | QStyle::State_Horizontal;
        const auto style = option.widget ? option.widget->style() : QApplication::style();
        style->drawControl(QStyle::CE_ProgressBar, &bar, painter, option.widget);
    }
}
