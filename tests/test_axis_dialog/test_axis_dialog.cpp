#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QGroupBox>
#include <QLabel>
#include <QPushButton>
#include <QSignalSpy>
#include <QSpinBox>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QTest>

#include "AxisCalibration.h"
#include "AxisDialog.h"
#include "widgets/display/LineViewWidget.h"

namespace
{

void fillQuadraticTable(QTableWidget *table, double offset)
{
    table->setRowCount(5);
    for (int row = 0; row < 5; ++row)
    {
        // 表格第一列是 1-based Pixel，第二列是标定值；多项式按内部 0-based
        // 索引拟合，这样 Pixel=1 对应第一行（内部索引 0）
        const double x = row;
        table->setItem(row, 0, new QTableWidgetItem(QString::number(x + 1.0)));
        table->setItem(row, 1, new QTableWidgetItem(
                                   QString::number(offset + 2.0 + 3.0 * x + 0.5 * x * x)));
    }
}

} // namespace

class TestAxisDialog : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase()
    {
        qRegisterMetaType<AxisCalibration>("AxisCalibration");
        qRegisterMetaType<AxisDialog::Settings>("AxisDialog::Settings");
    }
    void test_indexUnitNeedsNoPoints();
    void test_calibrationControlsHiddenForIndexUnit();
    void test_wavelengthApplyFitsPolynomial();
    void test_unitsKeepSeparatePointSets();
    void test_point_table_shows_at_least_five_rows_by_default();
    void test_default_degree_is_five();
    void test_preview_curve_keeps_every_pixel_and_fit_point();
    void test_axisSettingsApply();
    void test_axisSettingsSetters();
    void test_previewDrawsPointsAndFittedCurve();
};

void TestAxisDialog::test_indexUnitNeedsNoPoints()
{
    AxisDialog dialog;
    auto *combo = dialog.findChild<QComboBox *>(QStringLiteral("xAxisUnitCombo"));
    auto *table = dialog.findChild<QTableWidget *>(QStringLiteral("axisCalibrationTable"));
    auto *apply = dialog.findChild<QPushButton *>(QStringLiteral("axisApplyButton"));
    QVERIFY(combo);
    QVERIFY(table);
    QVERIFY(apply);
    QCOMPARE(combo->currentText(), QStringLiteral("Pixel"));

    QSignalSpy spy(&dialog, &AxisDialog::settingsApplied);
    QTest::mouseClick(apply, Qt::LeftButton);
    QCOMPARE(spy.count(), 1);
    const AxisCalibration calibration =
        spy.takeFirst().at(0).value<AxisDialog::Settings>().calibration;
    QCOMPARE(calibration.unit(), AxisCalibration::Unit::Index);
    QCOMPARE(calibration.mapIndex(12.5), 12.5);
}

void TestAxisDialog::test_calibrationControlsHiddenForIndexUnit()
{
    AxisDialog dialog;
    auto *combo = dialog.findChild<QComboBox *>(QStringLiteral("xAxisUnitCombo"));
    auto *group = dialog.findChild<QGroupBox *>(QStringLiteral("axisCalibrationGroup"));
    auto *degree = dialog.findChild<QSpinBox *>(QStringLiteral("polynomialDegreeSpin"));
    auto *degreeLabel = dialog.findChild<QLabel *>(QStringLiteral("polynomialDegreeLabel"));
    auto *plot = dialog.findChild<LineViewWidget *>(
        QStringLiteral("axisCalibrationPreview"));
    QVERIFY(combo);
    QVERIFY(group);
    QVERIFY(degree);
    QVERIFY(degreeLabel);
    QVERIFY(plot);

    // Index 不需要标定：整个标定区域应当收起，而不是留一片灰色禁用控件
    QVERIFY(group->isHidden());
    QVERIFY(degree->isHidden());
    QVERIFY(degreeLabel->isHidden());
    QVERIFY(plot->isHidden());
    const int compactHeight = dialog.height();

    combo->setCurrentIndex(combo->findText(QStringLiteral("Wavelength")));
    QVERIFY(!group->isHidden());
    QVERIFY(!degree->isHidden());
    QVERIFY(!degreeLabel->isHidden());
    QVERIFY(!plot->isHidden());
    QVERIFY(dialog.height() > compactHeight);

    combo->setCurrentIndex(combo->findText(QStringLiteral("Pixel")));
    QVERIFY(group->isHidden());
    QVERIFY(degree->isHidden());
    QVERIFY(plot->isHidden());
}

