// 程序入口：解析命令行标志，创建主窗口。

#include <QApplication>
#include <QFile>
#include <QFont>
#include <QPixmap>
#include <QStringList>
#include <QTextStream>
#include <QTimer>

#include <memory>

#include "core/log.h"
#include "infra/recordstore.h"
#include "net/client.h"
#include "net/server.h"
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
int runSimulation(const QString &scriptPath, int steps, const QString &recordPath) {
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

    // 需要记录时开一局，每步落库
    RecordStore *store = nullptr;
    int runId = -1;
    if (!recordPath.isEmpty()) {
        store = new RecordStore(recordPath);
        if (!store->isOpen()) {
            out << QString::fromUtf8("打开记录库失败：") << store->lastError() << Qt::endl;
            delete store;
            return 1;
        }
        runId = store->beginRun(script.redCost > 0 ? 3 : 0, 0);
        store->appendSnapshot(runId, runner.snapshot());
    }

    out << runner.reportText() << Qt::endl;

    for (int i = 0; i < steps && !runner.finished(); ++i) {
        runner.step();
        if (store != nullptr) {
            store->appendSnapshot(runId, runner.snapshot());
        }
        if ((i + 1) % 25 == 0 || runner.finished()) {
            out << runner.reportText() << Qt::endl;
        }
    }

    if (store != nullptr) {
        store->finishRun(runId, runner.result(), runner.stepNo());
        out << QString::fromUtf8("已记录到 %1，第 %2 局").arg(recordPath).arg(runId) << Qt::endl;
        delete store;
    }
    return 0;
}

// 回放：列出历史局，或回放指定局。
int runReplay(const QString &databasePath, int runId) {
    QTextStream out(stdout);
    out.setCodec("UTF-8");

    RecordStore store(databasePath);
    if (!store.isOpen()) {
        out << QString::fromUtf8("打开记录库失败：") << store.lastError() << Qt::endl;
        return 1;
    }

    const QVector<RunInfo> runs = store.listRuns();
    if (runs.isEmpty()) {
        out << QString::fromUtf8("库中没有推演记录") << Qt::endl;
        return 0;
    }

    if (runId <= 0) {
        out << QString::fromUtf8("历史记录：") << Qt::endl;
        for (const RunInfo &info : runs) {
            out << QString::fromUtf8("  第 %1 局　%2　共 %3 步　结局 %4")
                       .arg(info.id)
                       .arg(info.startedAt)
                       .arg(info.steps)
                       .arg(info.result)
                << Qt::endl;
        }
        return 0;
    }

    const QVector<Snapshot> snapshots = store.loadRun(runId);
    if (snapshots.isEmpty()) {
        out << QString::fromUtf8("第 %1 局没有快照").arg(runId) << Qt::endl;
        return 1;
    }
    for (const Snapshot &s : snapshots) {
        out << QString::fromUtf8("第 %1 步　红方 %2 / 蓝方 %3")
                   .arg(s.stepNo)
                   .arg(s.redAlive)
                   .arg(s.blueAlive)
            << Qt::endl;
    }
    out << QString::fromUtf8("回放结束，共 %1 步").arg(snapshots.size()) << Qt::endl;
    return 0;
}

// 主机模式：载入脚本、按节拍推进、每步广播快照，并把客户端指令转给推演。
int runHost(const QString &scriptPath, int steps, quint16 port) {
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

    auto runner = std::make_shared<StepRunner>(field, script, &log);
    runner->setSeed(12345);

    auto server = std::make_shared<GameServer>();
    if (!server->listen(port)) {
        out << QString::fromUtf8("监听失败") << Qt::endl;
        return 1;
    }
    out << QString::fromUtf8("主机已监听端口 %1").arg(server->serverPort()) << Qt::endl;

    // 客户端下发的指令转给推演，回执广播回去
    QObject::connect(server.get(), &GameServer::commandReceived, server.get(),
                     [runner, server](const Command &command) {
                         const CommandReceipt receipt = runner->submit(command);
                         server->broadcastReceipt(receipt);
                     });

    server->broadcastSnapshot(runner->snapshot());

    auto stepCount = std::make_shared<int>(0);
    auto timer = new QTimer();
    QObject::connect(timer, &QTimer::timeout, timer, [=]() {
        if (runner->finished() || *stepCount >= steps) {
            timer->stop();
            QTextStream stream(stdout);
            stream.setCodec("UTF-8");
            stream << runner->reportText() << Qt::endl;
            stream.flush();
            // 留出时间把最后一帧发给客户端
            QTimer::singleShot(400, []() { QCoreApplication::quit(); });
            return;
        }
        runner->step();
        ++(*stepCount);
        server->broadcastSnapshot(runner->snapshot());
        for (const CommandReceipt &receipt : runner->takeReceipts()) {
            server->broadcastReceipt(receipt);
        }
    });
    timer->start(50);
    return QCoreApplication::exec();
}

