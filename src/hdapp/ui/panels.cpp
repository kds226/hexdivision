#include "ui/panels.h"

#include <QComboBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>

#include "ui/theme.h"

namespace {

QString stateText(UnitState state) {
    switch (state) {
    case UnitState::Waiting:
        return QString::fromUtf8("待上场");
    case UnitState::Moving:
        return QString::fromUtf8("行进");
    case UnitState::Engaging:
        return QString::fromUtf8("交战");
    case UnitState::Stopped:
        return QString::fromUtf8("停止");
    case UnitState::Dead:
        return QString::fromUtf8("失效");
    }
    return QString::fromUtf8("未知");
}

QString causeText(DeathCause cause) {
    switch (cause) {
    case DeathCause::None:
        return QString::fromUtf8("—");
    case DeathCause::Destroyed:
        return QString::fromUtf8("被击毁");
    case DeathCause::OutOfBounds:
        return QString::fromUtf8("越界滞留");
    case DeathCause::Retired:
        return QString::fromUtf8("按想定撤出");
    }
    return QString::fromUtf8("—");
}

QLabel *makeLabel(const QString &text, QWidget *parent) {
    auto *label = new QLabel(text, parent);
    label->setObjectName(QStringLiteral("hint"));
    return label;
}

}  // namespace

// ===== InfoPanel =====

InfoPanel::InfoPanel(QWidget *parent) : QWidget(parent) {
    setObjectName(QStringLiteral("panel"));
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(12, 12, 12, 12);
    layout->setSpacing(8);

    auto *title = new QLabel(QString::fromUtf8("单元信息"), this);
    QFont titleFont = title->font();
    titleFont.setPointSize(theme::fontSizeTitle);
    titleFont.setBold(true);
    title->setFont(titleFont);
    layout->addWidget(title);

    m_table = new QTableWidget(0, 2, this);
    m_table->setHorizontalHeaderLabels(
        {QString::fromUtf8("属性"), QString::fromUtf8("值")});
    m_table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    m_table->verticalHeader()->setVisible(false);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setSelectionMode(QAbstractItemView::NoSelection);
    m_table->setShowGrid(false);
    m_table->verticalHeader()->setDefaultSectionSize(26);
    layout->addWidget(m_table, 1);

    // 指令区：改向、待命、指定目标、取消覆盖
    auto *directionRow = new QHBoxLayout();
    directionRow->setSpacing(6);
    m_direction = new QComboBox(this);
    m_direction->addItem(QString::fromUtf8("东"), 0.0);
    m_direction->addItem(QString::fromUtf8("东南"), 45.0);
    m_direction->addItem(QString::fromUtf8("南"), 90.0);
    m_direction->addItem(QString::fromUtf8("西南"), 135.0);
    m_direction->addItem(QString::fromUtf8("西"), 180.0);
    m_direction->addItem(QString::fromUtf8("西北"), 225.0);
    m_direction->addItem(QString::fromUtf8("北"), 270.0);
    m_direction->addItem(QString::fromUtf8("东北"), 315.0);
    m_headingButton = new QPushButton(QString::fromUtf8("改向"), this);
    directionRow->addWidget(m_direction, 1);
    directionRow->addWidget(m_headingButton);
    layout->addLayout(directionRow);

    auto *actionRow = new QHBoxLayout();
    actionRow->setSpacing(6);
    m_holdButton = new QPushButton(QString::fromUtf8("待命"), this);
    m_targetButton = new QPushButton(QString::fromUtf8("指定目标"), this);
    m_clearButton = new QPushButton(QString::fromUtf8("取消覆盖"), this);
    actionRow->addWidget(m_holdButton);
    actionRow->addWidget(m_targetButton);
    actionRow->addWidget(m_clearButton);
    layout->addLayout(actionRow);

    layout->addWidget(makeLabel(QString::fromUtf8("选中在场单元后可下达指令"), this));

    connect(m_headingButton, &QPushButton::clicked, this, [this]() {
        emit headingRequested(m_direction->currentData().toDouble());
    });
    connect(m_holdButton, &QPushButton::clicked, this, &InfoPanel::holdRequested);
    connect(m_targetButton, &QPushButton::clicked, this, &InfoPanel::pickTargetRequested);
    connect(m_clearButton, &QPushButton::clicked, this, &InfoPanel::clearOverrideRequested);

    setCommandEnabled(false);
}

void InfoPanel::setCommandEnabled(bool enabled) {
    m_headingButton->setEnabled(enabled);
    m_holdButton->setEnabled(enabled);
    m_targetButton->setEnabled(enabled);
    m_clearButton->setEnabled(enabled);
    m_direction->setEnabled(enabled);
}

void InfoPanel::setRow(int row, const QString &value) {
    m_table->setItem(row, 1, new QTableWidgetItem(value));
}

