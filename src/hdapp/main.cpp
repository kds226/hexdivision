// 程序入口：解析命令行标志，创建主窗口。

#include <QApplication>
#include <QStringList>
#include <QTextStream>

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

    MainWindow window;
    window.show();
    return app.exec();
}
