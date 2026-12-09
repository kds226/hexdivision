#include "ui/cover.h"
#include <QFrame>
#include <QLabel>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QPainter>
#include <QLinearGradient>

namespace {
// 封面整块的底：深色渐变 + 细网格，和战场界面同一套配色，但更暗一点
class CoverBackground : public QWidget {
public:
    explicit CoverBackground(QWidget *parent = nullptr) : QWidget(parent) {}
protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        QLinearGradient g(0, 0, 0, height());
        g.setColorAt(0.0, QColor(0x0a, 0x10, 0x18));
        g.setColorAt(1.0, QColor(0x06, 0x0b, 0x11));
        p.fillRect(rect(), g);
        p.setPen(QPen(QColor(0x18, 0x27, 0x36), 1));
        for (int x = 0; x < width(); x += 40) p.drawLine(x, 0, x, height());
        for (int y = 0; y < height(); y += 40) p.drawLine(0, y, width(), y);
    }
};
}  // namespace

CoverWindow::CoverWindow(QWidget *parent) : QWidget(parent) {
    setWindowTitle(QString::fromUtf8("HD 兵力部署与推演仿真"));
    setMinimumSize(1000, 720);
    setStyleSheet(
        "QWidget{color:#c9d4e0;font-family:'ZCOOL QingKe HuangYou','Microsoft YaHei';}");

    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);

    auto *back = new CoverBackground(this);
    outer->addWidget(back);

    auto *lay = new QVBoxLayout(back);
    lay->setContentsMargins(0, 54, 0, 54);
    lay->setSpacing(18);
    lay->setAlignment(Qt::AlignHCenter);

    auto *title = new QLabel(QString::fromUtf8("HD 兵力部署与推演仿真"));
    title->setAlignment(Qt::AlignCenter);
    title->setStyleSheet("color:#e6c078;font-size:38px;font-weight:bold;letter-spacing:2px;");
    lay->addWidget(title);

    auto *sub = new QLabel(QString::fromUtf8("Visualized Force Deployment & Simulation"));
    sub->setAlignment(Qt::AlignCenter);
    sub->setStyleSheet("color:#6c8299;font-size:15px;letter-spacing:1px;");
    lay->addWidget(sub);

    // 占位封面图：先留白，后面换成美术图
    auto *cover = new QLabel(QString::fromUtf8("封面图占位"));
    cover->setAlignment(Qt::AlignCenter);
    cover->setFixedSize(620, 250);
    cover->setStyleSheet("QLabel{color:#5d7488;font-size:16px;"
                         "border:1px dashed #33506a;border-radius:10px;"
                         "background:rgba(15,23,32,0.55);}");
    lay->addWidget(cover, 0, Qt::AlignHCenter);

    lay->addSpacing(6);

    struct Entry { const char *glyph; const char *label; const char *desc; CoverWindow::Mode mode; bool enabled; };
    static const Entry entries[] = {
        {"▶", "单人模拟", "自己选阵容、摆兵、推演，随时暂停与干预", CoverWindow::Mode::Single, true},
        {"◎", "人机对战", "由 AI 指挥一方，与你对攻", CoverWindow::Mode::Ai, false},
        {"⇄", "联网对战", "两台机器开房/加入，同步推演", CoverWindow::Mode::Net, false},
    };

    auto *group = new QWidget(back);
    group->setFixedWidth(720);
    auto *groupLay = new QVBoxLayout(group);
    groupLay->setContentsMargins(0, 0, 0, 0);
    groupLay->setSpacing(16);
    lay->addWidget(group, 0, Qt::AlignHCenter);

    for (const Entry &e : entries) {
        auto *row = new QHBoxLayout;
        row->setSpacing(14);
        auto *btn = makeButton(back, QString::fromUtf8(e.glyph), QString::fromUtf8(e.label));
        btn->setFixedSize(300, 54);
        btn->setStyleSheet("IconButton{background:#13202c;border:1px solid #2b3d4f;border-radius:8px;}"
                           "IconButton:hover{background:#1a2b3a;border-color:#3b5670;}"
                           "IconButton:disabled{background:#0e171f;border-color:#1b2836;color:#4a5a69;}");
        if (!e.enabled) btn->setEnabled(false);
        const Mode mode = e.mode;
        connect(btn, &QAbstractButton::clicked, this, [this, mode] { choose(mode); });

        auto *desc = new QLabel(QString::fromUtf8(e.desc));
        desc->setStyleSheet(e.enabled ? "color:#93a7bb;font-size:13px;"
                                      : "color:#42505e;font-size:13px;");
        row->addWidget(btn, 0, Qt::AlignVCenter);
        row->addWidget(desc, 0, Qt::AlignVCenter);
        groupLay->addLayout(row);
    }

    lay->addSpacing(4);
    m_note = new QLabel(QString());
    m_note->setAlignment(Qt::AlignCenter);
    m_note->setStyleSheet("color:#c9755f;font-size:13px;");
    lay->addWidget(m_note);

    lay->addStretch();
    auto *foot = new QLabel(QString::fromUtf8("国防科技大学 · 软件技术基础 大作业　v0.3"));
    foot->setAlignment(Qt::AlignCenter);
    foot->setStyleSheet("color:#3b4a59;font-size:12px;");
    lay->addWidget(foot);
}

void CoverWindow::choose(Mode mode) {
    if (mode == Mode::Single) {
        emit modeChosen(mode);
        return;
    }
    m_note->setText(QString::fromUtf8("「%1」还在做，先玩单人模拟吧")
                        .arg(mode == Mode::Ai ? QString::fromUtf8("人机对战")
                                              : QString::fromUtf8("联网对战")));
}
