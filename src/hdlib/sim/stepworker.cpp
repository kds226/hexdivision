#include "sim/stepworker.h"

#include <QTimer>

StepWorker::StepWorker(Battlefield field, LoadResult script, QObject *parent)
    : QObject(parent),
      m_runner(new StepRunner(std::move(field), script, nullptr)) {}

StepWorker::~StepWorker() = default;

// 定时器在此创建，工作在对象所属的线程（推演线程），与 StepRunner 同线程。
void StepWorker::start(int intervalMs) {
    m_intervalMs = intervalMs > 0 ? intervalMs : 60;
    if (m_timer == nullptr) {
        m_timer = new QTimer(this);
        connect(m_timer, &QTimer::timeout, this, &StepWorker::onTick);
    }
    if (m_runner->finished()) {
        return;
    }
    m_timer->start(m_intervalMs);
    publish();
}

void StepWorker::pause() {
    if (m_timer != nullptr) {
        m_timer->stop();
    }
}

void StepWorker::stepOnce() {
    if (m_runner->finished()) {
        return;
    }
    m_runner->step();
    publish();
}

void StepWorker::reset() {
    pause();
    m_runner->reset();
    publish();
}

void StepWorker::setSeed(quint32 seed) {
    m_runner->setSeed(seed);
}

void StepWorker::submitCommand(const Command &command) {
    const CommandReceipt receipt = m_runner->submit(command);
    if (!receipt.accepted) {
        emit submitRejected(receipt);
    }
}

void StepWorker::onTick() {
    if (m_runner->finished()) {
        if (m_timer != nullptr) {
            m_timer->stop();
        }
        return;
    }
    m_runner->step();
    publish();
}

// 每步把快照与回执一起投给界面线程。快照是值，接收方拿到的是一份副本。
void StepWorker::publish() {
    emit snapshotReady(m_runner->snapshot());

    const QVector<CommandReceipt> receipts = m_runner->takeReceipts();
    if (!receipts.isEmpty()) {
        emit receiptsReady(receipts);
    }

    if (m_runner->finished()) {
        if (m_timer != nullptr) {
            m_timer->stop();
        }
        emit finished(m_runner->result());
    }
}
