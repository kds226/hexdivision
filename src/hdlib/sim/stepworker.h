#pragma once

// 推演线程的门面。StepRunner 本身保持纯类，便于单测；
// 由本类持有它并投递到独立线程运行，界面线程只接收快照。
// 定时器在 start() 中创建，因此归属于工作线程，与推演同一线程驱动。

#include <QObject>
#include <QVector>

#include <memory>

#include "domain/battlefield.h"
#include "domain/command.h"
#include "domain/snapshot.h"
#include "sim/scriptloader.h"
#include "sim/steprunner.h"

class QTimer;

class StepWorker : public QObject {
    Q_OBJECT

public:
    StepWorker(Battlefield field, LoadResult script, QObject *parent = nullptr);
    ~StepWorker() override;

public slots:
    void setSeed(quint32 seed);
    void start(int intervalMs);
    void pause();
    void stepOnce();
    void reset();
    void submitCommand(const Command &command);

signals:
    // 每步产出的不可变快照，跨线程以值传递。
    void snapshotReady(const Snapshot &snapshot);
    void receiptsReady(const QVector<CommandReceipt> &receipts);
    void submitRejected(const CommandReceipt &receipt);
    void finished(Result result);

private:
    void onTick();
    void publish();

    std::unique_ptr<StepRunner> m_runner;
    QTimer *m_timer = nullptr;
    int m_intervalMs = 60;
};
