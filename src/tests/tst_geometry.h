#pragma once

#include <QObject>

class TestGeometry : public QObject {
    Q_OBJECT

private slots:
    void distanceSquared();
    void withinRange();
    void rectContains();
    void segmentHitsRect();
};
