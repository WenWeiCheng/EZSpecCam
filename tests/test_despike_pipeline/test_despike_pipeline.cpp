// 去尖峰管线的集成测试。
//
// 去尖峰不再是显示层的小把戏：它在 MainWindow 里、verticalBinning 之前执行，
// 所以谱线看到的必须是去尖峰之后的二维图；行范围与 vbin 共用；关掉开关后要能
// 从校正后的原图恢复。这些行为只有把真实的 MainWindow 跑起来才看得到。
#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QContextMenuEvent>
#include <QDoubleSpinBox>
#include <QMenu>
#include <QDateTime>
#include <QFile>
#include <QImage>
#include <QJsonDocument>
#include <QJsonObject>
#include <QObject>
#include <QPushButton>
#include <QSpinBox>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>

#include "CameraTypes.h"
#include "widgets/MainWindow.h"
#include "widgets/display/ImageViewWidget.h"
#include "widgets/display/HistogramWindow.h"
#include "widgets/display/LineViewWidget.h"
#include "widgets/dialogs/AxisDialog.h"
#include "widgets/dialogs/PlotDialog.h"
#include "widgets/dialogs/RowRangeDialog.h"

namespace {

constexpr int kWidth = 64;
constexpr int kHeight = 48;
constexpr int kBackground = 1000;
constexpr int kSpikeValue = 6000;
constexpr int kInsideSpikeRow = 24;
constexpr int kOutsideSpikeRow = 5;
constexpr int kSpikeColumn = 32;

QImage frameWithSpikes()
{
    QImage image(kWidth, kHeight, QImage::Format_Grayscale16);
    for (int y = 0; y < kHeight; ++y) {
        ushort *line = reinterpret_cast<ushort *>(image.scanLine(y));
        for (int x = 0; x < kWidth; ++x) {
            line[x] = static_cast<ushort>(kBackground);
        }
    }
    reinterpret_cast<ushort *>(image.scanLine(kInsideSpikeRow))[kSpikeColumn] =
        static_cast<ushort>(kSpikeValue);
    reinterpret_cast<ushort *>(image.scanLine(kOutsideSpikeRow))[kSpikeColumn] =
        static_cast<ushort>(kSpikeValue);
    return image;
}

void deliverFrame(MainWindow &window, const QImage &image)
{
    ImageData frame;
    frame.image = image;
    frame.timestamp = QDateTime::currentMSecsSinceEpoch();
    frame.frameNumber = 1;

    QVERIFY(QMetaObject::invokeMethod(&window, "onCameraFrameReady",
                                      Qt::DirectConnection, Q_ARG(ImageData, frame)));
}

QAction *findAction(MainWindow &window, const QString &plainText)
{
    for (QAction *action : window.findChildren<QAction *>()) {
        QString text = action->text();
        text.remove(QLatin1Char('&'));
        if (text == plainText) {
            return action;
        }
    }
    return nullptr;
}

bool hasSeparatorBetween(QMenu *menu, QAction *first, QAction *second)
{
    const QList<QAction *> actions = menu->actions();
    const int firstIndex = actions.indexOf(first);
    const int secondIndex = actions.indexOf(second);
    if (firstIndex < 0 || secondIndex <= firstIndex) {
        return false;
    }
    for (int i = firstIndex + 1; i < secondIndex; ++i) {
        if (actions.at(i)->isSeparator()) {
            return true;
        }
    }
    return false;
}

} // namespace

class TestDespikePipeline : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void cleanupTestCase() {}

    void test_toggle_rebuilds_image_and_spectrum();
    void test_row_range_limits_despike();
    void test_save_includes_despike();
    void test_save_spectrum_uses_current_axis_calibration();
    void test_view_menu_in_context_menus();
    void test_histogram_works_in_spectrum_view();
    void test_axis_dialog_applies_axis_settings();
    void test_plot_dialog_applies_plot_settings();

private:
    QTimer *m_modalDismiss = nullptr;
};

