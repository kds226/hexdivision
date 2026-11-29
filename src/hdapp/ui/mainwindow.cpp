#include "ui/mainwindow.h"

#include <QLabel>
#include <QVBoxLayout>
#include <QWidget>

#include "../version.h"

MainWindow::MainWindow(QWidget *parent) : QMainWindow(parent) {
    setWindowTitle(QString::fromUtf8(HD_PROJECT " · 可视化兵力部署与推演仿真系统")
                       + QStringLiteral(" v") + QStringLiteral(HD_VERSION));
    resize(1280, 720);

    auto *central = new QWidget(this);
    auto *layout = new QVBoxLayout(central);

    auto *hint = new QLabel(QString::fromUtf8("工程骨架就绪，等待实现战场视图"), central);
    hint->setAlignment(Qt::AlignCenter);
    layout->addWidget(hint);

    setCentralWidget(central);
}