void TestAxisDialog::test_wavelengthApplyFitsPolynomial()
{
    AxisDialog dialog;
    auto *combo = dialog.findChild<QComboBox *>(QStringLiteral("xAxisUnitCombo"));
    auto *table = dialog.findChild<QTableWidget *>(QStringLiteral("axisCalibrationTable"));
    auto *degree = dialog.findChild<QSpinBox *>(QStringLiteral("polynomialDegreeSpin"));
    auto *apply = dialog.findChild<QPushButton *>(QStringLiteral("axisApplyButton"));
    QVERIFY(combo);
    QVERIFY(table);
    QVERIFY(degree);
    QVERIFY(apply);

    combo->setCurrentIndex(combo->findText(QStringLiteral("Wavelength")));
    degree->setValue(2);
    QVERIFY(table->isEnabled());
    fillQuadraticTable(table, 0.0);

    QSignalSpy spy(&dialog, &AxisDialog::settingsApplied);
    QTest::mouseClick(apply, Qt::LeftButton);
    QCOMPARE(spy.count(), 1);
    const AxisCalibration calibration =
        spy.takeFirst().at(0).value<AxisDialog::Settings>().calibration;
    QCOMPARE(calibration.unit(), AxisCalibration::Unit::Wavelength);
    QVERIFY(qAbs(calibration.mapIndex(10.0) - 82.0) < 1e-9);
}

void TestAxisDialog::test_unitsKeepSeparatePointSets()
{
    AxisDialog dialog;
    auto *combo = dialog.findChild<QComboBox *>(QStringLiteral("xAxisUnitCombo"));
    auto *table = dialog.findChild<QTableWidget *>(QStringLiteral("axisCalibrationTable"));
    auto *degree = dialog.findChild<QSpinBox *>(QStringLiteral("polynomialDegreeSpin"));
    auto *apply = dialog.findChild<QPushButton *>(QStringLiteral("axisApplyButton"));
    QVERIFY(combo);
    QVERIFY(table);
    QVERIFY(degree);
    QVERIFY(apply);

    combo->setCurrentIndex(combo->findText(QStringLiteral("Wavelength")));
    degree->setValue(2);
    fillQuadraticTable(table, 0.0);
    QSignalSpy spy(&dialog, &AxisDialog::settingsApplied);
    QTest::mouseClick(apply, Qt::LeftButton);
    QCOMPARE(spy.count(), 1);
    spy.clear();

    combo->setCurrentIndex(combo->findText(QStringLiteral("Wavenumber")));
    QCOMPARE(table->rowCount(), 0);
    degree->setValue(2);
    fillQuadraticTable(table, 1000.0);
    QTest::mouseClick(apply, Qt::LeftButton);
    QCOMPARE(spy.count(), 1);
    const AxisCalibration wavenumber =
        spy.takeFirst().at(0).value<AxisDialog::Settings>().calibration;
    QCOMPARE(wavenumber.unit(), AxisCalibration::Unit::Wavenumber);
    QVERIFY(qAbs(wavenumber.mapIndex(10.0) - 1082.0) < 1e-9);

    // 切回波长时，之前输入的波长标定点还在
    combo->setCurrentIndex(combo->findText(QStringLiteral("Wavelength")));
    QCOMPARE(table->rowCount(), 5);
    QCOMPARE(table->item(0, 1)->text().toDouble(), 2.0);
}

void TestAxisDialog::test_point_table_shows_at_least_five_rows_by_default()
{
    AxisDialog dialog;
    auto *combo = dialog.findChild<QComboBox *>(QStringLiteral("xAxisUnitCombo"));
    auto *table = dialog.findChild<QTableWidget *>(QStringLiteral("axisCalibrationTable"));
    QVERIFY(combo);
    QVERIFY(table);

    combo->setCurrentIndex(combo->findText(QStringLiteral("Wavelength")));
    dialog.show();
    QCoreApplication::processEvents();

    const int rowHeight = table->verticalHeader()->defaultSectionSize();
    QVERIFY2(table->viewport()->height() >= 5 * rowHeight,
             qPrintable(QStringLiteral("viewport height %1 < 5 rows x %2")
                            .arg(table->viewport()->height())
                            .arg(rowHeight)));
}