void TestDespikePipeline::initTestCase()
{
    // No camera is connected, so AppController reports an error and MainWindow
    // answers with a modal message box. Nothing would ever dismiss it.
    m_modalDismiss = new QTimer(this);
    m_modalDismiss->setInterval(50);
    connect(m_modalDismiss, &QTimer::timeout, this, [] {
        if (auto *dialog = QApplication::activeModalWidget()) {
            dialog->close();
        }
    });
    m_modalDismiss->start();
}

void TestDespikePipeline::test_toggle_rebuilds_image_and_spectrum()
{
    MainWindow window;
    window.resize(1130, 870);
    window.show();
    QCoreApplication::processEvents();

    // MainWindow 的 updateDisplay() 有 33 ms 的节流，构造函数里刚启动计时器，
    // 第一帧来太快要先等它过期
    QTest::qWait(50);

    auto *imageView = window.findChild<ImageViewWidget *>();
    auto *spectrumView = window.findChild<LineViewWidget *>();
    QAction *despikeAction = findAction(window, QStringLiteral("Despike"));
    QAction *vbinAction = findAction(window, QStringLiteral("Software Vertical Binning"));
    QVERIFY(imageView);
    QVERIFY(spectrumView);
    QVERIFY(despikeAction);
    QVERIFY(vbinAction);

    deliverFrame(window, frameWithSpikes());
    QTest::qWait(50);

    // 去尖峰关闭：二维图保留两个孤立尖峰
    QCOMPARE(imageView->pixelValue(kSpikeColumn, kInsideSpikeRow), kSpikeValue);
    QCOMPARE(imageView->pixelValue(kSpikeColumn, kOutsideSpikeRow), kSpikeValue);

    // 打开去尖峰：默认行范围是整幅图，两个尖峰都该被替换
    despikeAction->setChecked(true);
    QCoreApplication::processEvents();
    QCOMPARE(imageView->pixelValue(kSpikeColumn, kInsideSpikeRow), kBackground);
    QCOMPARE(imageView->pixelValue(kSpikeColumn, kOutsideSpikeRow), kBackground);

    // 再打开 vbin：谱线必须来自去尖峰之后的二维图，尖峰列不再多出 2×5000
    vbinAction->setChecked(true);
    QCoreApplication::processEvents();
    QVERIFY(spectrumView->hasData());
    QCOMPARE(spectrumView->yData().size(), kWidth);
    QCOMPARE(spectrumView->yData()[kSpikeColumn],
             static_cast<double>(kBackground * kHeight));

    // 关掉去尖峰，同一帧重新 binning 后尖峰应该回来
    despikeAction->setChecked(false);
    QCoreApplication::processEvents();
    QCOMPARE(spectrumView->yData()[kSpikeColumn],
             static_cast<double>(kBackground * kHeight + 2 * (kSpikeValue - kBackground)));
}

void TestDespikePipeline::test_row_range_limits_despike()
{
    MainWindow window;
    window.resize(1130, 870);
    window.show();
    QCoreApplication::processEvents();

    // MainWindow 的 updateDisplay() 有 33 ms 的节流，构造函数里刚启动计时器，
    // 第一帧来太快要先等它过期
    QTest::qWait(50);

    auto *imageView = window.findChild<ImageViewWidget *>();
    auto *spectrumView = window.findChild<LineViewWidget *>();
    QAction *despikeAction = findAction(window, QStringLiteral("Despike"));
    QAction *vbinAction = findAction(window, QStringLiteral("Software Vertical Binning"));
    QVERIFY(imageView);
    QVERIFY(spectrumView);
    QVERIFY(despikeAction);
    QVERIFY(vbinAction);

    deliverFrame(window, frameWithSpikes());
    QTest::qWait(50);

    despikeAction->setChecked(true);
    QCoreApplication::processEvents();

    // 通过真实的 Row Range 对话框把范围设成第 21..28 行（1-based，
    // 即内部 0-based 的 20..27）
    QVERIFY(QMetaObject::invokeMethod(&window, "on_rowRange_triggered"));
    QCoreApplication::processEvents();
    auto *rangeDialog = window.findChild<RowRangeDialog *>();
    QVERIFY(rangeDialog);
    rangeDialog->setRange(21, 28);
    QVERIFY(QMetaObject::invokeMethod(rangeDialog, "onApplyClicked"));
    QCoreApplication::processEvents();

    // Apply 会自动打开 vbin；谱线只累加这 8 行，范围内的尖峰已被摘掉
    QVERIFY(spectrumView->hasData());
    QCOMPARE(spectrumView->yData()[kSpikeColumn],
             static_cast<double>(kBackground * 8));

    // 关掉 vbin 看二维图：范围内被替换，范围外原样保留
    vbinAction->setChecked(false);
    QCoreApplication::processEvents();
    QCOMPARE(imageView->pixelValue(kSpikeColumn, kInsideSpikeRow), kBackground);
    QCOMPARE(imageView->pixelValue(kSpikeColumn, kOutsideSpikeRow), kSpikeValue);
}

