#include "MainWindowUi.h"

#include <QFrame>
#include <QMenuBar>
#include <QStatusBar>
#include <QMenu>
#include <QMainWindow>
#include <QIcon>
#include <QActionGroup>
#include <QApplication>
#include <qnamespace.h>

MainWindowUi::MainWindowUi(QObject *parent)
    : QObject(parent)
{
}

MainWindowUi::~MainWindowUi()
{
}

void MainWindowUi::setupUi(QMainWindow *mainWindow, QWidget *imageViewWidget,
                           QWidget *spectrumViewWidget)
{
    if (!mainWindow) {
        return;
    }

    mainWindow->setWindowTitle("EZSpecCam");
    mainWindow->setMinimumSize(800, 600);

    createMenuBar(mainWindow);
    createToolBar(mainWindow);
    createStatusBar(mainWindow);
    setupCentralWidget(mainWindow, imageViewWidget, spectrumViewWidget);
}

void MainWindowUi::createMenuBar(QMainWindow *mainWindow)
{
    QMenuBar *menuBar = mainWindow->menuBar();

    QMenu *menuFile = menuBar->addMenu("&File");

    menuActionOpenFrame = new QAction("&Open Frame...", mainWindow);
    menuActionOpenFrame->setShortcut(QKeySequence::Open);
    menuFile->addAction(menuActionOpenFrame);

    menuFile->addSeparator();

    menuActionSaveFrameAs = new QAction("Save Frame As...", mainWindow);
    menuActionSaveFrameAs->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_S));
    menuFile->addAction(menuActionSaveFrameAs);

    menuActionSaveFrame = new QAction("Save Frame", mainWindow);
    menuActionSaveFrame->setShortcut(QKeySequence(Qt::ALT | Qt::Key_S));
    menuFile->addAction(menuActionSaveFrame);

    menuActionSaveSpectrumAs = new QAction("Save Spectrum As...", mainWindow);
    menuActionSaveSpectrumAs->setEnabled(false);
    menuFile->addAction(menuActionSaveSpectrumAs);

    menuActionSaveSpectrum = new QAction("Save Spectrum", mainWindow);
    menuActionSaveSpectrum->setEnabled(false);
    menuFile->addAction(menuActionSaveSpectrum);

    menuFile->addSeparator();

    menuActionAutoSaveToggle = new QAction("Auto Save", mainWindow);
    menuActionAutoSaveToggle->setCheckable(true);
    menuFile->addAction(menuActionAutoSaveToggle);

    menuActionChangeAutoSaveDir = new QAction("Change Auto-Save Directory...", mainWindow);
    menuFile->addAction(menuActionChangeAutoSaveDir);

    menuFile->addSeparator();

    QMenu *menuCamera = menuBar->addMenu("&Camera");
    menuActionConfig = new QAction("&Config", mainWindow);
    menuActionConfig->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_C));
    menuCamera->addAction(menuActionConfig);

    QMenu *menuAnalyse = menuBar->addMenu("&Analyse");
    menuActionStatistics = new QAction("&Statistics", mainWindow);
    menuActionStatistics->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_A));
    menuAnalyse->addAction(menuActionStatistics);

    // View 的动作只创建一次；主菜单栏和右键菜单通过 createViewMenu() 共用它们
    menuActionShowAxes = new QAction("Show Image Axes", mainWindow);
    menuActionShowAxes->setCheckable(true);
    menuActionShowAxes->setChecked(false);

    menuActionFillWindow = new QAction("Fill Window", mainWindow);
    menuActionFillWindow->setCheckable(true);
    menuActionFillWindow->setChecked(false);

    menuActionScale = new QAction("&Scale...", mainWindow);
    menuActionAxis = new QAction("A&xis...", mainWindow);
    menuActionDisplayStyle = new QAction("Display Style...", mainWindow);

    menuActionProfile = new QAction("&Profile", mainWindow);
    menuActionProfile->setShortcut(QKeySequence(Qt::Key_P));
    menuActionProfile->setShortcutContext(Qt::ApplicationShortcut);

    menuActionHistogram = new QAction("&Histogram", mainWindow);
    menuActionHistogram->setShortcut(QKeySequence(Qt::Key_H));
    menuActionHistogram->setShortcutContext(Qt::ApplicationShortcut);
    // 直方图统计的是图像，spectrumView 模式下没有可统计的对象，
    // 等切到 imageView 再由 MainWindow::switchView 放开
    menuActionHistogram->setEnabled(false);

    // 用 QActionGroup 做互斥，选中哪一项就是当前的配色来源
    m_themeGroup = new QActionGroup(mainWindow);
    menuActionThemeSystem = new QAction("&Follow System", m_themeGroup);
    menuActionThemeSystem->setCheckable(true);
    menuActionThemeLight = new QAction("&Light", m_themeGroup);
    menuActionThemeLight->setCheckable(true);
    menuActionThemeDark = new QAction("&Dark", m_themeGroup);
    menuActionThemeDark->setCheckable(true);
    m_themeGroup->addAction(menuActionThemeSystem);
    m_themeGroup->addAction(menuActionThemeLight);
    m_themeGroup->addAction(menuActionThemeDark);
    // 默认跟着系统，设置在 MainWindow 里同步过来
    menuActionThemeSystem->setChecked(true);

    menuBar->addMenu(createViewMenu(mainWindow));

    QMenu *menuProcess = menuBar->addMenu("&Process");
    // 菜单里的 QAction 默认不显示 tooltip，要 QMenu 显式打开
    menuProcess->setToolTipsVisible(true);

    menuActionVerticalBinning = new QAction("Software Vertical Binning", mainWindow);
    menuActionVerticalBinning->setShortcut(QKeySequence(Qt::Key_V));
    menuActionVerticalBinning->setShortcutContext(Qt::ApplicationShortcut);
    menuActionVerticalBinning->setCheckable(true);
    menuProcess->addAction(menuActionVerticalBinning);

    menuActionRowRange = new QAction("Row Range...", mainWindow);
    menuProcess->addAction(menuActionRowRange);

    menuProcess->addSeparator();
    // 去尖峰在采集管线里执行，谱线和图像看到的是同一份结果。两个菜单项先关着，
    // 等第一帧确定视图模式后由 MainWindow::switchView 放开
    menuActionDespike = new QAction("&Despike", mainWindow);
    menuActionDespike->setShortcut(QKeySequence(Qt::Key_D));
    menuActionDespike->setShortcutContext(Qt::ApplicationShortcut);
    menuActionDespike->setCheckable(true);
    menuActionDespike->setEnabled(false);
    menuActionDespike->setToolTip("Replace cosmic-ray spikes before vertical binning, display "
                                  "and save (only rows inside the current row range)");
    menuProcess->addAction(menuActionDespike);

    menuActionDespikeSettings = new QAction("Despike Settings...", mainWindow);
    menuActionDespikeSettings->setEnabled(false);
    menuProcess->addAction(menuActionDespikeSettings);

    menuProcess->addSeparator();
    menuActionCalibration = new QAction("Calibration...", mainWindow);
    menuProcess->addAction(menuActionCalibration);
    QMenu *menuHelp = menuBar->addMenu("&Help");
    menuActionAbout = new QAction("&About", mainWindow);
    menuHelp->addAction(menuActionAbout);
}