void InfoPanel::showUnit(const UnitSnapshot &unit) {
    static const QStringList labels = {
        QString::fromUtf8("编号"),   QString::fromUtf8("阵营"), QString::fromUtf8("型号"),
        QString::fromUtf8("位置"),   QString::fromUtf8("方向"), QString::fromUtf8("速度"),
        QString::fromUtf8("生命值"), QString::fromUtf8("弹药"), QString::fromUtf8("目标"),
        QString::fromUtf8("状态"),   QString::fromUtf8("失效原因")};

    m_table->setRowCount(labels.size());
    for (int i = 0; i < labels.size(); ++i) {
        m_table->setItem(i, 0, new QTableWidgetItem(labels.at(i)));
    }

    setRow(0, unit.id);
    setRow(1, unit.side == Side::Red ? QString::fromUtf8("红方") : QString::fromUtf8("蓝方"));
    setRow(2, unit.type + QLatin1Char('/') + unit.model);
    setRow(3, QStringLiteral("(%1, %2)").arg(unit.pos.x, 0, 'f', 1).arg(unit.pos.y, 0, 'f', 1));
    setRow(4, QStringLiteral("%1°").arg(unit.heading, 0, 'f', 1));
    setRow(5, QStringLiteral("%1 单位/步").arg(unit.speed, 0, 'f', 2));
    setRow(6, QStringLiteral("%1 / %2").arg(unit.hp).arg(unit.maxHp));
    setRow(7, QStringLiteral("%1 / %2").arg(unit.ammo).arg(unit.maxAmmo));
    setRow(8, unit.targetId.isEmpty() ? QString::fromUtf8("无") : unit.targetId);
    setRow(9, stateText(unit.state));
    setRow(10, causeText(unit.deathCause));
}

void InfoPanel::clear() {
    m_table->setRowCount(0);
}

// ===== ControlPanel =====

ControlPanel::ControlPanel(QWidget *parent) : QWidget(parent) {
    setObjectName(QStringLiteral("panel"));
    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(12, 8, 12, 8);
    layout->setSpacing(8);

    auto *loadButton = new QPushButton(QString::fromUtf8("载入脚本"), this);
    m_startButton = new QPushButton(QString::fromUtf8("开始"), this);
    m_pauseButton = new QPushButton(QString::fromUtf8("暂停"), this);
    m_stepButton = new QPushButton(QString::fromUtf8("单步"), this);
    m_resetButton = new QPushButton(QString::fromUtf8("重置"), this);
    m_stepLabel = new QLabel(QString::fromUtf8("第 0 步"), this);
    m_stepLabel->setObjectName(QStringLiteral("hint"));

    layout->addWidget(loadButton);
    layout->addWidget(m_startButton);
    layout->addWidget(m_pauseButton);
    layout->addWidget(m_stepButton);
    layout->addWidget(m_resetButton);
    layout->addStretch(1);
    layout->addWidget(m_stepLabel);

    connect(loadButton, &QPushButton::clicked, this, &ControlPanel::loadScriptRequested);
    connect(m_startButton, &QPushButton::clicked, this, &ControlPanel::startRequested);
    connect(m_pauseButton, &QPushButton::clicked, this, &ControlPanel::pauseRequested);
    connect(m_stepButton, &QPushButton::clicked, this, &ControlPanel::stepRequested);
    connect(m_resetButton, &QPushButton::clicked, this, &ControlPanel::resetRequested);

    setRunning(false);
}

void ControlPanel::setStepNo(int stepNo) {
    m_stepLabel->setText(QString::fromUtf8("第 %1 步").arg(stepNo));
}

void ControlPanel::setRunning(bool running) {
    m_startButton->setEnabled(!running);
    m_pauseButton->setEnabled(running);
    m_stepButton->setEnabled(!running);
    m_resetButton->setEnabled(!running);
}

void ControlPanel::setFinished(bool finished) {
    if (finished) {
        m_startButton->setEnabled(false);
        m_pauseButton->setEnabled(false);
        m_stepButton->setEnabled(false);
        m_resetButton->setEnabled(true);
    }
}

// ===== ReportPanel =====

ReportPanel::ReportPanel(QWidget *parent) : QWidget(parent) {
    setObjectName(QStringLiteral("panel"));
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(12, 8, 12, 8);
    layout->setSpacing(4);

    layout->addWidget(makeLabel(QString::fromUtf8("状态报告"), this));

    m_text = new QTextEdit(this);
    m_text->setReadOnly(true);
    m_text->setObjectName(QStringLiteral("report"));
    layout->addWidget(m_text, 1);
}

void ReportPanel::appendLine(const QString &line) {
    m_text->append(line);
    if (m_text->document()->blockCount() > kMaxLines) {
        m_text->clear();
        m_text->append(line);
    }
}

void ReportPanel::clearReport() {
    m_text->clear();
}
