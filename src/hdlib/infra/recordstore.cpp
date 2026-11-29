#include "infra/recordstore.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QUuid>
#include <QVariant>

#include "net/protocol.h"

namespace {

QString resultText(Result result) {
    switch (result) {
    case Result::RedWin:
        return QStringLiteral("redWin");
    case Result::BlueWin:
        return QStringLiteral("blueWin");
    case Result::Draw:
        return QStringLiteral("draw");
    case Result::None:
        return QStringLiteral("none");
    }
    return QStringLiteral("none");
}

}  // namespace

RecordStore::RecordStore(const QString &databasePath)
    : m_connectionName(QStringLiteral("hd-record-") +
                       QUuid::createUuid().toString(QUuid::WithoutBraces)) {
    QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), m_connectionName);
    db.setDatabaseName(databasePath);
    if (!db.open()) {
        setError(QString::fromUtf8("打开数据库失败：") + db.lastError().text());
        return;
    }
    createTables();
}

RecordStore::~RecordStore() {
    {
        QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
        if (db.isValid() && db.isOpen()) {
            db.close();
        }
    }
    QSqlDatabase::removeDatabase(m_connectionName);
}

bool RecordStore::isOpen() const {
    const QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    return db.isValid() && db.isOpen();
}

void RecordStore::setError(const QString &message) {
    m_lastError = message;
}

bool RecordStore::createTables() {
    QSqlQuery query(QSqlDatabase::database(m_connectionName));

    const QStringList statements = {
        QStringLiteral("CREATE TABLE IF NOT EXISTS run ("
                       "id INTEGER PRIMARY KEY AUTOINCREMENT,"
                       "started_at TEXT NOT NULL,"
                       "result TEXT NOT NULL DEFAULT 'none',"
                       "steps INTEGER NOT NULL DEFAULT 0,"
                       "red_units INTEGER NOT NULL DEFAULT 0,"
                       "blue_units INTEGER NOT NULL DEFAULT 0)"),
        QStringLiteral("CREATE TABLE IF NOT EXISTS snapshot ("
                       "run_id INTEGER NOT NULL,"
                       "step_no INTEGER NOT NULL,"
                       "payload TEXT NOT NULL,"
                       "PRIMARY KEY (run_id, step_no))"),
        QStringLiteral("CREATE TABLE IF NOT EXISTS unit_state ("
                       "run_id INTEGER NOT NULL,"
                       "step_no INTEGER NOT NULL,"
                       "unit_id TEXT NOT NULL,"
                       "x REAL, y REAL, hp INTEGER, ammo INTEGER,"
                       "PRIMARY KEY (run_id, step_no, unit_id))"),
        QStringLiteral("CREATE INDEX IF NOT EXISTS idx_unit_state_unit "
                       "ON unit_state (run_id, unit_id, step_no)"),
    };

    for (const QString &statement : statements) {
        if (!query.exec(statement)) {
            setError(QString::fromUtf8("建表失败：") + query.lastError().text());
            return false;
        }
    }
    return true;
}

int RecordStore::beginRun(int redUnits, int blueUnits) {
    if (!isOpen()) {
        return -1;
    }
    QSqlQuery query(QSqlDatabase::database(m_connectionName));
    query.prepare(QStringLiteral(
        "INSERT INTO run (started_at, result, steps, red_units, blue_units) "
        "VALUES (:started, 'none', 0, :red, :blue)"));
    query.bindValue(QStringLiteral(":started"),
                    QDateTime::currentDateTime().toString(Qt::ISODate));
    query.bindValue(QStringLiteral(":red"), redUnits);
    query.bindValue(QStringLiteral(":blue"), blueUnits);
    if (!query.exec()) {
        setError(QString::fromUtf8("新增局记录失败：") + query.lastError().text());
        return -1;
    }
    return query.lastInsertId().toInt();
}

