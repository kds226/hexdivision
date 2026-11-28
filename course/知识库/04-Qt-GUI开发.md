# 第4章 基于 Qt 的 GUI 应用程序开发

课件标题为"基于QT的GUI应用程序开发"，编号与本库一致记为第4章（数据结构章记为第5章）。本章既考概念，也直接决定大作业的界面与交互得分。

## 第0节 大作业与评分标准

### 4.0-1 评分标准

- 定义：大作业按五项计分，合计 100 分。
- 要点：
  1. 面向对象 20 分。
  2. Qt 功能 20 分。
  3. 软件工程规范 20 分。
  4. 创新加分 10 分。
  5. 自评 30 分。
  6. 结论：面向对象与 Qt 各占五分之一，软件工程规范同样五分之一，三者都不能丢；自评占三成，说明过程材料（文档、评审、分工记录）要留痕。
- 出处：第0节（P2）。
- 考法：答辩与自评表按这五项逐条给分。
- 代码：无。
- 落点：项目交付前按五项逐条自查。

### 4.0-2 实验任务与目的

- 定义：大作业是"可视化兵力部署及推演仿真系统"，用一块单位矩形空白作战区域，红蓝两方分批在本方半场部署兵力与装备，按规则推演，部署合理的一方获胜。
- 要点：
  1. 目的三项：熟练掌握 Qt 库的使用与调试方法；掌握用面向对象思想设计应用系统的能力；理解无人作战攻防对抗、兵力部署与红蓝对抗推演的基本原理与一般方法。
  2. 功能要求：编制对抗推演程序与胜负判断程序。
  3. 区域约束：单位矩形作战区域，红蓝各占一半。
- 出处：第0节（P3）。
- 考法：答辩开场讲清任务与规则。
- 代码：无。
- 落点：与项目 hexdivision 的需求一一对应。

### 4.0-3 实验要求（必逐条满足）

- 定义：大作业有硬性功能与数据约束，缺一项即扣分。
- 要点：
  1. 界面较美观，推演可即时互动：可中断推演、控制作战单位、对单位发出或修改指令。
  2. 提出面向对象的数据系统设计方案，并给出较详细的设计文档。
  3. 至少 10 种以上类型武器装备（如雷达、坦克、飞机、自行火炮、导弹发射车、装甲车、单兵+冲锋枪等）。
  4. 每个武器类型至少 3 种以上不同型号、不同性能的装备。
  5. 按脚本生成红蓝双方兵力单元并部署：位置必须在本方半场，还需速度、方向、上场时间。
  6. 双方全部装备单元总造价都必须小于给定值。
  7. 每个单元有随时间推演的动态属性：生命值（<0 表示被击毁自动失效）、当前位置、速度（随生命值减少而下降）、行进方向、剩余弹药量。
  8. 推演规则：无障碍时按部署方向与当前速度前进；对进入射程内最近的敌方目标自动攻击；弹药为 0 停止攻击；生命值为 0 自动失效。
  9. 每推进一步更新双方动态属性并显示剩余兵力与状态报告；一方被完全摧毁则判对方胜利。
- 出处：第0节（P4–P6）。
- 考法：验收时逐条对照演示；缺"10 类×3 型号"是最常见的丢分点。
- 代码：无。
- 落点：需求规格说明书的功能需求按这九条编号。

## 第1节 GUI 程序

### 4.1-1 CLI 程序与 GUI 程序的关系

- 定义：GUI 程序是在 CLI 程序之上增加图形显示与事件驱动控制架构的程序形态。
- 要点：
  1. 时间线：20 世纪 70 年代初 Unix；1981 年 MS-DOS 1.0（2000 年发布最后版本 8.0）；1983–1985 年 Apple Lisa 与 MS-Windows 1.0；现代为 Windows 10、Android、macOS、Ubuntu 等图形系统。
  2. CLI 按"输入—计算—输出"顺序执行；GUI 增加了消息循环，由用户操作驱动。