QMenu *MainWindowUi::createViewMenu(QWidget *parent)
{
    QMenu *menuView = new QMenu("&View", parent);
    menuView->setObjectName(QStringLiteral("viewMenu"));

    QMenu *menuPlot = menuView->addMenu("&Plot");
    menuPlot->setObjectName(QStringLiteral("plotMenu"));
    menuPlot->addAction(menuActionFillWindow);
    menuPlot->addSeparator();
    menuPlot->addAction(menuActionDisplayStyle);

    QMenu *menuAxis = menuView->addMenu("&Axis");
    menuAxis->setObjectName(QStringLiteral("axisMenu"));
    menuAxis->addAction(menuActionShowAxes);
    menuAxis->addSeparator();
    menuAxis->addAction(menuActionAxis);
    menuAxis->addAction(menuActionScale);

    menuView->addSeparator();
    menuView->addAction(menuActionProfile);
    menuView->addAction(menuActionHistogram);

    menuView->addSeparator();
    QMenu *menuTheme = menuView->addMenu("&Theme");
    menuTheme->setObjectName(QStringLiteral("themeMenu"));
    if (m_themeGroup) {
        menuTheme->addActions(m_themeGroup->actions());
    }

    return menuView;
}

void MainWindowUi::createToolBar(QMainWindow *mainWindow)
{
    toolBar = new QToolBar("Main Toolbar", mainWindow);
    toolBar->setMovable(false);
    mainWindow->addToolBar(toolBar);

    toolbarActionConfig = new QAction(QIcon(), "Config", mainWindow);
    toolbarActionConfig->setToolTip("Configure camera settings");
    toolBar->addAction(toolbarActionConfig);

    toolBar->addSeparator();

    actionStart = new QAction(QIcon(), "Start", mainWindow);
    actionStart->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_R));
    actionStart->setToolTip("Start capture (Ctrl+R)");
    toolBar->addAction(actionStart);

    actionStop = new QAction(QIcon(), "Stop", mainWindow);
    actionStop->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_T));
    actionStop->setToolTip("Stop capture (Ctrl+T)");
    toolBar->addAction(actionStop);
}