void TestDespikePipeline::test_save_includes_despike()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    MainWindow window;
    window.resize(1130, 870);
    window.show();
    QCoreApplication::processEvents();
    QTest::qWait(50);

    QAction *despikeAction = findAction(window, QStringLiteral("Despike"));
    QVERIFY(despikeAction);

    deliverFrame(window, frameWithSpikes());
    QTest::qWait(50);

    despikeAction->setChecked(true);
    QCoreApplication::processEvents();

    // 部分行范围 + vbin：实时管线只处理 ROI，完整的二维图在保存时才补齐
    QVERIFY(QMetaObject::invokeMethod(&window, "on_rowRange_triggered"));
    QCoreApplication::processEvents();
    auto *rangeDialog = window.findChild<RowRangeDialog *>();
    QVERIFY(rangeDialog);
    rangeDialog->setRange(21, 28);
    QVERIFY(QMetaObject::invokeMethod(rangeDialog, "onApplyClicked"));
    QCoreApplication::processEvents();

    const QString csvPath = dir.filePath(QStringLiteral("frame.csv"));
    QVERIFY(QMetaObject::invokeMethod(&window, "saveFrameToFile",
                                      Qt::DirectConnection,
                                      Q_ARG(QString, csvPath)));

    QTRY_VERIFY_WITH_TIMEOUT(QFile::exists(csvPath), 5000);
    const QString metadataPath = dir.filePath(QStringLiteral("frame_metadata.json"));
    QTRY_VERIFY_WITH_TIMEOUT(QFile::exists(metadataPath), 5000);

    // 保存的是完整二维图：范围内被替换，范围外保持原值
    QFile csv(csvPath);
    QVERIFY(csv.open(QIODevice::ReadOnly | QIODevice::Text));
    const QList<QByteArray> lines = csv.readAll().split('\n');
    QVERIFY2(lines.size() > kHeight, "saved CSV does not have enough rows");

    const QList<QByteArray> insideRow = lines[kInsideSpikeRow].split(',');
    const QList<QByteArray> outsideRow = lines[kOutsideSpikeRow].split(',');
    QCOMPARE(insideRow.size(), kWidth);
    QCOMPARE(outsideRow.size(), kWidth);
    QCOMPARE(insideRow[kSpikeColumn].toInt(), kBackground);
    QCOMPARE(outsideRow[kSpikeColumn].toInt(), kSpikeValue);

    // metadata 记录的是实际生效的行范围（1-based）和阈值
    QFile metadata(metadataPath);
    QVERIFY(metadata.open(QIODevice::ReadOnly | QIODevice::Text));
    const QJsonObject root = QJsonDocument::fromJson(metadata.readAll()).object();
    const QJsonObject software = root.value(QStringLiteral("softwareSettings")).toObject();
    QCOMPARE(software.value(QStringLiteral("despikeApplied")).toBool(), true);
    QCOMPARE(software.value(QStringLiteral("despikeStartRow")).toInt(), 21);
    QCOMPARE(software.value(QStringLiteral("despikeEndRow")).toInt(), 28);
    QCOMPARE(software.value(QStringLiteral("despikePrimaryThreshold")).toDouble(), 3.5);
}

