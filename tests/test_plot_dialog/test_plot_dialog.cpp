#include <QCheckBox>
#include <QComboBox>
#include <QGroupBox>
#include <QSignalSpy>
#include <QTest>

#include "PlotDialog.h"

class TestPlotDialog : public QObject
{
    Q_OBJECT

private slots:
    void test_defaults_and_setters();
    void test_controls_emit_signals();
    void test_grouped_by_object();
    void test_removed_color_maps_are_gone();
};

void TestPlotDialog::test_defaults_and_setters()
{
    PlotDialog dialog;
    QCOMPARE(dialog.imageFillWindow(), false);
    QCOMPARE(dialog.isColorScaleVisible(), true);
    QCOMPARE(dialog.imageColorMap(), 0);
    QCOMPARE(dialog.imageIntensityScale(), 0);
    QCOMPARE(dialog.imageColorScaleMode(), 0);
    QCOMPARE(dialog.spectrumLineStyle(), 0);
    QCOMPARE(dialog.spectrumScaleType(), 0);

    dialog.setImageFillWindow(true);
    dialog.setColorScaleVisible(false);
    dialog.setImageColorMap(4);
    dialog.setImageIntensityScale(1);
    dialog.setImageColorScaleMode(2);
    dialog.setSpectrumLineStyle(2);
    dialog.setSpectrumScaleType(1);

    QCOMPARE(dialog.imageFillWindow(), true);
    QCOMPARE(dialog.isColorScaleVisible(), false);
    QCOMPARE(dialog.imageColorMap(), 4);
    QCOMPARE(dialog.imageIntensityScale(), 1);
    QCOMPARE(dialog.imageColorScaleMode(), 2);
    QCOMPARE(dialog.spectrumLineStyle(), 2);
    QCOMPARE(dialog.spectrumScaleType(), 1);
}

void TestPlotDialog::test_controls_emit_signals()
{
    PlotDialog dialog;

    auto *fill = dialog.findChild<QCheckBox *>(
        QStringLiteral("plotImageFillWindowCheck"));
    auto *colorScale = dialog.findChild<QCheckBox *>(
        QStringLiteral("plotColorScaleVisibleCheck"));
    auto *colorMap = dialog.findChild<QComboBox *>(
        QStringLiteral("plotImageColorMapCombo"));
    auto *intensityScale = dialog.findChild<QComboBox *>(
        QStringLiteral("plotImageIntensityScaleCombo"));
    auto *colorScaleMode = dialog.findChild<QComboBox *>(
        QStringLiteral("plotImageColorScaleModeCombo"));
    auto *lineStyle = dialog.findChild<QComboBox *>(
        QStringLiteral("plotSpectrumLineStyleCombo"));
    auto *spectrumScale = dialog.findChild<QComboBox *>(
        QStringLiteral("plotSpectrumScaleTypeCombo"));
    QVERIFY(fill);
    QVERIFY(colorScale);
    QVERIFY(colorMap);
    QVERIFY(intensityScale);
    QVERIFY(colorScaleMode);
    QVERIFY(lineStyle);
    QVERIFY(spectrumScale);

    QSignalSpy fillSpy(&dialog, &PlotDialog::imageFillWindowChanged);
    QSignalSpy colorScaleSpy(&dialog, &PlotDialog::colorScaleToggled);
    QSignalSpy mapSpy(&dialog, &PlotDialog::imageColorMapChanged);
    QSignalSpy intensitySpy(&dialog, &PlotDialog::imageIntensityScaleChanged);
    QSignalSpy colorModeSpy(&dialog, &PlotDialog::imageColorScaleModeChanged);
    QSignalSpy lineStyleSpy(&dialog, &PlotDialog::spectrumLineStyleChanged);
    QSignalSpy spectrumScaleSpy(&dialog, &PlotDialog::spectrumScaleTypeChanged);

    fill->setChecked(true);
    colorScale->setChecked(false);
    colorMap->setCurrentIndex(colorMap->findData(2));
    intensityScale->setCurrentIndex(intensityScale->findData(1));
    colorScaleMode->setCurrentIndex(colorScaleMode->findData(2));
    lineStyle->setCurrentIndex(lineStyle->findData(2));
    spectrumScale->setCurrentIndex(spectrumScale->findData(1));

    QCOMPARE(fillSpy.count(), 1);
    QCOMPARE(fillSpy.first().at(0).toBool(), true);
    QCOMPARE(colorScaleSpy.count(), 1);
    QCOMPARE(colorScaleSpy.first().at(0).toBool(), false);
    QCOMPARE(mapSpy.count(), 1);
    QCOMPARE(mapSpy.first().at(0).toInt(), 2);
    QCOMPARE(intensitySpy.count(), 1);
    QCOMPARE(intensitySpy.first().at(0).toInt(), 1);
    QCOMPARE(colorModeSpy.count(), 1);
    QCOMPARE(colorModeSpy.first().at(0).toInt(), 2);
    QCOMPARE(lineStyleSpy.count(), 1);
    QCOMPARE(lineStyleSpy.first().at(0).toInt(), 2);
    QCOMPARE(spectrumScaleSpy.count(), 1);
    QCOMPARE(spectrumScaleSpy.first().at(0).toInt(), 1);

    // 程序设置值不应反过来触发信号
    dialog.setImageFillWindow(false);
    dialog.setImageColorMap(0);
    QCOMPARE(fillSpy.count(), 1);
    QCOMPARE(mapSpy.count(), 1);
}

void TestPlotDialog::test_grouped_by_object()
{
    PlotDialog dialog;
    auto *imageGroup = dialog.findChild<QGroupBox *>(QStringLiteral("plotImageGroup"));
    auto *spectrumGroup = dialog.findChild<QGroupBox *>(
        QStringLiteral("plotSpectrumGroup"));
    QVERIFY(imageGroup);
    QVERIFY(spectrumGroup);
    QCOMPARE(imageGroup->title(), QStringLiteral("Image"));
    QCOMPARE(spectrumGroup->title(), QStringLiteral("Spectrum"));
}

void TestPlotDialog::test_removed_color_maps_are_gone()
{
    PlotDialog dialog;
    auto *colorMap = dialog.findChild<QComboBox *>(
        QStringLiteral("plotImageColorMapCombo"));
    QVERIFY(colorMap);

    QStringList names;
    for (int i = 0; i < colorMap->count(); ++i) {
        names.append(colorMap->itemText(i));
    }
    QCOMPARE(names, (QStringList{ "Grayscale", "Hot", "Cold", "Thermal", "Spectrum" }));
    for (const QString &removed :
         { QStringLiteral("Night"), QStringLiteral("Candy"), QStringLiteral("Geography"),
           QStringLiteral("Ion"), QStringLiteral("Polar"), QStringLiteral("Jet") }) {
        QCOMPARE(colorMap->findText(removed), -1);
    }
}

QTEST_MAIN(TestPlotDialog)
#include "test_plot_dialog.moc"
