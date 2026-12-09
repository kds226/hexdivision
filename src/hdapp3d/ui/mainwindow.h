#pragma once
#include <QWidget>
#include <QHash>
#include <QSet>
#include <QStringList>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QGridLayout>
#include <QFrame>
#include <QFile>
#include <QTimer>
#include <QLabel>
#include <QTextEdit>
#include <QComboBox>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <memory>
#include <vector>
#include "domain/battlefield.h"
#include "domain/snapshot.h"
#include "domain/command.h"
#include "sim/scriptloader.h"
#include "sim/steprunner.h"
#include "view/scene.h"
#include "ui/widgets.h"

class GameClient;
class RecordStore;
class GameServer;

class MainWindow : public QWidget {
public:
    explicit MainWindow(QWidget *parent=nullptr);
    void tick();
    QImage grabScene();
    void advance(int n);
    void setGodView();
    // 经济系统开关：关掉后不结算矿场收入、不接受增援、AI 不争矿不采买。
    void setEconomyEnabled(bool on);
    bool economyEnabled() const { return m_economy; }
    void printReport() const;
    void printUnits() const;
    void combatDemo();
    void hostGame();
    void hostAt(int port);
    void joinAt(const QString &addr);
    void play();
    void joinGame();
    void disconnectNet();
    void replayLast();
    void autoDeploy();
    void selectFirstUnit();
    void onBoxSelect(const QStringList &ids);
    void focusCameraAt(double domainX, double domainY);
    void moveTest();
    void startDeployRun();
    void applyRemoteSnapshot(const Snapshot &snapshot);
    void netNote(const QString &message);
    void demoDeploy();
private:
    void loadScript(const QString &path);
    void toggleDeploy();
    // 战斗中开/关增援模式：在本方部署区花钱投送新单位
    void toggleReinforce();
    void rebuildDeployView();
    void onGroundClick(const QVector3D &g);
    void onGroundRightClick(const QVector3D &g);
    void onGroundOrder(const QVector3D &world);
    void clearDeploy();
    void refreshTypeButtons();
    void refreshDeployCells();
    void exportDeploy();
    void refresh();
    void updateInfo();
    void stepOnce();
    void togglePlay();
    void resetRun();
    void sendCommand(CmdType type, double heading=0.0);
    BattleScene *m_gl=nullptr; QTextEdit *m_log=nullptr;
    UnitCard *m_card=nullptr; MiniMap *m_mini=nullptr;
    StatChip *m_chipStep=nullptr,*m_chipRed=nullptr,*m_chipBlue=nullptr;
    IconButton *m_btnPlay=nullptr,*m_btnStep=nullptr,*m_btnReset=nullptr,*m_btnHold=nullptr,*m_btnTurn=nullptr,*m_btnTarget=nullptr,*m_btnClear=nullptr,*m_btnFog=nullptr,*m_btnEcon=nullptr;
    QTimer *m_timer=nullptr;
    Battlefield m_field{2000.0,1200.0};
    LoadResult m_script;
    std::unique_ptr<StepRunner> m_runner;
    Snapshot m_snap;
    QString m_selected;
    QStringList m_selection;
    QHash<QString,int> m_lastHp;
    QSet<QString> m_lastIds;
    QStringList m_eventLog;
    QHash<QString,QVector3D> m_lastPos;
    GameClient *m_client=nullptr; GameServer *m_server=nullptr;
    RecordStore *m_store=nullptr; int m_runId=-1;
    Snapshot m_viewSnap; bool m_externalSnapshot=false;
    QVector<Snapshot> m_replay; int m_replayPos=0; QTimer *m_replayTimer=nullptr;
    struct Dep { QString type, model; double x, y, speed; int cost; Side side=Side::Red; };
    std::vector<Dep> m_deps;
    bool m_deploy=false;
    // 战斗中的增援模式：复用部署的网格与选兵，但花钱走 StepRunner 的现金
    bool m_reinforce=false;
    bool m_economy=true;
    bool m_scriptEconomy=true;
    QString m_selType="tank", m_selModel="medium";
    int m_selCost=160;
    // 部署：红蓝双方各有一份预算，上限取自想定脚本的 budget。
    Side m_depSide=Side::Red;
    int m_budgetCap=2000;
    int m_budgetRedLeft=2000, m_budgetBlueLeft=2000;
    int &budgetLeft() { return m_depSide==Side::Red ? m_budgetRedLeft : m_budgetBlueLeft; }
    int spentOn(Side s) const;
    void setDeploySide(Side s);
    void focusDeployZone();
    void refreshSideButtons();
    IconButton *m_btnDeploy=nullptr;
    IconButton *m_btnDepRed=nullptr, *m_btnDepBlue=nullptr;
    QLabel *m_budgetLabel=nullptr;
    QLabel *m_deployHint=nullptr;
    std::vector<IconButton*> m_typeBtns;
    QComboBox *m_modelCombo=nullptr;
    QString m_comboType;   // 下拉当前对应的大类，避免每次刷新都重建
    // 兵种条选中某个大类时，右侧下拉重建为该类的全部型号。
    void fillModelCombo(const QString &type);
    void selectType(const QString &type);
    void selectModel(const QString &model);
};
