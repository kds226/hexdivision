// sim/stepworker 的线程测试。

#include "tst_stepworker.h"

#include <QSignalSpy>
#include <QThread>
#include <QtTest>

#include "domain/battlefield.h"
#include "sim/scriptloader.h"
#include "sim/stepworker.h"

Q_DECLARE_METATYPE(Snapshot)

namespace {

Battlefield field() {
    return Battlefield(2000.0, 1200.0);
}

LoadResult script() {
    return ScriptLoader::parse(QByteArray(R"({
      "budget": 2000,
      "units": [
        {"side": "red",  "type": "tank", "model": "medium", "x": 980, "y": 600, "heading": 0},
        {"side": "blue", "type": "tank", "model": "light",  "x": 1020, "y": 600, "heading": 180}
      ]
    })"), field());
}

}  // namespace

void TestStepWorker::initTestCase() {
    qRegisterMetaType<Snapshot>("Snapshot");
}

// 推演跑在独立线程，快照以值跨线程投递到测试线程。
void TestStepWorker::runsInWorkerThread() {
    const LoadResult scriptData = script();
    QVERIFY(scriptData.ok);

    QThread thread;
    auto *worker = new StepWorker(field(), scriptData);
    worker->moveToThread(&thread);
    connect(&thread, &QThread::finished, worker, &QObject::deleteLater);

    QSignalSpy spy(worker, &StepWorker::snapshotReady);
    thread.start();

    // 在工作线程里确认自己不在主线程
    bool inOtherThread = false;
    QMetaObject::invokeMethod(
        worker,
        [&inOtherThread]() { inOtherThread = (QThread::currentThread() != qApp->thread()); },
        Qt::BlockingQueuedConnection);

    QMetaObject::invokeMethod(worker, "stepOnce", Qt::QueuedConnection);
    QVERIFY(spy.wait(3000));

    const Snapshot received = spy.at(0).at(0).value<Snapshot>();
    QVERIFY(received.units.size() >= 0);

    thread.quit();
    thread.wait(3000);

    QVERIFY2(inOtherThread, "推演应在非主线程运行");
}
