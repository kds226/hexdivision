#pragma once

// 三块辅助面板：单元信息、推演控制、状态报告。三块都只是快照的只读投影。

#include <QTextEdit>
#include <QWidget>

#include "domain/snapshot.h"

class QComboBox;
class QLabel;
class QPushButton;
class QTableWidget;

// 单元信息面板：表格展示选中单元的全部属性。
class InfoPanel : public QWidget {
    Q_OBJECT

public:
    explicit InfoPanel(QWidget *parent = nullptr);

    void showUnit(const UnitSnapshot &unit);
    void clear();

    // 只有选中本方单元时才允许下达指令
    void setCommandEnabled(bool enabled);

signals:
    void headingRequested(double degrees);
    void holdRequested();
    void pickTargetRequested();
    void clearOverrideRequested();

private:
    void setRow(int row, const QString &value);

    QTableWidget *m_table = nullptr;
    QComboBox *m_direction = nullptr;
    QPushButton *m_headingButton = nullptr;
    QPushButton *m_holdButton = nullptr;
    QPushButton *m_targetButton = nullptr;
    QPushButton *m_clearButton = nullptr;
};

// 推演控制区：开始、暂停、继续、单步、重置与载入脚本。
class ControlPanel : public QWidget {
    Q_OBJECT

public:
    explicit ControlPanel(QWidget *parent = nullptr);

    void setStepNo(int stepNo);
    void setRunning(bool running);
    void setFinished(bool finished);

signals:
    void startRequested();
    void pauseRequested();
    void stepRequested();
    void resetRequested();
    void loadScriptRequested();

private:
    QPushButton *m_startButton = nullptr;
    QPushButton *m_pauseButton = nullptr;
    QPushButton *m_stepButton = nullptr;
    QPushButton *m_resetButton = nullptr;
    QLabel *m_stepLabel = nullptr;
};

// 状态报告区：按步追加文本，最多保留固定行数。
class ReportPanel : public QWidget {
    Q_OBJECT

public:
    explicit ReportPanel(QWidget *parent = nullptr);

    void appendLine(const QString &line);
    void clearReport();

private:
    QTextEdit *m_text = nullptr;
    static constexpr int kMaxLines = 500;
};
