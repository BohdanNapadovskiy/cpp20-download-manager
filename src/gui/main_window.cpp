#include "gui/main_window.hpp"

namespace dm::gui {
    MainWindow::MainWindow(QWidget *parent)
        : QMainWindow(parent) {
        setWindowTitle("Download Manager");
        resize(800, 400);
    }
}
