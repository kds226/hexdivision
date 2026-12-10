#pragma once

#include <QObject>

// sim/crowdprobe 的单元测试：单元互相占位、失效让位、空中越障、重叠可分离。
class TestCrowd : public QObject {
    Q_OBJECT

private slots:
    void liveUnitBlocks();
    void deadUnitReleases();
    void airborneIgnoresCrowd();
    void waitingUnitDoesNotOccupy();
    void overlapCanSeparate();
    void terrainStillBlocks();
};