void TestAxisDialog::test_default_degree_is_five()
{
    AxisDialog dialog;
    auto *combo = dialog.findChild<QComboBox *>(QStringLiteral("xAxisUnitCombo"));
    auto *degree = dialog.findChild<QSpinBox *>(QStringLiteral("polynomialDegreeSpin"));
    QVERIFY(combo);
    QVERIFY(degree);

    QCOMPARE(degree->value(), 5);
    combo->setCurrentIndex(combo->findText(QStringLiteral("Wavelength")));
    QCOMPARE(degree->value(), 5);
}

void TestAxisDialog::test_preview_curve_keeps_every_pixel_and_fit_point()
{
    AxisDialog dialog;
    auto *combo = dialog.findChild<QComboBox *>(QStringLiteral("xAxisUnitCombo"));
    auto *table = dialog.findChild<QTableWidget *>(QStringLiteral("axisCalibrationTable"));
    auto *plot = dialog.findChild<LineViewWidget *>(
        QStringLiteral("axisCalibrationPreview"));
    QVERIFY(combo);
    QVERIFY(table);
    QVERIFY(plot);

    combo->setCurrentIndex(combo->findText(QStringLiteral("Wavelength")));
    table->setRowCount(6);
    for (int row = 0; row < 6; ++row)
    {
        const double index = row * 200.0;
        table->setItem(row, 0, new QTableWidgetItem(QString::number(index + 1.0)));
        table->setItem(row, 1, new QTableWidgetItem(QString::number(1000.0 + 0.5 * index)));
    }
    QCoreApplication::processEvents();

    const QVector<double> curveX = plot->xData();
    QCOMPARE(curveX.size(), 1001);
    QCOMPARE(curveX.first(), 1.0);
    QCOMPARE(curveX.last(), 1001.0);
    for (double x : plot->scatterXData())
    {
        QVERIFY2(curveX.contains(x),
                 qPrintable(QStringLiteral("拟合点 Pixel %1 不在拟合曲线上").arg(x)));
    }
}

void TestAxisDialog::test_axisSettingsApply()
{
    AxisDialog dialog;
    auto *showAxes = dialog.findChild<QCheckBox *>(QStringLiteral("showImageAxesCheck"));
    auto *xMode = dialog.findChild<QComboBox *>(
        QStringLiteral("spectrumXRangeModeCombo"));
    auto *xMin = dialog.findChild<QDoubleSpinBox *>(QStringLiteral("spectrumXMinSpin"));
    auto *xMax = dialog.findChild<QDoubleSpinBox *>(QStringLiteral("spectrumXMaxSpin"));
    auto *yMode = dialog.findChild<QComboBox *>(
        QStringLiteral("spectrumYRangeModeCombo"));
    auto *yMin = dialog.findChild<QDoubleSpinBox *>(QStringLiteral("spectrumYMinSpin"));
    auto *yMax = dialog.findChild<QDoubleSpinBox *>(QStringLiteral("spectrumYMaxSpin"));
    auto *yScale = dialog.findChild<QDoubleSpinBox *>(
        QStringLiteral("spectrumYScaleFactorSpin"));
    auto *apply = dialog.findChild<QPushButton *>(QStringLiteral("axisApplyButton"));
    QVERIFY(showAxes);
    QVERIFY(xMode);
    QVERIFY(xMin);
    QVERIFY(xMax);
    QVERIFY(yMode);
    QVERIFY(yMin);
    QVERIFY(yMax);
    QVERIFY(yScale);
    QVERIFY(apply);

    QCOMPARE(yScale->value(), 1.0);
    QCOMPARE(yScale->minimum(), 1.0);
    QVERIFY(yScale->toolTip().contains(QStringLiteral("Only shrinks")));

    // Auto 时手动范围控件禁用
    QVERIFY(!xMin->isEnabled());
    QVERIFY(!xMax->isEnabled());
    QVERIFY(!yMin->isEnabled());
    QVERIFY(!yMax->isEnabled());

    showAxes->setChecked(true);
    xMode->setCurrentIndex(xMode->findData(1));
    yMode->setCurrentIndex(yMode->findData(1));
    QVERIFY(xMin->isEnabled());
    QVERIFY(yMin->isEnabled());
    xMin->setValue(10.0);
    xMax->setValue(50.0);
    yMin->setValue(1.5);
    yMax->setValue(6.5);
    yScale->setValue(10000.0);

    QSignalSpy spy(&dialog, &AxisDialog::settingsApplied);
    QTest::mouseClick(apply, Qt::LeftButton);
    QCOMPARE(spy.count(), 1);
    const AxisDialog::Settings settings =
        spy.takeFirst().at(0).value<AxisDialog::Settings>();
    QVERIFY(settings.showImageAxes);
    QCOMPARE(settings.calibration.unit(), AxisCalibration::Unit::Index);
    QCOMPARE(settings.spectrumXRangeMode, 1);
    QCOMPARE(settings.spectrumXMin, 10.0);
    QCOMPARE(settings.spectrumXMax, 50.0);
    QCOMPARE(settings.spectrumYRangeMode, 1);
    QCOMPARE(settings.spectrumYMin, 1.5);
    QCOMPARE(settings.spectrumYMax, 6.5);
    QCOMPARE(settings.spectrumYScaleFactor, 10000.0);

    xMode->setCurrentIndex(xMode->findData(0));
    QVERIFY(!xMin->isEnabled());
    QVERIFY(!xMax->isEnabled());
}

