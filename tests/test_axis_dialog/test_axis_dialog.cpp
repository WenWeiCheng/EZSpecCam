#include <QComboBox>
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
        const double x = row;
        table->setItem(row, 0, new QTableWidgetItem(QString::number(x)));
        table->setItem(row, 1, new QTableWidgetItem(
                                   QString::number(offset + 2.0 + 3.0 * x + 0.5 * x * x)));
    }
}

} // namespace

class TestAxisDialog : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase() { qRegisterMetaType<AxisCalibration>("AxisCalibration"); }
    void test_indexUnitNeedsNoPoints();
    void test_calibrationControlsHiddenForIndexUnit();
    void test_wavelengthApplyFitsPolynomial();
    void test_unitsKeepSeparatePointSets();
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
    QCOMPARE(combo->currentText(), QStringLiteral("Index"));

    QSignalSpy spy(&dialog, &AxisDialog::calibrationApplied);
    QTest::mouseClick(apply, Qt::LeftButton);
    QCOMPARE(spy.count(), 1);
    const AxisCalibration calibration =
        spy.takeFirst().at(0).value<AxisCalibration>();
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

    combo->setCurrentIndex(combo->findText(QStringLiteral("Index")));
    QVERIFY(group->isHidden());
    QVERIFY(degree->isHidden());
    QVERIFY(plot->isHidden());
}

void TestAxisDialog::test_wavelengthApplyFitsPolynomial()
{
    AxisDialog dialog;
    auto *combo = dialog.findChild<QComboBox *>(QStringLiteral("xAxisUnitCombo"));
    auto *table = dialog.findChild<QTableWidget *>(QStringLiteral("axisCalibrationTable"));
    auto *apply = dialog.findChild<QPushButton *>(QStringLiteral("axisApplyButton"));
    QVERIFY(combo);
    QVERIFY(table);
    QVERIFY(apply);

    combo->setCurrentIndex(combo->findText(QStringLiteral("Wavelength")));
    QVERIFY(table->isEnabled());
    fillQuadraticTable(table, 0.0);

    QSignalSpy spy(&dialog, &AxisDialog::calibrationApplied);
    QTest::mouseClick(apply, Qt::LeftButton);
    QCOMPARE(spy.count(), 1);
    const AxisCalibration calibration =
        spy.takeFirst().at(0).value<AxisCalibration>();
    QCOMPARE(calibration.unit(), AxisCalibration::Unit::Wavelength);
    QVERIFY(qAbs(calibration.mapIndex(10.0) - 82.0) < 1e-9);
}

void TestAxisDialog::test_unitsKeepSeparatePointSets()
{
    AxisDialog dialog;
    auto *combo = dialog.findChild<QComboBox *>(QStringLiteral("xAxisUnitCombo"));
    auto *table = dialog.findChild<QTableWidget *>(QStringLiteral("axisCalibrationTable"));
    auto *apply = dialog.findChild<QPushButton *>(QStringLiteral("axisApplyButton"));
    QVERIFY(combo);
    QVERIFY(table);
    QVERIFY(apply);

    combo->setCurrentIndex(combo->findText(QStringLiteral("Wavelength")));
    fillQuadraticTable(table, 0.0);
    QSignalSpy spy(&dialog, &AxisDialog::calibrationApplied);
    QTest::mouseClick(apply, Qt::LeftButton);
    QCOMPARE(spy.count(), 1);
    spy.clear();

    combo->setCurrentIndex(combo->findText(QStringLiteral("Wavenumber")));
    QCOMPARE(table->rowCount(), 0);
    fillQuadraticTable(table, 1000.0);
    QTest::mouseClick(apply, Qt::LeftButton);
    QCOMPARE(spy.count(), 1);
    const AxisCalibration wavenumber =
        spy.takeFirst().at(0).value<AxisCalibration>();
    QCOMPARE(wavenumber.unit(), AxisCalibration::Unit::Wavenumber);
    QVERIFY(qAbs(wavenumber.mapIndex(10.0) - 1082.0) < 1e-9);

    // 切回波长时，之前输入的波长标定点还在
    combo->setCurrentIndex(combo->findText(QStringLiteral("Wavelength")));
    QCOMPARE(table->rowCount(), 5);
    QCOMPARE(table->item(0, 1)->text().toDouble(), 2.0);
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
    fillQuadraticTable(table, 0.0);
    QCoreApplication::processEvents();

    QVERIFY(plot->hasScatterData());
    QCOMPARE(plot->scatterXData().size(), 5);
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