void TestDespikePipeline::test_save_spectrum_uses_current_axis_calibration()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    MainWindow window;
    window.resize(1130, 870);
    window.show();
    QCoreApplication::processEvents();
    QTest::qWait(50);

    auto *spectrumView = window.findChild<LineViewWidget *>();
    QAction *vbinAction = findAction(window, QStringLiteral("Software Vertical Binning"));
    QAction *saveSpectrum = findAction(window, QStringLiteral("Save Spectrum"));
    QAction *saveSpectrumAs = findAction(window, QStringLiteral("Save Spectrum As..."));
    QVERIFY(spectrumView);
    QVERIFY(vbinAction);
    QVERIFY(saveSpectrum);
    QVERIFY(saveSpectrumAs);
    QVERIFY(!saveSpectrum->isEnabled());
    QVERIFY(!saveSpectrumAs->isEnabled());

    deliverFrame(window, frameWithSpikes());
    QTest::qWait(50);
    // 2D 帧在图像视图里，没有可保存的光谱
    QVERIFY(!saveSpectrum->isEnabled());

    vbinAction->setChecked(true);
    QCoreApplication::processEvents();
    QCoreApplication::processEvents();
    QVERIFY(spectrumView->hasData());
    QVERIFY(saveSpectrum->isEnabled());
    QVERIFY(saveSpectrumAs->isEnabled());

    // 通过 Axis 对话框把 X 轴切到波长，5 个点落在 λ(i) = 2 + 3i + 0.5i² 上；
    // 表格里的 Pixel 是 1-based，所以第 i 个内部索引显示为 Pixel i+1
    auto *axisDialog = window.findChild<AxisDialog *>();
    QVERIFY(axisDialog);
    auto *unitCombo = axisDialog->findChild<QComboBox *>(
        QStringLiteral("xAxisUnitCombo"));
    auto *table = axisDialog->findChild<QTableWidget *>(
        QStringLiteral("axisCalibrationTable"));
    auto *degree = axisDialog->findChild<QSpinBox *>(
        QStringLiteral("polynomialDegreeSpin"));
    auto *apply = axisDialog->findChild<QPushButton *>(
        QStringLiteral("axisApplyButton"));
    QVERIFY(unitCombo);
    QVERIFY(table);
    QVERIFY(degree);
    QVERIFY(apply);
    unitCombo->setCurrentIndex(unitCombo->findText(QStringLiteral("Wavelength")));
    degree->setValue(2);
    table->setRowCount(5);
    for (int row = 0; row < 5; ++row)
    {
        const double x = row;
        table->setItem(row, 0, new QTableWidgetItem(QString::number(x + 1.0)));
        table->setItem(row, 1, new QTableWidgetItem(
                                   QString::number(2.0 + 3.0 * x + 0.5 * x * x)));
    }
    QTest::mouseClick(apply, Qt::LeftButton);
    QCoreApplication::processEvents();
    QVERIFY(qAbs(spectrumView->xData().first() - 2.0) < 1e-9);
    QVERIFY(qAbs(spectrumView->xData().at(1) - 5.5) < 1e-9);

    const QString csvPath = dir.filePath(QStringLiteral("spectrum.csv"));
    QVERIFY(QMetaObject::invokeMethod(&window, "saveSpectrumToFile",
                                      Qt::DirectConnection,
                                      Q_ARG(QString, csvPath)));
    QFile csv(csvPath);
    QVERIFY(csv.open(QIODevice::ReadOnly | QIODevice::Text));
    const QList<QByteArray> lines = csv.readAll().split('\n');
    QVERIFY2(lines.size() > kWidth, "saved spectrum does not have enough rows");
    QCOMPARE(lines.at(0), QByteArray("Wavelength,Intensity"));
    const QList<QByteArray> firstRow = lines.at(1).split(',');
    QCOMPARE(firstRow.size(), 2);
    QVERIFY(qAbs(firstRow.at(0).toDouble() - 2.0) < 1e-9);
    QCOMPARE(firstRow.at(1).toInt(), kBackground * kHeight);
}