- 出处：第1节（P8）。
- 考法：简答"CLI 与 GUI 程序结构的区别"。
- 代码：无。
- 落点：无。

### 4.1-2 GUI 典型应用与基本元素

- 定义：GUI 的典型应用是 MS Word、PowerPoint、Photoshop 等；界面由 Widgets（控件）拼成。
- 要点：
  1. 一个应用窗口的固定构件：应用程序图标、菜单栏（Menu）、标题栏（Title）、窗口边框（Window Frame）。
  2. Qt 的控件承担五类交互：触发动作、输入数据、展示信息、缩放大小、其他交互。
  3. 常见控件形态：文本输入框配滑块、带列表与进度条的对话框、复选框组、单选按钮选项卡、带滚动条的文本区域。
- 出处：第1节（P9–P10）。
- 考法：给界面截图指出各控件对应的交互类型。
- 代码：无。
- 落点：主界面按这五类交互组织控件。

## 第2节 编写第一个 GUI 程序

### 4.2-1 用 Win32 API 编程的负担

- 定义：直接用 Win32 API 写窗口需要注册窗口类、创建窗口、进入消息循环，代码量大且与平台绑定。
- 要点：
  1. 固定套路：填 `WNDCLASS`（窗口过程、实例句柄、类名）→ `RegisterClass` → `CreateWindowEx` → `ShowWindow`。
  2. 程序入口是 `wWinMain`，不是标准 `main`。
  3. 每个平台一套 API，换平台要重写，这是 Qt 要解决的问题。
- 出处：第2节（P12）。
- 考法：对比 Win32 与 Qt 的入口函数与代码量。
- 代码：无。
- 落点：无。

### 4.2-2 Qt 的封装与跨平台

- 定义：Qt 对操作系统底层 API（GUI、网络、数据库、外设等）做了面向对象封装，从而实现跨平台开发。
- 要点：
  1. 层次关系：底层是 DOS、Unix 类 OS、Win32 等系统，向上通过 API 支撑 Qt，再向上是应用程序。
  2. Qt 之上还有资源管理、基础架构、系统功能三类模块。
  3. 程序入口统一为 `main()`（Win32 是 `WinMain()`），这是跨平台的第一层收益。
  4. 换平台只需重新编译，源码基本不动。
- 出处：第2节（P13）。
- 考法：简答"Qt 为什么能跨平台"。
- 代码：无。
- 落点：项目所有 GUI 代码只用 Qt API，不直接调 Win32。

### 4.2-3 Qt 程序的基本结构与事件循环

- 定义：Qt 程序结构是 main 函数创建 QApplication 与主窗口、显示窗口，最后进入 `a.exec()` 事件循环。
- 要点：
  1. 标准骨架四步：`QApplication a(argc, argv);` → 创建窗口对象 → `w.show();` → `return a.exec();`
  2. "GUI 程序不光增加了图形显示，还突破了传统 CLI 程序的控制架构"：控制权交给消息循环，由事件驱动。
  3. 与 CLI 对比：CLI 是 main → 函数1 → 函数2 → 返回；GUI 是 main → 定义主窗口 → 创建主窗口 → 创建窗口元素 → 进入消息循环。
  4. `a.exec()` 不返回，直到窗口关闭，这是与顺序程序最大的区别。
  5. 三条 QWidget 常识：QWidget 是所有界面对象的基类；没有父控件的 widget 是独立顶层窗口；有父控件的 widget 是子控件，显示在父控件内。
- 出处：第2节（P14–P15）。
- 考法：默写 Qt 程序骨架（必考）；问"a.exec() 做了什么"。
- 代码：
  ```cpp
  #include "widget.h"
  #include <QApplication>
  int main(int argc, char *argv[]) {
      QApplication a(argc, argv);
      Widget w;
      w.show();
      return a.exec();
  }
  ```
- 落点：项目 main.cpp 按此骨架写。

## 第3节 Qt 的 GUI 控件（类）

### 4.3-1 Qt 类层次总览

