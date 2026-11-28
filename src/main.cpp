// 程序入口：解析命令行标志，创建主窗口。

#include <QApplication>
#include <QStringList>
#include <QTextStream>

#include "app/mainwindow.h"
#include "app/version.h"

namespace {

// 打印版本与编译信息后退出，用于构建产物的冒烟检查（不依赖图形环境）。
int printVersion() {
    QTextStream out(stdout);
    out << HD_PROJECT << " " << HD_VERSION << Qt::endl
        << "Qt " << QT_VERSION_STR << " / " << QSysInfo::productType() << Qt::endl;
    return 0;
}

}  // namespace

int main(int argc, char *argv[]) {
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral(HD_PROJECT));
    QApplication::setApplicationVersion(QStringLiteral(HD_VERSION));

    if (QApplication::arguments().contains(QStringLiteral("--version"))) {
        return printVersion();
    }

    MainWindow window;
    window.show();
    return app.exec();
}