void TestDespikePipeline::test_view_menu_in_context_menus()
{
    MainWindow window;
    window.resize(1130, 870);
    window.show();
    QCoreApplication::processEvents();
    QTest::qWait(50);

    auto *imageView = window.findChild<ImageViewWidget *>();
    auto *spectrumView = window.findChild<LineViewWidget *>();
    QVERIFY(imageView);
    QVERIFY(spectrumView);

    deliverFrame(window, frameWithSpikes());
    QTest::qWait(50);

    QAction *plotAction = findAction(window, QStringLiteral("Plot..."));
    QAction *axisAction = findAction(window, QStringLiteral("Axis..."));
    QAction *profileAction = findAction(window, QStringLiteral("Profile"));
    QAction *histogramAction = findAction(window, QStringLiteral("Histogram"));
    QVERIFY(plotAction);
    QVERIFY(axisAction);
    QVERIFY(profileAction);
    QVERIFY(histogramAction);

    // 旧的平级菜单项已经收进 Plot/Axis 对话框
    QVERIFY(!findAction(window, QStringLiteral("Show Image Axes")));
    QVERIFY(!findAction(window, QStringLiteral("Fill Window")));
    QVERIFY(!findAction(window, QStringLiteral("Scale...")));
    QVERIFY(!findAction(window, QStringLiteral("Display Style...")));

    // ImageView 的右键菜单平铺 View 下的动作，但不放 Profile，也没有 View 子菜单
    auto *imagePlot = imageView->findChild<QCustomPlot *>();
    QVERIFY(imagePlot);
    QContextMenuEvent imageEvent(QContextMenuEvent::Mouse, imagePlot->rect().center(),
                                 imagePlot->mapToGlobal(imagePlot->rect().center()));
    QCoreApplication::sendEvent(imagePlot, &imageEvent);
    QCoreApplication::processEvents();

    QMenu *imageMenu = imageView->findChild<QMenu *>(QStringLiteral("imageContextMenu"));
    QVERIFY2(imageMenu, "ImageView 右键没有弹出菜单");
    QVERIFY2(!imageMenu->findChild<QMenu *>(QStringLiteral("viewMenu")),
             "右键菜单里不应再嵌套 View 子菜单");
    QVERIFY(imageMenu->actions().contains(plotAction));
    QVERIFY(imageMenu->actions().contains(axisAction));
    QVERIFY(imageMenu->actions().contains(histogramAction));
    QVERIFY2(!imageMenu->actions().contains(profileAction),
             "Profile 不应平铺进右键菜单");
    QVERIFY2(imageMenu->findChild<QMenu *>(QStringLiteral("themeMenu")),
             "右键菜单缺少 Theme 子菜单");
    QVERIFY2(hasSeparatorBetween(imageMenu, axisAction, histogramAction),
             "Plot/Axis 与 Histogram 之间应有分隔线");
    for (QMenu *menu : window.findChildren<QMenu *>()) {
        menu->close();
    }
    QCoreApplication::processEvents();

    // 打开垂直合并切到光谱视图，再右键光谱图
    QAction *vbinAction = findAction(window, QStringLiteral("Software Vertical Binning"));
    QVERIFY(vbinAction);
    vbinAction->setChecked(true);
    QCoreApplication::processEvents();
    QCoreApplication::processEvents();
    QVERIFY(spectrumView->hasData());
    QVERIFY2(histogramAction->isEnabled(), "光谱视图下直方图也应当可用");

    auto *spectrumPlot = spectrumView->findChild<QCustomPlot *>();
    QVERIFY(spectrumPlot);
    QContextMenuEvent spectrumEvent(QContextMenuEvent::Mouse, spectrumPlot->rect().center(),
                                    spectrumPlot->mapToGlobal(spectrumPlot->rect().center()));
    QCoreApplication::sendEvent(spectrumPlot, &spectrumEvent);
    QCoreApplication::processEvents();

    QMenu *spectrumMenu = spectrumView->findChild<QMenu *>(
        QStringLiteral("lineViewContextMenu"));
    QVERIFY2(spectrumMenu, "SpectrumView 右键没有弹出菜单");
    QVERIFY2(!spectrumMenu->findChild<QMenu *>(QStringLiteral("viewMenu")),
             "右键菜单里不应再嵌套 View 子菜单");
    QVERIFY(spectrumMenu->actions().contains(plotAction));
    QVERIFY(spectrumMenu->actions().contains(axisAction));
    QVERIFY(spectrumMenu->actions().contains(histogramAction));
    QVERIFY2(!spectrumMenu->actions().contains(profileAction),
             "Profile 不应平铺进右键菜单");
    QVERIFY(spectrumMenu->findChild<QMenu *>(QStringLiteral("themeMenu")));
    QVERIFY2(hasSeparatorBetween(spectrumMenu, axisAction, histogramAction),
             "Plot/Axis 与 Histogram 之间应有分隔线");

    auto *reset = spectrumView->findChild<QAction *>(
        QStringLiteral("lineContextActionResetZoom"));
    QVERIFY2(reset, "SpectrumView 右键菜单缺少 Reset zoom");
    QVERIFY(reset->isEnabled());
}

