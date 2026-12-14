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
#include <QSpinBox>
#include <QTextEdit>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <functional>
#include <memory>
#include <vector>
#include "domain/battlefield.h"
#include "domain/snapshot.h"
#include "domain/command.h"
#include "sim/scriptloader.h"
#include "sim/steprunner.h"
#include "view/scene.h"
#include "ui/widgets.h"

class QPainter;
class QSpinBox;
class GameClient;
class RecordStore;
class GameServer;
class LobbyBeacon;
class NetLobby;
class SideSelect;
class ResultPanel;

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
    void showNetLobby();
    void sendNetDeploy();
    void startNetBattle();
    void showSideSelect();
    void focusSideSelect();
    void chooseSingleSide(Side side);
    void exitDebugToCover();
    void startNetHost(int port = 45454);
    void startNetJoin(const QString &addr);
    QString prepareNetHost(int port);
    void beginHostedBattle();
    void beginRoomScan();
    void play();
    void joinGame();
    void disconnectNet();
    void replayLast();
    void autoDeploy();
    void startDebugMode();
    enum class UiMode { Single, Net, Debug };
    void setUiMode(UiMode mode);
    void setOnBackToCover(std::function<void()> fn) { m_onBackToCover = std::move(fn); }
    void focusNetLobby();
    void selectFirstUnit();
    void onBoxSelect(const QStringList &ids);
    void focusCameraAt(double domainX, double domainY);
    void moveTest();
    void startDeployRun();
    void applyUiMode();
    void exitNetLobby();
    void applyRemoteSnapshot(const Snapshot &snapshot);
    void netNote(const QString &message);
    void demoDeploy();
    void buildDeployMenu(QMenu &menu, QString *wantType, QString *wantModel, bool reinforce);
    void debugShowDeployMenu(const QString &shotPath);
    int m_deployCellsCount = 0;
    QString m_autoPickType, m_autoPickModel;
    void debugSetAutoPick(const QString &type, const QString &model);
    void debugAirstrikeTest();
    void debugClickDeploy();
    void debugClickPlay();
    void debugPlayState(const char *tag);
    void debugPlaceAt(double x, double y);
    void debugDumpUnits(const char *tag);

    void debugEnterReinforce();   // 展示用：直接进入增援模式并对准半场
    void debugCamera(double domainX, double domainY, float zoom);  // 截图用：指定镜头位置与缩放
