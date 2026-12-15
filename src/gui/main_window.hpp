#pragma once
#include <QMainWindow>
#include <QWidget>

namespace dm::gui {
    class MainWindow : public QMainWindow {
        Q_OBJECT
    public:
        explicit MainWindow(QWidget* parent = nullptr);
    };
}
