#include <QApplication>
#include <QSurfaceFormat>
#include <QTimer>
#include <QGraphicsOpacityEffect>
#include <QPropertyAnimation>
#include <QEasingCurve>
#include <QFontDatabase>
#include "ui/mainwindow.h"
#include "ui/cover.h"
#include "core/assets.h"

int main(int argc,char**argv){
    QSurfaceFormat fmt; fmt.setVersion(3,3); fmt.setProfile(QSurfaceFormat::CoreProfile); fmt.setDepthBufferSize(24);
    QSurfaceFormat::setDefaultFormat(fmt);
    QApplication app(argc,argv);
    QFontDatabase::addApplicationFont(asset("/fonts/Rajdhani-SemiBold.ttf"));
    QFontDatabase::addApplicationFont(asset("/fonts/Rajdhani-Bold.ttf"));
    QFontDatabase::addApplicationFont(asset("/fonts/ZCOOLQingKeHuangYou-Regular.ttf"));

    QString shotPath, hudPath, coverShot, menuShot, cameraSpec, seqPrefix;
    int seqCount = 0;
    const QStringList args = app.arguments();
    for (int i=0;i+1<args.size();++i) {
        if (args[i]=="--shot") shotPath=args[i+1];
        if (args[i]=="--hud") hudPath=args[i+1];
        if (args[i]=="--menushot") { shotPath.clear(); menuShot=args[i+1]; }
        if (args[i]=="--covershot") coverShot=args[i+1];
        if (args[i]=="--camera") cameraSpec=args[i+1];
        if (args[i]=="--seq") { seqPrefix=args[i+1]; seqCount=40; }
    }

    // 封面先出来：单人模式、联机对战、调试模式三个独立入口。
    // 带演示/截图参数时直接进战场，免得命令行流程被封面挡住。
    bool skipCover = false;
    for (int i=1;i<args.size();++i) {
        if (args[i]=="--deploydemo" || args[i]=="--deployauto" || args[i]=="--menushot" || args[i]=="--clicktest" || args[i].startsWith("--steps")
            || args[i]=="--replay" || args[i]=="--combatdemo" || args[i]=="--host" || args[i]=="--join"
            || args[i]=="--skipcover" || args[i]=="--reinforcedebug" || args[i]=="--flowtest"
            || args[i]=="--camera" || args[i].startsWith("--seq") || args[i]=="--debug"
            || args[i]=="--deployfogtest"
            || args[i]=="--nethost" || args[i]=="--netjoin" || args[i]=="--netlobby"
            || args[i]=="--sideselect" || args[i]=="--chooseside" || args[i]=="--airstriketest") skipCover = true;
    }

    // 自检参数自动开启诊断日志
    for (int i=1;i<args.size();++i) {
        if (args[i]=="--clicktest" || args[i]=="--pausetest" || args[i]=="--flowtest")
            qputenv("HDD3D_TRACE", "1");
    }
    MainWindow *w = new MainWindow;
    w->resize(1600,860);
    QTimer t; QObject::connect(&t,&QTimer::timeout,[w]{ w->tick(); }); t.start(16);

    CoverWindow *cover = nullptr;
    if (!skipCover) {
        // 封面直接作为主窗口的子控件，游戏画面已经在下面跑；
        // 进入时只淡出封面，不再关闭/重开两个窗口。
        w->show();
        w->raise();
        cover = new CoverWindow(w);
        cover->setGeometry(w->rect());
        cover->show();
        cover->raise();
        QObject::connect(cover, &CoverWindow::modeChosen, [cover, w](CoverWindow::Mode mode){
            if (mode == CoverWindow::Mode::Single) {
                w->showSideSelect();
            } else if (mode == CoverWindow::Mode::Net) {
                w->showNetLobby();
                cover->raise();
            }
            auto *effect = new QGraphicsOpacityEffect(cover);
            effect->setOpacity(1.0);
            cover->setGraphicsEffect(effect);
            auto *anim = new QPropertyAnimation(effect, "opacity", cover);
            anim->setDuration(720);
            anim->setStartValue(1.0);
            anim->setEndValue(0.0);
            anim->setEasingCurve(QEasingCurve::InOutCubic);
            QObject::connect(anim, &QPropertyAnimation::finished, cover, [cover, w, mode]{
                cover->hide();
                cover->setGraphicsEffect(nullptr);
                if (mode == CoverWindow::Mode::Debug) {
                    w->startDebugMode();
                }
                if (mode == CoverWindow::Mode::Net) {
                    w->setFocus();
                    w->focusNetLobby();   // 让 Esc 快捷键在大厅/等待页立即可用
                } else if (mode == CoverWindow::Mode::Single) {
                    w->focusSideSelect(); // 选方界面独立成页，等封面淡出后接管焦点
                } else {
                    w->setFocus();
                }
            });
            anim->start(QPropertyAnimation::DeleteWhenStopped);
        });
        // 联机大厅/等待页按 Esc 或点“返回封面”：清掉联机状态并重新显示封面。
        w->setOnBackToCover([cover, w] {
            if (cover == nullptr) return;
            cover->setGeometry(w->rect());
            cover->reopen();
            cover->raise();
        });

        if (!coverShot.isEmpty()) {
            // 只截封面
            QTimer::singleShot(1200,[cover, coverShot, &app]{
                cover->grab().save(coverShot);
                app.quit();
            });
            return app.exec();
        }
    } else {
        w->show();
    }
    for (int i=1;i<args.size();++i) {
        if (args[i]=="--debug") w->startDebugMode();
        if (args[i]=="--netautotest" && i+1<args.size()) {
            // 联机手动部署 e2e 自检：主机/客户端各自在己方部署区放 2 个单位再开战。
            const bool blue = (args[i+1] == "blue");
            const double x0 = blue ? 1700.0 : 300.0, y0 = blue ? 1700.0 : 300.0;
            QTimer::singleShot(blue ? 700 : 1300, w, [w, x0, y0]{ w->debugPlaceAt(x0, y0); });
            QTimer::singleShot(blue ? 800 : 1400, w, [w, x0, y0]{ w->debugPlaceAt(x0 - 80.0, y0); });
            QTimer::singleShot(blue ? 1200 : 2400, w, [w]{ w->debugClickPlay(); });
        }
        if (args[i]=="--sideselect") w->showSideSelect();
        if (args[i]=="--chooseside" && i+1<args.size()) {
            w->chooseSingleSide(args[i+1] == "blue" ? Side::Blue : Side::Red);
        }
        if (args[i]=="--deploydemo") w->demoDeploy();
        if (args[i]=="--deployauto") w->autoDeploy();
        if (args[i]=="--deploystart") w->startDeployRun();
        if (args[i]=="--airstriketest") {
            skipCover = true;
            QTimer::singleShot(700, w, [w]{ w->debugAirstrikeTest(); });
        }
        if (args[i]=="--selectfirst") w->selectFirstUnit();
        if (args[i]=="--movetest") w->moveTest();
        if (args[i]=="--steps" && i+1<args.size()) w->advance(args[i+1].toInt());
        if (args[i]=="--god") w->setGodView();
        if (args[i]=="--report") w->printReport();
        if (args[i]=="--noeconomy") w->setEconomyEnabled(false);
        if (args[i]=="--replay") w->replayLast();
        if (args[i]=="--host" && i+1<args.size()) w->hostAt(args[i+1].toInt());
        if (args[i]=="--join" && i+1<args.size()) w->joinAt(args[i+1]);
        if (args[i]=="--netlobby") w->showNetLobby();
        if (args[i]=="--nethost") w->startNetHost(45454);
        if (args[i]=="--netjoin" && i+1<args.size()) w->startNetJoin(args[i+1]);
        if (args[i]=="--play") w->play();
        if (args[i]=="--combatdemo") w->combatDemo();
        if (args[i]=="--reinforcedebug") w->debugEnterReinforce();
        if (args[i]=="--menushot") w->debugShowDeployMenu(menuShot);
        if (args[i]=="--seq" && i+1<args.size()) {
            // 连拍：交火特效只存在零点几秒，单张截图几乎必然拍空，留一组帧给验收看。
            const int n = qMax(1, seqCount);
            for (int k=0; k<n; ++k) {
                QTimer::singleShot(2600 + k*90, w, [w, seqPrefix, k]{
                    w->grabScene().save(QString("%1_%2.png").arg(seqPrefix).arg(k));
                });
            }
            QTimer::singleShot(6000, w, [w]{ w->printReport(); });
            QTimer::singleShot(2600 + n*90 + 400, &app, &QApplication::quit);
        }
        if (args[i]=="--pausetest") {
            QTimer::singleShot(700, w, [w]{ w->debugPlayState("A"); w->debugClickPlay(); });
            QTimer::singleShot(1600, w, [w]{ w->debugPlayState("B"); w->debugClickPlay(); });
            QTimer::singleShot(2400, w, [w]{ w->debugPlayState("C"); });
        }
        if (args[i]=="--flowtest") {
            // 部署两辆 → 开战 → 进增援再放一辆，全程打点
            w->debugSetAutoPick("tank", "medium");
            w->debugClickDeploy();
            QTimer::singleShot(400, w, [w]{ w->debugPlaceAt(300.0, 300.0); });
            QTimer::singleShot(600, w, [w]{ w->debugPlaceAt(380.0, 380.0); });
            QTimer::singleShot(900, w, [w]{ w->debugClickPlay(); });
            QTimer::singleShot(1500, w, [w]{ w->debugDumpUnits("after start"); });
            QTimer::singleShot(1700, w, [w]{ w->debugEnterReinforce(); });
            QTimer::singleShot(2000, w, [w]{ w->debugDumpUnits("in reinforce"); });
            QTimer::singleShot(2200, w, [w]{ w->debugPlaceAt(600.0, 900.0); });
            QTimer::singleShot(2500, w, [w]{
                w->debugSetAutoPick("supply", "truck");
                w->debugPlaceAt(520.0, 520.0);
            });
            QTimer::singleShot(2600, w, [w]{ w->debugDumpUnits("after reinforce"); });
            QTimer::singleShot(6000, w, [w]{ w->debugDumpUnits("t=6s"); });
            // 开战前后连拍，看爆的是什么
            for (int k = 0; k < 6; ++k) {
                QTimer::singleShot(880 + k * 90, w, [w, k]{
                    w->grab().save(QString("C:/hexdivision/seq%1.png").arg(k));
                });
            }
            QTimer::singleShot(1300, w, [w]{ w->debugDumpUnits("t=1.3s"); });
            QTimer::singleShot(2100, w, [w]{ w->debugDumpUnits("t=2.1s"); });
        }
        if (args[i]=="--clicktest") {
            // 真实点一次「部署」按钮（自动选红方 + 中型坦克），再在格子里放一辆
            w->debugSetAutoPick("tank", "medium");
            w->debugClickDeploy();
            QTimer::singleShot(600, w, [w]{ w->debugPlaceAt(300.0, 300.0); });
        }
        if (args[i]=="--deployfogtest") {
            // 回归：部署重型反坦克幽灵后，迷雾仍应只在己方视野内透开，不能全图点亮。
            w->debugSetAutoPick("atgm", "heavy");
            w->debugClickDeploy();
            QTimer::singleShot(700, w, [w]{ w->debugPlaceAt(300.0, 300.0); });
        }
    }
    // --camera x,y,zoom：截图/调试用，放在最后应用，避免被部署对焦覆盖。
    if (!cameraSpec.isEmpty()) {
        const QStringList p = cameraSpec.split(',');
        if (p.size() == 3) {
            // 部署/选方会在 0~1.4 秒内做对焦；--camera 延后应用，避免被 focusDeployZone 覆盖。
            QTimer::singleShot(1400, w, [w, p]{
                w->debugCamera(p[0].toDouble(), p[1].toDouble(), p[2].toFloat());
            });
        }
    }

    if (!hudPath.isEmpty()) {
        QTimer::singleShot(3000,[w, hudPath, &app]{ w->grab().save(hudPath); app.quit(); });
    } else if (!shotPath.isEmpty()) {
        QTimer::singleShot(3000,[w, shotPath, &app]{ w->grabScene().save(shotPath); app.quit(); });
    } else {
        QTimer::singleShot(600000,&app,&QApplication::quit);
    }
    return app.exec();
}