bool RecordStore::appendSnapshot(int runId, const Snapshot &snapshot) {
    if (!isOpen() || runId <= 0) {
        return false;
    }

    QSqlDatabase db = QSqlDatabase::database(m_connectionName);
    db.transaction();

    QSqlQuery snapshotQuery(db);
    snapshotQuery.prepare(QStringLiteral(
        "INSERT OR REPLACE INTO snapshot (run_id, step_no, payload) VALUES (:run, :step, :payload)"));
    const QByteArray json =
        QJsonDocument(protocol::snapshotToJson(snapshot)).toJson(QJsonDocument::Compact);
    snapshotQuery.bindValue(QStringLiteral(":run"), runId);
    snapshotQuery.bindValue(QStringLiteral(":step"), snapshot.stepNo);
    snapshotQuery.bindValue(QStringLiteral(":payload"), QString::fromUtf8(json));
    if (!snapshotQuery.exec()) {
        setError(QString::fromUtf8("写入快照失败：") + snapshotQuery.lastError().text());
        db.rollback();
        return false;
    }

    QSqlQuery unitQuery(db);
    unitQuery.prepare(QStringLiteral(
        "INSERT OR REPLACE INTO unit_state (run_id, step_no, unit_id, x, y, hp, ammo) "
        "VALUES (:run, :step, :unit, :x, :y, :hp, :ammo)"));
    for (const UnitSnapshot &unit : snapshot.units) {
        unitQuery.bindValue(QStringLiteral(":run"), runId);
        unitQuery.bindValue(QStringLiteral(":step"), snapshot.stepNo);
        unitQuery.bindValue(QStringLiteral(":unit"), unit.id);
        unitQuery.bindValue(QStringLiteral(":x"), unit.pos.x);
        unitQuery.bindValue(QStringLiteral(":y"), unit.pos.y);
        unitQuery.bindValue(QStringLiteral(":hp"), unit.hp);
        unitQuery.bindValue(QStringLiteral(":ammo"), unit.ammo);
        if (!unitQuery.exec()) {
            setError(QString::fromUtf8("写入单元状态失败：") + unitQuery.lastError().text());
            db.rollback();
            return false;
        }
    }

    db.commit();
    return true;
}

bool RecordStore::finishRun(int runId, Result result, int steps) {
    if (!isOpen() || runId <= 0) {
        return false;
    }
    QSqlQuery query(QSqlDatabase::database(m_connectionName));
    query.prepare(QStringLiteral("UPDATE run SET result = :result, steps = :steps WHERE id = :id"));
    query.bindValue(QStringLiteral(":result"), resultText(result));
    query.bindValue(QStringLiteral(":steps"), steps);
    query.bindValue(QStringLiteral(":id"), runId);
    if (!query.exec()) {
        setError(QString::fromUtf8("更新局记录失败：") + query.lastError().text());
        return false;
    }
    return true;
}

QVector<RunInfo> RecordStore::listRuns() const {
    QVector<RunInfo> runs;
    if (!isOpen()) {
        return runs;
    }
    QSqlQuery query(QSqlDatabase::database(m_connectionName, false));
    if (!query.exec(QStringLiteral(
            "SELECT id, started_at, result, steps, red_units, blue_units "
            "FROM run ORDER BY id DESC"))) {
        return runs;
    }
    while (query.next()) {
        RunInfo info;
        info.id = query.value(0).toInt();
        info.startedAt = query.value(1).toString();
        info.result = query.value(2).toString();
        info.steps = query.value(3).toInt();
        info.redUnits = query.value(4).toInt();
        info.blueUnits = query.value(5).toInt();
        runs.append(info);
    }
    return runs;
}

QVector<Snapshot> RecordStore::loadRun(int runId) const {
    QVector<Snapshot> snapshots;
    if (!isOpen()) {
        return snapshots;
    }
    QSqlQuery query(QSqlDatabase::database(m_connectionName, false));
    query.prepare(QStringLiteral(
        "SELECT payload FROM snapshot WHERE run_id = :run ORDER BY step_no ASC"));
    query.bindValue(QStringLiteral(":run"), runId);
    if (!query.exec()) {
        return snapshots;
    }
    while (query.next()) {
        const QByteArray json = query.value(0).toString().toUtf8();
        const QJsonDocument doc = QJsonDocument::fromJson(json);
        if (!doc.isObject()) {
            continue;
        }
        Snapshot snapshot;
        if (protocol::jsonToSnapshot(doc.object(), &snapshot)) {
            snapshots.append(snapshot);
        }
    }
    return snapshots;
}
