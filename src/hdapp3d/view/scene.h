#pragma once
#include <QString>
#include <QVector3D>
#include <QImage>
#include <QPoint>
#include <functional>
#include <vector>
#include "domain/types.h"

struct SimUnit { QString id; QVector3D pos; float heading; int model; QVector3D color; Side side = Side::Red; QString targetId; };

class QWidget;
class Battlefield;
class BattleScene {
public:
    virtual ~BattleScene() = default;
    virtual QWidget *widget() = 0;
    virtual void setUnits(const std::vector<SimUnit> &units) = 0;
    virtual void setFogEnabled(bool on) = 0;
    virtual bool fogEnabled() const = 0;
    virtual void setDeployMode(bool on) = 0;
    virtual void setOnPick(std::function<void(const QString &)> f) = 0;
    virtual void setOnGroundClick(std::function<void(const QVector3D &)> f) = 0;
    virtual void setOnGroundRightClick(std::function<void(const QVector3D &)> f) = 0;
    virtual void requestUpdate() = 0;
    virtual QImage grab() = 0;
    virtual void addShot(const QVector3D &from, const QVector3D &to) = 0;
    virtual void addExplosion(const QVector3D &pos) = 0;
    virtual QPoint projectToScreen(const QVector3D &world) = 0;
    virtual void setDeployCells(const std::vector<QVector3D> &freeCells) = 0;
    virtual void setOnGroundOrder(std::function<void(const QVector3D &)> f) = 0;
    virtual void setSelected(const QString &id) = 0;
};

BattleScene *createBattleScene();
void registerMapObstacles(Battlefield &field);