void TestDespikePipeline::test_histogram_works_in_spectrum_view()
{
    MainWindow window;
    window.resize(1130, 870);
    window.show();
    QCoreApplication::processEvents();
    QTest::qWait(50);

    // 1D 相机：图像本身就是 1 行，显示直接切到 spectrumView
    QImage oneRow(kWidth, 1, QImage::Format_Grayscale16);
    ushort *line = reinterpret_cast<ushort *>(oneRow.scanLine(0));
    for (int x = 0; x < kWidth; ++x) {
        line[x] = static_cast<ushort>(x < kWidth / 2 ? 100 : 1000);
    }

    deliverFrame(window, oneRow);
    QTest::qWait(50);

    auto *spectrumView = window.findChild<LineViewWidget *>();
    QVERIFY(spectrumView);
    QVERIFY(spectrumView->hasData());

    QAction *histogramAction = findAction(window, QStringLiteral("Histogram"));
    QVERIFY(histogramAction);
    QVERIFY2(histogramAction->isEnabled(), "1D 图像进入 spectrumView 后直方图应当可用");
    histogramAction->trigger();
    QCoreApplication::processEvents();

    auto *histogram = window.findChild<HistogramWindow *>();
    QVERIFY(histogram);
    QCOMPARE(histogram->maxValue(), 65535);
    QCOMPARE(histogram->totalPixelCount(), kWidth);

    histogram->setValuesPerBin(1);
    QCOMPARE(histogram->binCount(), 65536);
    QCOMPARE(histogram->binCounts().at(100), kWidth / 2);
    QCOMPARE(histogram->binCounts().at(1000), kWidth / 2);

    // 光谱视图下直方图开着时，新帧也要跟着刷新
    QImage nextRow(kWidth, 1, QImage::Format_Grayscale16);
    ushort *nextLine = reinterpret_cast<ushort *>(nextRow.scanLine(0));
    for (int x = 0; x < kWidth; ++x) {
        nextLine[x] = static_cast<ushort>(2000);
    }
    deliverFrame(window, nextRow);
    QTest::qWait(50);
    QCOMPARE(histogram->totalPixelCount(), kWidth);
    QCOMPARE(histogram->binCounts().at(100), 0);
    QCOMPARE(histogram->binCounts().at(2000), kWidth);
}