- 定义：Qt 的界面类都挂在 QObject 之下，QWidget 是所有控件的基类。
- 要点：
  1. 根节点 QObject，分出 QThread 与 QWidget 两支。
  2. QWidget 下分 QAbstractButton、QDialog、QMainWindow、QFrame 等。
  3. QAbstractButton 再分出 QCheckBox、QPushButton、QRadioButton 等具体按钮。
  4. 记这条链的意义：凡是 QObject 派生类都能用信号与槽，这是第4节的前提。
- 出处：第3节（P17）。
- 考法：画 Qt 类层次图；问"为什么控件能用信号槽"（都继承 QObject）。
- 代码：无。
- 落点：无。

### 4.3-2 窗口类

- 定义：窗口类有三个：QWidget、QMainWindow、QDialog，后两者继承 QWidget。
- 要点：
  1. QWidget 是最基础的窗口，自定义界面一般直接继承它。
  2. QMainWindow 带菜单栏、工具栏、状态栏，适合主窗口。
  3. QDialog 是对话框，常用于模态交互（确认、设置）。
- 出处：第3节（P18）。
- 考法：给场景选窗口基类。
- 代码：无。
- 落点：主窗口继承 QWidget（课件的自定义窗口即如此）。

### 4.3-3 布局类

- 定义：布局类负责自动排列控件，QLayout 同时继承 QObject 与 QLayoutItem。
- 要点：
  1. 继承链：QObject 与 QLayoutItem → QLayout → QBoxLayout → QVBoxLayout / QHBoxLayout。
  2. QVBoxLayout 垂直排列，QHBoxLayout 水平排列；两者可嵌套组合出任意界面。
  3. 用布局而不是手写坐标，窗口缩放时控件自动重排。
- 出处：第3节（P19）。
- 考法：给界面要求选择布局组合；问"为什么不用 setGeometry 手排"。
- 代码：无。
- 落点：界面一律用布局管理器，禁止手写绝对坐标。

### 4.3-4 标签类

- 定义：QLabel 用于显示文本或图片，继承链为 QLabel → QFrame → QWidget。
- 要点：
  1. `setText()` 设置显示文字。
  2. QLabel 默认只读，不能输入。
  3. 可以用 `setPixmap()` 显示图片。
- 出处：第3节（P20）。
- 考法：填空补 QLabel 的继承链。
- 代码：无。
- 落点：状态栏、提示文字用 QLabel。

### 4.3-5 数据交互类

- 定义：数据交互类用于输入与选择，常见 QLineEdit、QComboBox、QSpinBox，均继承 QWidget。
- 要点：
  1. QLineEdit：单行文本输入，密码用 `setEchoMode(QLineEdit::Password)`。
  2. QComboBox：下拉选择。
  3. QSpinBox：整数微调。
- 出处：第3节（P21）。
- 考法：给输入需求选控件。
- 代码：无。
- 落点：参数设置面板用这三类控件。

### 4.3-6 按钮控制类

- 定义：按钮类继承链为 QPushButton → QAbstractButton → QWidget。
- 要点：
  1. QAbstractButton 是抽象基类，QPushButton、QCheckBox、QRadioButton 都是它的派生类。
  2. 按钮的核心用途是发出 clicked 信号，再连到槽函数。
  3. `setText()` 设置按钮文字。
- 出处：第3节（P22）。
- 考法：填空补继承链；问"QAbstractButton 为什么不能实例化"。
- 代码：无。
- 落点：所有操作按钮用 QPushButton。

### 4.3-7 登录界面实例（纯代码构建）

- 定义：不用 .ui 文件，全部用代码创建控件与布局，可做出完整登录界面。
- 要点：
  1. 创建窗口并设尺寸标题：`window.resize(240, 200); window.setWindowTitle("First Window");`
  2. 创建控件：两个 QLabel、两个 QLineEdit、两个 QPushButton。
  3. 布局三段式：第一行"标签+输入框"用 QHBoxLayout，第二行同理，第三行两个按钮，最后套一个 QVBoxLayout 装上三行。
  4. `window.setLayout(&vbox_layout)` 把布局挂到窗口。
  5. 密码框要设 `setEchoMode(QLineEdit::Password)`。