// 客户端模式：连接主机，打印收到的每一步，满步数或超时后退出。
int runJoin(const QString &host, quint16 port, int timeoutMs) {
    QTextStream out(stdout);
    out.setCodec("UTF-8");

    auto client = new GameClient();
    auto received = std::make_shared<int>(0);

    QObject::connect(client, &GameClient::accepted, client, [client, host]() {
        QTextStream out(stdout);
        out.setCodec("UTF-8");
        out << QString::fromUtf8("已接入主机 %1，本端为 %2")
                   .arg(host, client->side() == Side::Red ? QString::fromUtf8("红方")
                                                          : QString::fromUtf8("蓝方"))
            << Qt::endl;
        out.flush();
    });

    QObject::connect(client, &GameClient::rejected, client, [](const QString &reason) {
        QTextStream out(stdout);
        out.setCodec("UTF-8");
        out << QString::fromUtf8("主机拒绝：") << reason << Qt::endl;
        out.flush();
    });

    QObject::connect(client, &GameClient::snapshotReceived, client,
                     [received](const Snapshot &snapshot) {
                         ++(*received);
                         QTextStream out(stdout);
                         out.setCodec("UTF-8");
                         out << QString::fromUtf8("第 %1 步　红方 %2 / 蓝方 %3")
                                    .arg(snapshot.stepNo)
                                    .arg(snapshot.redAlive)
                                    .arg(snapshot.blueAlive)
                             << Qt::endl;
                         out.flush();
                     });

    QObject::connect(client, &GameClient::receiptReceived, client,
                     [](const CommandReceipt &receipt) {
                         QTextStream out(stdout);
                         out.setCodec("UTF-8");
                         out << QString::fromUtf8("回执 %1：%2")
                                    .arg(receipt.id,
                                         receipt.accepted ? QString::fromUtf8("已接受")
                                                          : receipt.reason)
                             << Qt::endl;
                         out.flush();
                     });

    client->connectTo(host, port, Side::Blue);

    QTimer::singleShot(timeoutMs, []() { QCoreApplication::quit(); });
    return QCoreApplication::exec();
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

    // --serve <脚本路径> [--port N] [--steps N]：作为主机广播推演
    const int serveIndex = args.indexOf(QStringLiteral("--serve"));
    if (serveIndex >= 0 && serveIndex + 1 < args.size()) {
        int steps = 200;
        const int stepsIndex = args.indexOf(QStringLiteral("--steps"));
        if (stepsIndex >= 0 && stepsIndex + 1 < args.size()) {
            steps = args.at(stepsIndex + 1).toInt();
        }
        quint16 port = 45454;
        const int portIndex = args.indexOf(QStringLiteral("--port"));
        if (portIndex >= 0 && portIndex + 1 < args.size()) {
            port = static_cast<quint16>(args.at(portIndex + 1).toUShort());
        }
        return runHost(args.at(serveIndex + 1), steps, port);
    }

    // --connect <端口> [--host 地址] [--timeout 毫秒]：作为客户端接入
    const int connectIndex = args.indexOf(QStringLiteral("--connect"));
    if (connectIndex >= 0 && connectIndex + 1 < args.size()) {
        const quint16 port = static_cast<quint16>(args.at(connectIndex + 1).toUShort());
        QString host = QStringLiteral("127.0.0.1");
        const int hostIndex = args.indexOf(QStringLiteral("--host"));
        if (hostIndex >= 0 && hostIndex + 1 < args.size()) {
            host = args.at(hostIndex + 1);
        }
        int timeoutMs = 5000;
        const int timeoutIndex = args.indexOf(QStringLiteral("--timeout"));
        if (timeoutIndex >= 0 && timeoutIndex + 1 < args.size()) {
            timeoutMs = args.at(timeoutIndex + 1).toInt();
        }
        return runJoin(host, port, timeoutMs);
    }

    // --replay <库路径> [--run 局号]：列出历史局或回放指定局
    const int replayIndex = args.indexOf(QStringLiteral("--replay"));
    if (replayIndex >= 0 && replayIndex + 1 < args.size()) {
        int runId = 0;
        const int runIndex = args.indexOf(QStringLiteral("--run"));
        if (runIndex >= 0 && runIndex + 1 < args.size()) {
            runId = args.at(runIndex + 1).toInt();
        }
        return runReplay(args.at(replayIndex + 1), runId);
    }

    // --simulate <脚本路径> [--steps N] [--record 库路径]
    const int simulateIndex = args.indexOf(QStringLiteral("--simulate"));
    if (simulateIndex >= 0 && simulateIndex + 1 < args.size()) {
        int steps = 200;
        const int stepsIndex = args.indexOf(QStringLiteral("--steps"));
        if (stepsIndex >= 0 && stepsIndex + 1 < args.size()) {
            steps = args.at(stepsIndex + 1).toInt();
        }
        QString recordPath;
        const int recordIndex = args.indexOf(QStringLiteral("--record"));
        if (recordIndex >= 0 && recordIndex + 1 < args.size()) {
            recordPath = args.at(recordIndex + 1);
        }
        return runSimulation(args.at(simulateIndex + 1), steps, recordPath);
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
