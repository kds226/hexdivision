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
    bool eventFilter(QObject *watched, QEvent *event) override;
    void loadScript(const QString &path);
    void toggleDeploy();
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
    BattleScene *m_gl=nullptr; QTextEdit *m_log=nullptr; QWidget *m_scan=nullptr;
    UnitCard *m_card=nullptr; MiniMap *m_mini=nullptr;
    StatChip *m_chipStep=nullptr,*m_chipRed=nullptr,*m_chipBlue=nullptr;
    IconButton *m_btnPlay=nullptr,*m_btnStep=nullptr,*m_btnReset=nullptr,*m_btnHold=nullptr,*m_btnTurn=nullptr,*m_btnTarget=nullptr,*m_btnClear=nullptr,*m_btnFog=nullptr;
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
    struct Dep { QString type, model; double x, y, speed; int cost; };
    std::vector<Dep> m_deps;
    bool m_deploy=false;
    QString m_selType="tank", m_selModel="medium";
    int m_selCost=160, m_budgetLeft=1200;
    IconButton *m_btnDeploy=nullptr;
    QLabel *m_budgetLabel=nullptr;
    QLabel *m_deployHint=nullptr;
    std::vector<IconButton*> m_typeBtns;
};