- 出处：第3节（P23）。
- 考法：手写一个登录界面的构造函数（必考编程题）。
- 代码：
  ```cpp
  QVBoxLayout vbox_layout;
  QHBoxLayout hbox_layout_1, hbox_layout_2, hbox_layout_3;
  hbox_layout_1.addWidget(&label_name);
  hbox_layout_1.addWidget(&line_edit_name);
  vbox_layout.addLayout(&hbox_layout_1);
  window.setLayout(&vbox_layout);
  ```
- 落点：登录/设置对话框按此写法。

### 4.3-8 自定义窗口类

- 定义：把窗口封装成类，继承 QWidget，成员保存各控件的指针，构造函数里创建并布局。
- 要点：
  1. 类声明要加 `Q_OBJECT` 宏，否则信号槽不生效。
  2. 前向声明 `class QLineEdit;` 可减少头文件依赖。
  3. 成员指针初始化为 `nullptr`：`username_edit`、`password_edit`、`login_button`、`exit_button`。
  4. 构造函数初始化列表调用基类：`My_First_Window::My_First_Window(QWidget* parent) : QWidget(parent)`。
  5. 控件用 `new` 创建并传 `this` 作父对象，由父对象负责释放，不必手写 delete。
- 出处：第3节（P24–P26）。
- 考法：写出自定义窗口类的声明与构造函数（必考）。
- 代码：
  ```cpp
  class My_First_Window : public QWidget {
      Q_OBJECT
  public:
      explicit My_First_Window(QWidget* parent = nullptr);
  private:
      QLineEdit* username_edit = nullptr;
      QLineEdit* password_edit = nullptr;
      QPushButton* login_button = nullptr;
      QPushButton* exit_button = nullptr;
  };
  ```
- 落点：项目的每个界面都写成独立的窗口类。

### 4.3-9 布局的细节设置

- 定义：布局可设外边距与控件间距，使界面留白合理。
- 要点：
  1. `setContentsMargins(左, 上, 右, 下)` 设外边距，课件取 `(40, 30, 40, 30)`。
  2. `setSpacing(8)` 设控件之间的间距。
  3. 每个控件用 `addWidget` 加入，子布局用 `addLayout` 加入。
  4. 所需头文件：`<QLabel>`、`<QLineEdit>`、`<QPushButton>`、`<QVBoxLayout>`。
- 出处：第3节（P25–P27）。
- 考法：补齐布局代码的边距与间距调用。
- 代码：
  ```cpp
  auto* main_layout = new QVBoxLayout(this);
  main_layout->setContentsMargins(40, 30, 40, 30);
  main_layout->setSpacing(8);
  ```
- 落点：界面美观分（Qt 功能 20 分）靠这组参数。

## 第4节 GUI 程序界面与功能的统一

### 4.4-1 信号与槽机制

- 定义：信号在对象内部状态改变时发出，槽是收到信号后被调用的普通 C++ 函数。
- 要点：
  1. 三条原文：信号由对象在其内部状态变化时发出；槽在与之连接的信号发出时被调用；槽是普通 C++ 函数，唯一特别之处是信号可以连接到它。
  2. 连接语法：`connect(发送者, 信号, 接收者, 槽)`，课件示例 `connect(Object1, signal1, Object2, slot1)`。
  3. 一个信号可连多个槽（Object1.signal1 同时连 Object2.slot1 与 slot2），多个信号也可连同一个槽。
  4. 类里必须有 `Q_OBJECT` 宏，否则元对象系统不生成信号槽代码。
- 出处：第4节（P29）。
- 考法：简答"信号与槽是什么"（必考）；写出把按钮点击连到槽的 connect。
- 代码：
  ```cpp
  connect(login_button, &QPushButton::clicked, this, &My_First_Window::handle_login);
  ```
- 落点：所有交互用信号槽连接，不写轮询。

### 4.4-2 事件机制