void TestAxisDialog::test_axisSettingsSetters()
{
    AxisDialog dialog;
    dialog.setImageAxesVisible(true);
    QVERIFY(dialog.imageAxesVisible());

    dialog.setSpectrumXRangeMode(1);
    QCOMPARE(dialog.spectrumXRangeMode(), 1);
    dialog.setSpectrumManualXRange(-5.5, 20.25);
    QCOMPARE(dialog.spectrumXMin(), -5.5);
    QCOMPARE(dialog.spectrumXMax(), 20.25);

    dialog.setSpectrumYRangeMode(1);
    QCOMPARE(dialog.spectrumYRangeMode(), 1);
    dialog.setSpectrumManualYRange(0.5, 1234.75);
    QCOMPARE(dialog.spectrumYMin(), 0.5);
    QCOMPARE(dialog.spectrumYMax(), 1234.75);

    dialog.setSpectrumYScaleFactor(100.0);
    QCOMPARE(dialog.spectrumYScaleFactor(), 100.0);
    // 只缩小：控件本身也把下限定在 1
    dialog.setSpectrumYScaleFactor(0.5);
    QCOMPARE(dialog.spectrumYScaleFactor(), 1.0);

    auto *xMin = dialog.findChild<QDoubleSpinBox *>(QStringLiteral("spectrumXMinSpin"));
    QVERIFY(xMin);
    QVERIFY(xMin->isEnabled());
}

void TestAxisDialog::test_previewDrawsPointsAndFittedCurve()
{
    AxisDialog dialog;
    auto *combo = dialog.findChild<QComboBox *>(QStringLiteral("xAxisUnitCombo"));
    auto *table = dialog.findChild<QTableWidget *>(QStringLiteral("axisCalibrationTable"));
    auto *plot = dialog.findChild<LineViewWidget *>(
        QStringLiteral("axisCalibrationPreview"));
    auto *hint = dialog.findChild<QLabel *>(QStringLiteral("axisHintLabel"));
    auto *degree = dialog.findChild<QSpinBox *>(QStringLiteral("polynomialDegreeSpin"));
    QVERIFY(combo);
    QVERIFY(table);
    QVERIFY(plot);
    QVERIFY(hint);
    QVERIFY(degree);

    combo->setCurrentIndex(combo->findText(QStringLiteral("Wavelength")));
    degree->setValue(2);
    fillQuadraticTable(table, 0.0);
    QCoreApplication::processEvents();

    // 表格和预览里的 Pixel 都从 1 开始
    QCOMPARE(table->item(0, 0)->text().toDouble(), 1.0);
    QVERIFY(plot->hasScatterData());
    QCOMPARE(plot->scatterXData().size(), 5);
    QCOMPARE(plot->scatterXData().first(), 1.0);
    QCOMPARE(plot->xData().first(), 1.0);
    QVERIFY(plot->xData().size() > 100);
    QVERIFY(hint->text().contains(QStringLiteral("RMS residual")));
    QVERIFY(hint->text().contains(QStringLiteral("Degree 2")));

    degree->setValue(4);
    QCoreApplication::processEvents();
    QVERIFY(hint->text().contains(QStringLiteral("Degree 4")));
    QCOMPARE(plot->xData().size(), 201);
}

QTEST_MAIN(TestAxisDialog)
#include "test_axis_dialog.moc"
