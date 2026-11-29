#pragma once

// 推演记录与回放。每局写一条 run 记录，每一步写一条快照与逐单元状态。
// 快照复用联机协议的序列化，两种用途共用同一份 JSON 结构。

#include <QDateTime>
#include <QString>
#include <QVector>

#include "domain/snapshot.h"
#include "domain/types.h"

// 一局的概要信息，用于历史列表。
struct RunInfo {
    int id = 0;
    QString startedAt;
    QString result;
    int steps = 0;
    int redUnits = 0;
    int blueUnits = 0;
};

class RecordStore {
public:
    // 打开或新建数据库文件。路径为 ":memory:" 时使用内存库，便于测试。
    explicit RecordStore(const QString &databasePath);
    ~RecordStore();

    RecordStore(const RecordStore &) = delete;
    RecordStore &operator=(const RecordStore &) = delete;

    bool isOpen() const;
    QString lastError() const { return m_lastError; }

    // 开一局，返回局号；失败返回 -1。
    int beginRun(int redUnits, int blueUnits);

    // 追加一步。局未开或写入失败返回 false。
    bool appendSnapshot(int runId, const Snapshot &snapshot);

    // 收尾，写入结局与总步数。
    bool finishRun(int runId, Result result, int steps);

    // 历史局列表，按局号倒序。
    QVector<RunInfo> listRuns() const;

    // 读出某一局的全部快照，按步号升序。
    QVector<Snapshot> loadRun(int runId) const;

private:
    bool createTables();
    void setError(const QString &message);

    QString m_connectionName;
    QString m_lastError;
};
