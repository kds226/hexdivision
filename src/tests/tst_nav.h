#pragma once

#include <QObject>

// nav/navgrid 的单元测试：直线、绕墙、无路可走。
class TestNav : public QObject {
    Q_OBJECT

private slots:
    void straightLine();
    void aroundWall();
    void noPath();
};
