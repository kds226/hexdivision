#pragma once

#include <QObject>

// domain/unit 的单元测试。
class TestUnit : public QObject {
    Q_OBJECT

private slots:
    void initialValues();
    void speedDegradesWithHp();
    void movesAlongHeading();
    void blockedByTerrain();
    void followsPath();
    void waitsUntilActivated();
    void damageKills();
    void ammoLimit();
    void headingIsNormalized();
    void snapshotFields();
};