- 定义：事件由用户交互或系统产生，QEvent 是所有事件类的基类。
- 要点：
  1. 两类来源：与用户交互时发生（按下鼠标 QMousePressEvent、敲击键盘 QKeyPressEvent）；系统自动发生（计时器 QTimerEvent）。
  2. 类层次：QEvent 下分 QCloseEvent、QInputEvent（含 QKeyEvent、QMouseEvent）、QTimerEvent、QDragEnterEvent 等。
  3. 事件流转：`QCoreApplication::exec()` 从事件队列取本地窗口系统事件，转成 QEvent，再发给 QObject。
  4. 关键区分：事件和信号并不相同——事件是底层输入，信号是对象状态变化的通知。
- 出处：第4节（P30–P31）。
- 考法：辨析"事件与信号的区别"（必考易错）；说出三种事件类。
- 代码：无。
- 落点：鼠标选中单位用事件处理，不用信号。

### 4.4-3 事件处理函数的重新实现

- 定义：QObject 通过 `QObject::event()` 接收事件，控件通过 `QWidget::event()`；自定义处理靠重载具体事件函数（多态）。
- 要点：
  1. 三个常用鼠标事件处理函数：`mouseMoveEvent(QMouseEvent*)`、`mousePressEvent(QMouseEvent*)`、`mouseReleaseEvent(QMouseEvent*)`。
  2. 重载即多态：父类声明虚函数，子类重写，事件分发时调到子类版本。
  3. 这是第3章"虚函数 + 多态"在 Qt 里的直接落地。
- 出处：第4节（P32）。
- 考法：写出鼠标按下事件的处理函数；问"重载事件函数用的是哪个 OOP 特性"。
- 代码：
  ```cpp
  void mousePressEvent(QMouseEvent* eventPress);
  void mouseMoveEvent(QMouseEvent* eventMove);
  void mouseReleaseEvent(QMouseEvent* releaseEvent);
  ```
- 落点：地图上拖拽部署、框选单位都靠这三个函数。

## 第5节 Qt 的可视化：图形

### 4.5-1 图形框架三要素

- 定义：Qt 的 2D 图形框架由 Scene（场景）、Item（图元）、View（视图）三层构成。
- 要点：
  1. Scene 是一个无限大的平面，负责管理所有 Item 的位置与状态。
  2. Item 是场景里的可绘制对象（圆、矩形、文本、图片等）。
  3. View 是显示 Scene 的窗口部件，一个 Scene 可被多个 View 同时显示。
  4. 分工记忆：Scene 管数据与空间，Item 管画什么，View 管怎么看。
- 出处：第5节（P34）。
- 考法：简答"Scene、Item、View 三者关系"（必考）。
- 代码：无。
- 落点：六边形地图用 QGraphicsScene 承载，每个格与单位是 Item。

### 4.5-2 Scene / Item / View 的类层次

- 定义：三者各有明确的继承位置，Item 有多种具体类型。
- 要点：
  1. QGraphicsScene 继承 QObject。
  2. QGraphicsItem 的分支：QAbstractGraphicsShapeItem（含 QGraphicsEllipseItem、QGraphicsPathItem、QGraphicsPolygonItem、QGraphicsRectItem、QGraphicsSimpleTextItem）、QGraphicsLineItem、QGraphicsObject、QGraphicsTextItem、QGraphicsPixmapItem、QGraphicsVideoItem、QGraphicsWidget、QGraphicsSVGItem 等。
  3. QGraphicsView 的继承链：QObject 与 QPaintDevice → QWidget → QFrame → QAbstractScrollArea → QGraphicsView。
  4. 记 QGraphicsView 链的意义：它是个带滚动区的 QWidget，因此可以像普通控件一样放进布局。
- 出处：第5节（P35–P37）。
- 考法：填空补 QGraphicsView 的继承链；问"QGraphicsPixmapItem 用来做什么"。
- 代码：无。
- 落点：地图视图用 QGraphicsView + QGraphicsScene + 自定义 Item。
