#pragma once

#include <QObject>

// sim/stepworker 的线程测试：验证推演在独立线程运行、快照跨线程以值投递。
class TestStepWorker : public QObject {
    Q_OBJECT

private slots:
    void initTestCase();
    void runsInWorkerThread();
};
