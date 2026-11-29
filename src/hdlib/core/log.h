#pragma once

// 分级日志。以实例使用，不做全局单例：日志属于被注入的服务，
// 保持全局无可变状态（见概要设计 §4.1 对公共耦合的排除）。

#include <QFile>
#include <QMutex>
#include <QString>

#include <functional>

enum class LogLevel {
    Debug,
    Info,
    Warn,
    Error,
};

class Log {
public:
    // 接收一条已通过级别过滤的日志。用于测试替换输出目的地。
    using Sink = std::function<void(LogLevel, const QString &module, const QString &message)>;

    explicit Log(LogLevel level = LogLevel::Info);
    ~Log();

    Log(const Log &) = delete;
    Log &operator=(const Log &) = delete;

    void setLevel(LogLevel level);
    LogLevel level() const;

    // 写入文件；传空串表示输出到标准错误。打开失败时退回标准错误。
    bool setFile(const QString &path);

    // 替换输出接收器；传空函数恢复默认输出。
    void setSink(Sink sink);

    void write(LogLevel level, const QString &module, const QString &message);
    void debug(const QString &module, const QString &message);
    void info(const QString &module, const QString &message);
    void warn(const QString &module, const QString &message);
    void error(const QString &module, const QString &message);

    // 级别名称，用于输出与测试。
    static QString levelName(LogLevel level);

    // 完整的一行：时间 级别 [模块] 消息。
    static QString format(LogLevel level, const QString &module, const QString &message);

private:
    mutable QMutex m_mutex;
    LogLevel m_level;
    Sink m_sink;
    QFile m_file;
};
