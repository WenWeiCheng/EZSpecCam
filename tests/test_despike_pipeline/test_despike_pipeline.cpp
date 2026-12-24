// 去尖峰管线的集成测试。
//
// 去尖峰不再是显示层的小把戏：它在 MainWindow 里、verticalBinning 之前执行，
// 所以谱线看到的必须是去尖峰之后的二维图；行范围与 vbin 共用；关掉开关后要能
// 从校正后的原图恢复。这些行为只有把真实的 MainWindow 跑起来才看得到。
#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QContextMenuEvent>
#include <QMenu>
#include <QDateTime>
#include <QFile>
#include <QImage>
#include <QJsonDocument>
#include <QJsonObject>
#include <QObject>
#include <QPushButton>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>

#include "CameraTypes.h"
#include "widgets/MainWindow.h"
#include "widgets/display/ImageViewWidget.h"
#include "widgets/display/LineViewWidget.h"
#include "widgets/dialogs/AxisDialog.h"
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

    // 通过 Axis 对话框把 X 轴切到波长，5 个点落在 λ(i) = 2 + 3i + 0.5i² 上
    auto *axisDialog = window.findChild<AxisDialog *>();
    QVERIFY(axisDialog);
    auto *unitCombo = axisDialog->findChild<QComboBox *>(
        QStringLiteral("xAxisUnitCombo"));
    auto *table = axisDialog->findChild<QTableWidget *>(
        QStringLiteral("axisCalibrationTable"));
    auto *apply = axisDialog->findChild<QPushButton *>(
        QStringLiteral("axisApplyButton"));
    QVERIFY(unitCombo);
    QVERIFY(table);
    QVERIFY(apply);
    unitCombo->setCurrentIndex(unitCombo->findText(QStringLiteral("Wavelength")));
    table->setRowCount(5);
    for (int row = 0; row < 5; ++row)
    {
        const double x = row;
        table->setItem(row, 0, new QTableWidgetItem(QString::number(x)));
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

    QAction *showAxes = findAction(window, QStringLiteral("Show Image Axes"));
    QAction *scale = findAction(window, QStringLiteral("Scale..."));
    QAction *axis = findAction(window, QStringLiteral("Axis..."));
    QAction *fillWindow = findAction(window, QStringLiteral("Fill Window"));
    QVERIFY(showAxes);
    QVERIFY(scale);
    QVERIFY(axis);
    QVERIFY(fillWindow);

    // 图像视图的右键菜单里应有与主菜单一致的 View 子菜单
    auto *imagePlot = imageView->findChild<QCustomPlot *>();
    QVERIFY(imagePlot);
    QContextMenuEvent imageEvent(QContextMenuEvent::Mouse, imagePlot->rect().center(),
                                 imagePlot->mapToGlobal(imagePlot->rect().center()));
    QCoreApplication::sendEvent(imagePlot, &imageEvent);
    QCoreApplication::processEvents();

    QMenu *imageMenu = imageView->findChild<QMenu *>(QStringLiteral("imageContextMenu"));
    QVERIFY2(imageMenu, "ImageView 右键没有弹出菜单");
    QMenu *imageViewMenu = imageMenu->findChild<QMenu *>(QStringLiteral("viewMenu"));
    QVERIFY2(imageViewMenu, "ImageView 右键菜单缺少 View 子菜单");
    QMenu *imageAxisMenu = imageViewMenu->findChild<QMenu *>(QStringLiteral("axisMenu"));
    QMenu *imagePlotMenu = imageViewMenu->findChild<QMenu *>(QStringLiteral("plotMenu"));
    QVERIFY2(imageAxisMenu, "View 子菜单缺少 Axis");
    QVERIFY2(imagePlotMenu, "View 子菜单缺少 Plot");
    QVERIFY(imageAxisMenu->actions().contains(showAxes));
    QVERIFY(imageAxisMenu->actions().contains(scale));
    QVERIFY(imageAxisMenu->actions().contains(axis));
    QVERIFY(imagePlotMenu->actions().contains(fillWindow));
    QVERIFY(!imageViewMenu->actions().contains(showAxes));
    QVERIFY(!imageViewMenu->actions().contains(scale));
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

    auto *spectrumPlot = spectrumView->findChild<QCustomPlot *>();
    QVERIFY(spectrumPlot);
    QContextMenuEvent spectrumEvent(QContextMenuEvent::Mouse, spectrumPlot->rect().center(),
                                    spectrumPlot->mapToGlobal(spectrumPlot->rect().center()));
    QCoreApplication::sendEvent(spectrumPlot, &spectrumEvent);
    QCoreApplication::processEvents();

    QMenu *spectrumMenu = spectrumView->findChild<QMenu *>(
        QStringLiteral("lineViewContextMenu"));
    QVERIFY2(spectrumMenu, "SpectrumView 右键没有弹出菜单");
    QMenu *spectrumViewMenu = spectrumMenu->findChild<QMenu *>(QStringLiteral("viewMenu"));
    QVERIFY2(spectrumViewMenu, "SpectrumView 右键菜单缺少 View 子菜单");
    QMenu *spectrumPlotMenu = spectrumViewMenu->findChild<QMenu *>(QStringLiteral("plotMenu"));
    QVERIFY2(spectrumPlotMenu, "View 子菜单缺少 Plot");
    QVERIFY(spectrumPlotMenu->actions().contains(fillWindow));
    auto *reset = spectrumView->findChild<QAction *>(
        QStringLiteral("lineContextActionResetZoom"));
    QVERIFY2(reset, "SpectrumView 右键菜单缺少 Reset zoom");
    QVERIFY(reset->isEnabled());
}

QTEST_MAIN(TestDespikePipeline)

#include "test_despike_pipeline.moc"
