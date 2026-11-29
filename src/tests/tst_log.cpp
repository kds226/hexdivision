// core/log 的单元测试。

#include "tst_log.h"

#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

#include "core/log.h"

namespace {

// 收集日志的接收器，用于断言输出内容。
struct Collector {
    QVector<LogLevel> levels;
    QVector<QString> modules;
    QVector<QString> messages;

    Log::Sink sink() {
        return [this](LogLevel level, const QString &module, const QString &message) {
            levels.append(level);
            modules.append(module);
            messages.append(message);
        };
    }
};

}  // namespace

void TestLog::filtersBelowLevel() {
    Log log(LogLevel::Warn);
    Collector c;
    log.setSink(c.sink());

    log.debug(QStringLiteral("unit"), QStringLiteral("d"));
    log.info(QStringLiteral("unit"), QStringLiteral("i"));
    log.warn(QStringLiteral("unit"), QStringLiteral("w"));
    log.error(QStringLiteral("unit"), QStringLiteral("e"));

    // 只留下 WARN 与 ERROR
    QCOMPARE(c.messages.size(), 2);
    QCOMPARE(c.levels.at(0), LogLevel::Warn);
    QCOMPARE(c.levels.at(1), LogLevel::Error);
}

void TestLog::passesAtAndAboveLevel() {
    Log log(LogLevel::Debug);
    Collector c;
    log.setSink(c.sink());

    log.debug(QStringLiteral("m"), QStringLiteral("1"));
    log.info(QStringLiteral("m"), QStringLiteral("2"));

    QCOMPARE(c.messages.size(), 2);
    QCOMPARE(c.modules.at(0), QStringLiteral("m"));
    QCOMPARE(c.messages.at(0), QStringLiteral("1"));

    // 运行期改级别后立即生效
    log.setLevel(LogLevel::Error);
    log.info(QStringLiteral("m"), QStringLiteral("3"));
    QCOMPARE(c.messages.size(), 2);
}

void TestLog::formatsLine() {
    const QString line = Log::format(LogLevel::Warn, QStringLiteral("combat"),
                                     QString::fromUtf8("目标已失效"));
    // 形如 2026-11-29 12:00:00.123 WARN [combat] 目标已失效
    QVERIFY(line.contains(QStringLiteral("WARN")));
    QVERIFY(line.contains(QStringLiteral("[combat]")));
    QVERIFY(line.contains(QString::fromUtf8("目标已失效")));
}

void TestLog::levelNames() {
    QCOMPARE(Log::levelName(LogLevel::Debug), QStringLiteral("DEBUG"));
    QCOMPARE(Log::levelName(LogLevel::Info), QStringLiteral("INFO"));
    QCOMPARE(Log::levelName(LogLevel::Warn), QStringLiteral("WARN"));
    QCOMPARE(Log::levelName(LogLevel::Error), QStringLiteral("ERROR"));
}

// 写入文件时，文件内容应包含模块名与消息。
void TestLog::fileOutput() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("run.log"));

    {
        Log log(LogLevel::Info);
        QVERIFY(log.setFile(path));
        log.info(QStringLiteral("step"), QString::fromUtf8("推演开始"));
    }

    QFile f(path);
    QVERIFY(f.open(QIODevice::ReadOnly | QIODevice::Text));
    const QString content = QString::fromUtf8(f.readAll());
    f.close();

    QVERIFY(content.contains(QStringLiteral("[step]")));
    QVERIFY(content.contains(QString::fromUtf8("推演开始")));
    QVERIFY(content.contains(QStringLiteral("INFO")));
}