static QFrame* createMarginFrame(QWidget *parent, int width)
{
    QFrame *frame = new QFrame(parent);
    frame->setFixedWidth(width);
    return frame;
}

void MainWindowUi::createStatusBar(QMainWindow *mainWindow)
{
    QStatusBar *statusBar = mainWindow->statusBar();

    stateLabel = new QLabel("State: Disconnected", statusBar);
    stateLabel->setObjectName(QStringLiteral("stateLabel"));
    statusBar->addWidget(stateLabel);
    statusBar->addPermanentWidget(createMarginFrame(statusBar, 10));

    coordLabel = new QLabel(QString(), statusBar);
    coordLabel->setObjectName(QStringLiteral("coordLabel"));
    statusBar->addPermanentWidget(createMarginFrame(statusBar, 10));
    statusBar->addPermanentWidget(coordLabel);
    statusBar->addPermanentWidget(createMarginFrame(statusBar, 10));

    // 还没有十字线时不占位：隐藏会让布局把它的宽度一并收回去，而不是留下
    // 一个空标签。初始状态也走 setCrosshairInfo，可见性只有这一处说了算。
    //
    // 用 addPermanentWidget 而不是 addWidget：showMessage() 这类临时提示会把
    // addWidget 加进去的 widget 全藏起来、在它们原来的矩形上画提示文字，读数
    // 若被 setCrosshairInfo() 里的 setVisible(true) 拉回来，两段文字就会
    // 叠在同一块矩形上。常驻 widget 不受 showMessage() 影响。
    setCrosshairInfo(QString());

    fpsLabel = new QLabel("FPS: 0", statusBar);
    statusBar->addPermanentWidget(createMarginFrame(statusBar, 10));
    statusBar->addPermanentWidget(fpsLabel);
    statusBar->addPermanentWidget(createMarginFrame(statusBar, 10));

    frameCountLabel = new QLabel("Frames: 0", statusBar);
    statusBar->addPermanentWidget(createMarginFrame(statusBar, 10));
    statusBar->addPermanentWidget(frameCountLabel);
}

void MainWindowUi::setCrosshairInfo(const QString &text)
{
    if (!coordLabel) {
        return;
    }
    coordLabel->setText(text);
    coordLabel->setVisible(!text.isEmpty());
}

void MainWindowUi::setupCentralWidget(QMainWindow *mainWindow, QWidget *imageViewWidget,
                                      QWidget *spectrumViewWidget)
{
    centralStackedWidget = new QStackedWidget(mainWindow);
    centralStackedWidget->addWidget(imageViewWidget);
    centralStackedWidget->addWidget(spectrumViewWidget);
    mainWindow->setCentralWidget(centralStackedWidget);
}
