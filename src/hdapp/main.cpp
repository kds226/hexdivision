// 程序入口：解析命令行标志，创建主窗口。

#include <QApplication>
#include <QFile>
#include <QFont>
#include <QPixmap>
#include <QStringList>
#include <QTextStream>
#include <QTimer>

#include "core/log.h"
#include "domain/battlefield.h"
#include "sim/scriptloader.h"
#include "sim/steprunner.h"
#include "ui/mainwindow.h"
#include "version.h"

namespace {

// 打印版本与编译信息后退出，用于构建产物的冒烟检查（不依赖图形环境）。
int printVersion() {
    QTextStream out(stdout);
    out << HD_PROJECT << " " << HD_VERSION << Qt::endl
        << "Qt " << QT_VERSION_STR << " / " << QSysInfo::productType() << Qt::endl;
    return 0;
}

// 无界面推演：加载脚本、按步推进、输出状态报告。用于命令行核对与演示。
int runSimulation(const QString &scriptPath, int steps) {
    QTextStream out(stdout);
    out.setCodec("UTF-8");

    Battlefield field(2000.0, 1200.0);
    Log log(LogLevel::Warn);

    const LoadResult script = ScriptLoader::load(scriptPath, field);
    if (!script.ok) {
        for (const ScriptError &error : script.errors) {
            out << QString::fromUtf8("脚本错误：") << error.message << Qt::endl;
        }
        return 1;
    }

    out << QString::fromUtf8("红方造价 %1，蓝方造价 %2，上限 %3")
               .arg(script.redCost)
               .arg(script.blueCost)
               .arg(script.budget)
        << Qt::endl;

    StepRunner runner(field, script, &log);
    runner.setSeed(12345);
    out << runner.reportText() << Qt::endl;

    for (int i = 0; i < steps && !runner.finished(); ++i) {
        runner.step();
        if ((i + 1) % 25 == 0 || runner.finished()) {
            out << runner.reportText() << Qt::endl;
        }
    }
    return 0;
}

}  // namespace

int main(int argc, char *argv[]) {
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral(HD_PROJECT));
    QApplication::setApplicationVersion(QStringLiteral(HD_VERSION));

    const QStringList args = QApplication::arguments();

    if (args.contains(QStringLiteral("--version"))) {
        return printVersion();
    }

    // --simulate <脚本路径> [--steps N]
    const int simulateIndex = args.indexOf(QStringLiteral("--simulate"));
    if (simulateIndex >= 0 && simulateIndex + 1 < args.size()) {
        int steps = 200;
        const int stepsIndex = args.indexOf(QStringLiteral("--steps"));
        if (stepsIndex >= 0 && stepsIndex + 1 < args.size()) {
            steps = args.at(stepsIndex + 1).toInt();
        }
        return runSimulation(args.at(simulateIndex + 1), steps);
    }

    // 字体按视觉方案的优先级选择，缺字体时回退系统默认
    QFont font = QApplication::font();
    font.setFamilies({QStringLiteral("Source Han Sans SC"), QStringLiteral("Microsoft YaHei"),
                      QStringLiteral("SimHei")});
    font.setPointSize(10);
    QApplication::setFont(font);

    // 统一样式表来自资源文件
    QFile styleFile(QStringLiteral(":/ui/theme.qss"));
    if (styleFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
        app.setStyleSheet(QString::fromUtf8(styleFile.readAll()));
        styleFile.close();
    }

    // 截图模式：载入脚本、推进若干步、抓图后退出，用于核对界面效果
    const int shotIndex = args.indexOf(QStringLiteral("--screenshot"));
    if (shotIndex >= 0 && shotIndex + 1 < args.size()) {
        const QString shotPath = args.at(shotIndex + 1);
        int steps = 0;
        const int shotStepsIndex = args.indexOf(QStringLiteral("--steps"));
        if (shotStepsIndex >= 0 && shotStepsIndex + 1 < args.size()) {
            steps = args.at(shotStepsIndex + 1).toInt();
        }
        MainWindow shotWindow;
        shotWindow.show();
        const int scriptIndex = args.indexOf(QStringLiteral("--script"));
        if (scriptIndex >= 0 && scriptIndex + 1 < args.size()) {
            shotWindow.loadScript(args.at(scriptIndex + 1));
        }
        if (steps > 0) {
            shotWindow.advanceSteps(steps);
        }
        shotWindow.selectFirstUnit();
        QTimer::singleShot(400, &app, [&shotWindow, shotPath, &app]() {
            const QPixmap pixmap = shotWindow.grab();
            pixmap.save(shotPath, "PNG");
            app.quit();
        });
        return app.exec();
    }

    MainWindow window;
    window.show();
    return app.exec();
}