void TestDespikePipeline::test_axis_dialog_applies_axis_settings()
{
    MainWindow window;
    window.resize(1130, 870);
    window.show();
    QCoreApplication::processEvents();
    QTest::qWait(50);

    deliverFrame(window, frameWithSpikes());
    QTest::qWait(50);

    auto *imageView = window.findChild<ImageViewWidget *>();
    auto *spectrumView = window.findChild<LineViewWidget *>();
    QVERIFY(imageView);
    QVERIFY(spectrumView);

    QAction *vbinAction = findAction(window, QStringLiteral("Software Vertical Binning"));
    QVERIFY(vbinAction);
    vbinAction->setChecked(true);
    QCoreApplication::processEvents();
    QCoreApplication::processEvents();
    QVERIFY(spectrumView->hasData());

    QAction *axisAction = findAction(window, QStringLiteral("Axis..."));
    QVERIFY(axisAction);
    axisAction->trigger();
    QCoreApplication::processEvents();

    auto *dialog = window.findChild<AxisDialog *>();
    QVERIFY(dialog);
    auto *showAxes = dialog->findChild<QCheckBox *>(
        QStringLiteral("showImageAxesCheck"));
    auto *xMode = dialog->findChild<QComboBox *>(
        QStringLiteral("spectrumXRangeModeCombo"));
    auto *xMin = dialog->findChild<QDoubleSpinBox *>(QStringLiteral("spectrumXMinSpin"));
    auto *xMax = dialog->findChild<QDoubleSpinBox *>(QStringLiteral("spectrumXMaxSpin"));
    auto *yMode = dialog->findChild<QComboBox *>(
        QStringLiteral("spectrumYRangeModeCombo"));
    auto *yMin = dialog->findChild<QDoubleSpinBox *>(QStringLiteral("spectrumYMinSpin"));
    auto *yMax = dialog->findChild<QDoubleSpinBox *>(QStringLiteral("spectrumYMaxSpin"));
    auto *yScale = dialog->findChild<QDoubleSpinBox *>(
        QStringLiteral("spectrumYScaleFactorSpin"));
    auto *apply = dialog->findChild<QPushButton *>(QStringLiteral("axisApplyButton"));
    QVERIFY(showAxes);
    QVERIFY(xMode);
    QVERIFY(xMin);
    QVERIFY(xMax);
    QVERIFY(yMode);
    QVERIFY(yMin);
    QVERIFY(yMax);
    QVERIFY(yScale);
    QVERIFY(apply);

    QVERIFY(!imageView->axesVisible());
    QCOMPARE(spectrumView->xAxisRangeMode(), LineViewWidget::AxisRangeMode::Auto);

    showAxes->setChecked(true);
    xMode->setCurrentIndex(xMode->findData(1));
    xMin->setValue(5.0);
    xMax->setValue(20.0);
    yMode->setCurrentIndex(yMode->findData(1));
    yMin->setValue(1000.0);
    yMax->setValue(2000.0);
    yScale->setValue(1000.0);

    QTest::mouseClick(apply, Qt::LeftButton);
    QCoreApplication::processEvents();

    QVERIFY2(imageView->axesVisible(), "Axis 对话框没有应用 Show Image Axes");
    QCOMPARE(spectrumView->xAxisRangeMode(), LineViewWidget::AxisRangeMode::Manual);
    QCOMPARE(spectrumView->currentXMin(), 5.0);
    QCOMPARE(spectrumView->currentXMax(), 20.0);
    QCOMPARE(spectrumView->yAxisRangeMode(), LineViewWidget::AxisRangeMode::Manual);
    QCOMPARE(spectrumView->currentYMin(), 1000.0);
    QCOMPARE(spectrumView->currentYMax(), 2000.0);
    QCOMPARE(spectrumView->yScaleFactor(), 1000.0);
    QCOMPARE(yScale->value(), 1000.0);
}

void TestDespikePipeline::test_plot_dialog_applies_plot_settings()
{
    MainWindow window;
    window.resize(1130, 870);
    window.show();
    QCoreApplication::processEvents();
    QTest::qWait(50);

    deliverFrame(window, frameWithSpikes());
    QTest::qWait(50);

    auto *imageView = window.findChild<ImageViewWidget *>();
    QVERIFY(imageView);

    QAction *plotAction = findAction(window, QStringLiteral("Plot..."));
    QVERIFY(plotAction);
    plotAction->trigger();
    QCoreApplication::processEvents();

    auto *dialog = window.findChild<PlotDialog *>();
    QVERIFY(dialog);
    auto *colorMap = dialog->findChild<QComboBox *>(
        QStringLiteral("plotImageColorMapCombo"));
    auto *fillWindow = dialog->findChild<QCheckBox *>(
        QStringLiteral("plotImageFillWindowCheck"));
    QVERIFY(colorMap);
    QVERIFY(fillWindow);

    colorMap->setCurrentIndex(colorMap->findData(1));
    QCOMPARE(imageView->colorMap(), ImageViewWidget::ColorMap::Hot);

    fillWindow->setChecked(true);
    QCOMPARE(imageView->fitMode(), ImageViewWidget::FitMode::FillWindow);
}

QTEST_MAIN(TestDespikePipeline)

#include "test_despike_pipeline.moc"
