#pragma once

#include <QObject>

// infra/recordstore 的单元测试。
class TestRecordStore : public QObject {
    Q_OBJECT

private slots:
    void opensInMemory();
    void beginAndFinishRun();
    void appendAndLoadSnapshots();
    void listRunsIsNewestFirst();
    void rejectsWriteWithoutRun();
};
