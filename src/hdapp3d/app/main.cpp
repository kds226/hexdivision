#include <QApplication>
#include <QSurfaceFormat>
#include <QTimer>
#include <QFontDatabase>
#include "ui/mainwindow.h"
#include "core/assets.h"

int main(int argc,char**argv){
    QSurfaceFormat fmt; fmt.setVersion(3,3); fmt.setProfile(QSurfaceFormat::CoreProfile); fmt.setDepthBufferSize(24);
    QSurfaceFormat::setDefaultFormat(fmt);
    QApplication app(argc,argv);
    QFontDatabase::addApplicationFont(asset("/fonts/Rajdhani-SemiBold.ttf"));
    QFontDatabase::addApplicationFont(asset("/fonts/Rajdhani-Bold.ttf"));
    QFontDatabase::addApplicationFont(asset("/fonts/ZCOOLQingKeHuangYou-Regular.ttf"));

    QString shotPath, hudPath;
    const QStringList args = app.arguments();
    for (int i=0;i+1<args.size();++i) {
        if (args[i]=="--shot") shotPath=args[i+1];
        if (args[i]=="--hud") hudPath=args[i+1];
    }

    MainWindow w; w.resize(1160,760); w.show();
    QTimer t; QObject::connect(&t,&QTimer::timeout,[&]{ w.tick(); }); t.start(16);
    for (int i=1;i<args.size();++i) {
        if (args[i]=="--deploydemo") w.demoDeploy();
        if (args[i]=="--deployauto") w.autoDeploy();
        if (args[i]=="--deploystart") w.startDeployRun();
        if (args[i]=="--selectfirst") w.selectFirstUnit();
        if (args[i]=="--movetest") w.moveTest();
        if (args[i]=="--steps" && i+1<args.size()) w.advance(args[i+1].toInt());
        if (args[i]=="--god") w.setGodView();
        if (args[i]=="--report") w.printReport();
        if (args[i]=="--noeconomy") w.setEconomyEnabled(false);
        if (args[i]=="--replay") w.replayLast();
        if (args[i]=="--host" && i+1<args.size()) w.hostAt(args[i+1].toInt());
        if (args[i]=="--join" && i+1<args.size()) w.joinAt(args[i+1]);
        if (args[i]=="--play") w.play();
        if (args[i]=="--combatdemo") w.combatDemo();
    }
    if (!hudPath.isEmpty()) {
        QTimer::singleShot(3000,[&]{ w.grab().save(hudPath); app.quit(); });
    } else if (!shotPath.isEmpty()) {
        QTimer::singleShot(3000,[&]{ w.grabScene().save(shotPath); app.quit(); });
    } else {
        QTimer::singleShot(600000,&app,&QApplication::quit);
    }
    return app.exec();
}