private:
    void loadScript(const QString &path);
    void toggleDeploy();
    // 战斗中开/关增援模式：在本方部署区花钱投送新单位
    void toggleReinforce();   // 展示用：直接进入增援模式并把镜头对准自己半场
    void rebuildDeployView();
    void onGroundClick(const QVector3D &g);
    void onGroundRightClick(const QVector3D &g);
    void onGroundOrder(const QVector3D &world);
    void clearDeploy();
    void exitSideSelect();
    void predeployOpponent(Side player);
    void beginAirstrikePick();
    void cancelAirstrikePick();
    void beginNetHostDeploy();
    void beginNetClientDeploy();
    void onNetDeployReceived(const QJsonArray &units);
    // 顶栏入口：部署（大类 → 型号两级菜单）
    void openSideMenu();
    void openDeployMenu(bool reinforce = false);

    void refreshDeployButtons();
    void refreshDeployCells();
    void updateDeployHint();
    void exportDeploy();
    void refresh();
    QString stateText() const;
    void updateInfo();
    void paintWorldLabels(QPainter &p);
    void syncLabelOverlay();
    void stepOnce();
    void togglePlay();
    void resetRun();
    void sendCommand(CmdType type, double heading=0.0);
    void beginTargetPick();
    void sendTargetCommand(const QString &targetId);
    UiMode m_uiMode = UiMode::Single;
    std::function<void()> m_onBackToCover;
    QLabel *m_modeTag=nullptr;
    QLabel *m_modeHint=nullptr;
    Side m_debugViewSide = Side::Red;
    QLabel *m_maxLabel=nullptr;
    IconButton *m_btnHost=nullptr,*m_btnJoin=nullptr,*m_btnReplay=nullptr,*m_btnOff=nullptr,*m_btnRegen=nullptr,*m_btnDebugView=nullptr,*m_btnBackCover=nullptr,*m_btnAirstrike=nullptr;
    bool m_airstrikePick=false;
    bool m_airstrikeHaveStart=false;
    Vec2 m_airstrikeStart;
    bool m_airstrikeRouteShown=false;
    BattleScene *m_gl=nullptr; QTextEdit *m_log=nullptr;
    QWidget *m_labelOverlay=nullptr;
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
    LobbyBeacon *m_lobbyBeacon=nullptr;
    NetLobby *m_netLobby=nullptr;
    SideSelect *m_sideSelect=nullptr;
    bool m_netDeploy=false;       // 联机部署阶段（主机红/客户端蓝各自手动摆兵）
    bool m_netHost=false;
    bool m_netClient=false;
    bool m_netDeploySent=false;   // 客户端已发送部署，等待主机开战
    QJsonArray m_netBlueDeps;
    QStringList m_netAddrs;
    QStringList m_netLabels;
    RecordStore *m_store=nullptr; int m_runId=-1;
    Snapshot m_viewSnap; bool m_externalSnapshot=false;
    QVector<Snapshot> m_replay; int m_replayPos=0; QTimer *m_replayTimer=nullptr;
    struct Dep { QString type, model; double x, y, speed; int cost; Side side=Side::Red; bool scripted=false; };
    std::vector<Dep> m_deps;
    bool m_deploy=false;
    bool m_targeting=false;   // 指定目标模式：下一次点击单位作为目标
    // 战斗中的增援模式：复用部署的网格与选兵，但花钱走 StepRunner 的现金
    bool m_reinforce=false;
    bool m_economy=true;
    bool m_scriptEconomy=true;
    QString m_selType="tank", m_selModel="medium";
    int m_selCost=280;
    // 部署：红蓝双方各有一份预算，上限取自想定脚本的 budget。
    Side m_depSide=Side::Red;
    int m_budgetCap=1800;
    int m_budgetRedLeft=1800, m_budgetBlueLeft=1800;
    int &budgetLeft() { return m_depSide==Side::Red ? m_budgetRedLeft : m_budgetBlueLeft; }
    int spentOn(Side s) const;
    void setDeploySide(Side s);
    void focusDeployZone();
    void refreshSideButtons();
    IconButton *m_btnDeploy=nullptr;
    IconButton *m_btnSide=nullptr, *m_btnAuto=nullptr, *m_btnClearDep=nullptr, *m_btnExport=nullptr;
    // 阵营是玩家先要交代的事：没选阵容之前，部署相关的按钮一律不可点
    bool m_sideChosen=false;
    bool m_silentSwap=false;   // 下一次 setUnits 视为换一拨兵，不要爆炸特效
    // 载入想定就有 runner，但那不算「开战」；真正开战（部署后点开战、录制回放）才置真
    bool m_battleStarted=false;
    // 推演步数上限：到点按积分判胜负，界面上的「上限」框直接改这里
    int m_maxSteps = 1680;
    QSpinBox *m_spinMaxSteps = nullptr;
    // 结算面板：推演结束后盖在战场中央，展示双方战绩
    ResultPanel *m_resultPanel = nullptr;
    QWidget *m_resultDim = nullptr;
    bool m_resultShown = false;
    void buildResultPanel();
    void showResultPanel(const Snapshot &snap);
    void hideResultPanel();

    int m_lastLoggedUnits=-1;
    QLabel *m_budgetLabel=nullptr;
    QLabel *m_deployHint=nullptr;
    void selectType(const QString &type);
    void selectModel(const QString &model);
};
