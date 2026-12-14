#pragma once
#include <QString>
#include <QStringList>
#include <QVector3D>
#include <QImage>
#include <QPoint>
#include <functional>
#include <vector>
#include "domain/types.h"

// 渲染层使用的单位视图状态。推演层与渲染层之间只传这个结构，不共享内部对象。
struct SimUnit {
    QString id;
    QVector3D pos;
    float heading = 0.0f;
    int model = 0;              // 渲染模型下标，见 unitModelIndex()
    QVector3D color;            // 保留字段：阵营色
    Side side = Side::Red;
    QString targetId;
    QVector3D targetPos;        // 目标位置；目标不在渲染表里时也能画弹道
    bool hasTargetPos = false;
    bool inForest = false;
    bool forestDetected = false;
    int hp = 0;
    int maxHp = 0;
    int ammo = 0;
    int maxAmmo = 0;
    QString type;               // 领域类型标识，用于弹道种类
    QString modelName;
    QString displayName;        // 型号显示名，用于世界标签
    float range = 0.0f;         // 武器射程，世界单位；0 表示无攻击能力
    float sight = 0.0f;         // 目视半径，世界单位；由型号表 sight 换算，固定火箭炮为 0
    float support = 0.0f;       // 补给车绿圈半径，世界单位；0 表示不是补给车
    int shotsFired = 0;         // 累计开火次数：增量就是「这一步真的打了几发」
};

class QWidget;

class BattleScene {
public:
    virtual ~BattleScene() = default;
    virtual QWidget *widget() = 0;
    virtual void setUnits(const std::vector<SimUnit> &units) = 0;
    /// 下一次 setUnits 视为“换一拨兵”（部署预览→真单位、重开一局），
    /// 消失的旧单位不爆炸、不留残骸。
    virtual void setUnitsSilent() = 0;
    virtual void setFogEnabled(bool on) = 0;
    virtual bool fogEnabled() const = 0;
    /// 新开一局/换方时清空“已探索”记忆，避免上一局或部署态把全图留成半亮。
    virtual void clearFogMemory() {}
    /// 开局三路指引（己方基地 → 三处矿场）；进入战斗后打开。
    virtual void setLaneGuide(bool on) = 0;
    /// 渲染层当前是否看得见该单位；战争迷雾下用于隐藏敌人标签。
    virtual bool unitVisibleById(const QString &id) const = 0;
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

    // ---- 第二批接口：多选、阵营视角、相机与小地图 ----
    virtual void setSelection(const QStringList &ids) = 0;
    virtual void setOnBoxSelect(std::function<void(const QStringList &)> f) = 0;
    virtual void setOnTogglePlay(std::function<void()> f) = 0;
    virtual void setDeployPreview(int modelIndex) = 0;
    virtual void focusOn(const QString &id) = 0;
    virtual void focusAt(const QVector3D &world) = 0;
    virtual void setCameraZoom(float zoom) = 0;
    virtual QVector3D cameraCenter() const = 0;
    virtual float cameraHalfHeight() const = 0;
    virtual float cameraYawDegrees() const = 0;
    virtual void setViewSide(Side side) = 0;
    // 部署预览用的模型编号；-1 表示无
    virtual int deployPreviewModel() const = 0;
    // 某个渲染模型下标对应的视野半径（世界单位），供标签/小地图使用。
    virtual float modelSightRadius(int modelIndex) const = 0;
    // 指定目标模式：显示我方视野圈与到悬停目标的弹道示意。
    virtual void setTargetingMode(bool on) = 0;
    // 空中打击航线选择模式：左键点地面依次给起点/终点，右键取消；不触发选中/框选。
    virtual void setStrikePick(bool on) = 0;
    // 移动路径提示：世界坐标 waypoints，显示数秒后淡出。
    virtual void setOrderPath(const std::vector<QVector3D> &path, const QString &unitId) = 0;
    // 雷达/无人机探出密林目标时，树冠变半透明以便看见单位
    virtual void setForestReveal(bool on) = 0;
    // 矿场标记：圆心（场景坐标）与半径（场景单位）
    virtual void setMineFields(const std::vector<QVector3D> &centers, float radius) = 0;

    // 双方基地圈：贴地圆盘，红蓝各一张；半径按世界单位给。
    virtual void setBaseAreas(const std::vector<QVector3D> &centers, float radius) = 0;
};

BattleScene *createBattleScene();
void registerMapObstacles(class Battlefield &field);
// 把矿场位置同时写进领域层与渲染层（渲染层需要画标记）。
void registerMapMines(class Battlefield &field, BattleScene *scene);
void registerMapBases(Battlefield &field, BattleScene *scene);

// 领域类型 + 型号 → 渲染模型下标。
int unitModelIndex(const QString &type, const QString &modelName);
