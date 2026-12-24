#include "test_gui_services.h"

#include <QDateTime>
#include <QFile>
#include <QImage>
#include <QTemporaryDir>
#include <QTextStream>

#include "AxisCalibration.h"
#include "FileNaming.h"
#include "HistogramBinner.h"
#include "HistoryCsvExporter.h"
#include "ImageStatistics.h"
#include "SpectrumCsvExporter.h"

namespace
{

QImage makeGrayscale8(const QVector<int> &values, int width)
{
    const int height = values.size() / width;
    QImage image(width, height, QImage::Format_Grayscale8);
    for (int y = 0; y < height; ++y) {
        uchar *line = image.scanLine(y);
        for (int x = 0; x < width; ++x) {
            line[x] = static_cast<uchar>(values.at(y * width + x));
        }
    }
    return image;
}

} // namespace

void TestGuiServices::test_imageStatisticsFromGrayscale8()
{
    const QImage image = makeGrayscale8({0, 1, 2, 3}, 2);
    const ImageStatistics stats = ImageStatistics::computeImage(image);

    QCOMPARE(stats.minimum, 0.0);
    QCOMPARE(stats.maximum, 3.0);
    QCOMPARE(stats.average, 1.5);
    QCOMPARE(stats.pixelCount, quint64(4));
    QCOMPARE(stats.dataType, QStringLiteral("8-bit"));
    QVERIFY(qAbs(stats.stdDeviation - 1.118033988749895) < 1e-12);
}

void TestGuiServices::test_imageStatisticsFromSpectrum()
{
    const ImageStatistics stats = ImageStatistics::computeSpectrum({-1.0, 1.0});

    QCOMPARE(stats.minimum, -1.0);
    QCOMPARE(stats.maximum, 1.0);
    QCOMPARE(stats.average, 0.0);
    QCOMPARE(stats.pixelCount, quint64(2));
    QCOMPARE(stats.stdDeviation, 1.0);
    QCOMPARE(stats.dataType, QStringLiteral("Spectrum"));
}

void TestGuiServices::test_histogramBinningAndOverexposure()
{
    const QImage image = makeGrayscale8({0, 0, 10, 255}, 4);

    QCOMPARE(HistogramBinner::maxValueForImage(image), 255);

    const HistogramResult fine = HistogramBinner::compute(image, 255, 1, 10);
    QCOMPARE(fine.totalPixels, 4);
    QCOMPARE(fine.overexposedCount, 2); // 10 and 255
    QCOMPARE(fine.binCounts.size(), 256);
    QCOMPARE(fine.binCenters.size(), 256);
    QCOMPARE(fine.binCounts.at(0), 2);
    QCOMPARE(fine.binCounts.at(10), 1);
    QCOMPARE(fine.binCounts.at(255), 1);
    QCOMPARE(fine.binCenters.at(0), 0.5);

    const HistogramResult coarse = HistogramBinner::compute(image, 255, 256, 10);
    QCOMPARE(coarse.binCounts.size(), 1);
    QCOMPARE(coarse.binCounts.at(0), 4);
    QCOMPARE(coarse.overexposedCount, 2);
    QCOMPARE(coarse.binCenters.at(0), 128.0);
}

void TestGuiServices::test_historyCsvExport()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    const QVector<ParameterSample> samples{
        {1000, 1.25},
        {2000, -19.75},
    };

    const QString path = dir.filePath(QStringLiteral("history.csv"));
    QString error;
    QVERIFY2(HistoryCsvExporter::write(path, samples, 1000, &error), qPrintable(error));

    QFile file(path);
    QVERIFY(file.open(QIODevice::ReadOnly | QIODevice::Text));
    const QStringList lines = QString::fromUtf8(file.readAll()).split(QLatin1Char('\n'),
                                                                     Qt::SkipEmptyParts);
    QCOMPARE(lines.size(), 3);
    QCOMPARE(lines.at(0), QStringLiteral("elapsed_s,timestamp,value"));
    QVERIFY(lines.at(1).startsWith(QStringLiteral("0.0,")));
    QVERIFY(lines.at(1).endsWith(QStringLiteral(",1.25")));
    QVERIFY(lines.at(2).startsWith(QStringLiteral("1.0,")));
    QVERIFY(lines.at(2).endsWith(QStringLiteral(",-19.75")));

    error.clear();
    QVERIFY(!HistoryCsvExporter::write(dir.filePath(QStringLiteral("empty.csv")),
                                       {}, 0, &error));
    QVERIFY(!error.isEmpty());
}

void TestGuiServices::test_fileNaming()
{
    const QDateTime timestamp(QDate(2026, 1, 2), QTime(3, 4, 5, 678), Qt::UTC);

    QCOMPARE(FileNaming::frameFileName(QStringLiteral("pre"), QStringLiteral("suf"),
                                       QStringLiteral("TIFF"), timestamp),
             QStringLiteral("pre_img_20260102_030405_678_suf.tiff"));
    QCOMPARE(FileNaming::frameFileName(QString(), QString(), QStringLiteral("CSV"), timestamp),
             QStringLiteral("img_20260102_030405_678.csv"));
    QCOMPARE(FileNaming::spectrumFileName(QStringLiteral("pre"), QStringLiteral("suf"), timestamp),
             QStringLiteral("pre_spectrum_20260102_030405_678_suf.csv"));
    QCOMPARE(FileNaming::spectrumFileName(QString(), QString(), timestamp),
             QStringLiteral("spectrum_20260102_030405_678.csv"));

    QCOMPARE(FileNaming::referenceStem(Calibration::ReferenceKind::LongDark),
             QStringLiteral("long_dark"));

    Calibration::ReferenceFrame reference;
    reference.exposure = 1.5;
    reference.frameCount = 3;
    QCOMPARE(FileNaming::referenceFileName(QStringLiteral("dark"), reference, timestamp),
             QStringLiteral("dark_1p5s_avg3_20260102_030405"));
}

void TestGuiServices::test_axisCalibrationFit()
{
    QVector<AxisCalibration::Point> points;
    for (int i = 0; i < 5; ++i)
    {
        // y = 2 + 3x + 0.5x^2，便于手算校验
        points.append(AxisCalibration::Point{
            static_cast<double>(i), 2.0 + 3.0 * i + 0.5 * i * i});
    }

    AxisCalibration calibration;
    QString error;
    QVERIFY2(calibration.fit(AxisCalibration::Unit::Wavelength, points, 2, &error),
             qPrintable(error));
    QCOMPARE(calibration.unit(), AxisCalibration::Unit::Wavelength);
    QCOMPARE(calibration.degree(), 2);
    QVERIFY(calibration.isValid());
    QVERIFY(qAbs(calibration.mapIndex(10.0) - (2.0 + 30.0 + 50.0)) < 1e-9);
    QVERIFY(qAbs(calibration.mapIndex(2.5) - (2.0 + 7.5 + 3.125)) < 1e-9);

    // 至少 5 个点，无论拟合次数
    QVector<AxisCalibration::Point> tooFew = points.mid(0, 4);
    error.clear();
    QVERIFY(!calibration.fit(AxisCalibration::Unit::Wavelength, tooFew, 2, &error));
    QVERIFY(error.contains(QStringLiteral("5")));
    // 失败不能破坏上一份可用标定
    QVERIFY(qAbs(calibration.mapIndex(10.0) - 82.0) < 1e-9);

    // 次数必须小于点数
    error.clear();
    QVERIFY(!calibration.fit(AxisCalibration::Unit::Wavelength, points, 5, &error));
    QVERIFY(!error.isEmpty());

    // 四次多项式通过 5 个点应精确复现
    QVector<AxisCalibration::Point> quartic;
    for (int i = 0; i < 5; ++i)
    {
        const double x = static_cast<double>(i);
        quartic.append(AxisCalibration::Point{
            x, 1.0 + 2.0 * x + 0.5 * x * x - 0.1 * x * x * x + 0.02 * x * x * x * x});
    }
    QVERIFY2(calibration.fit(AxisCalibration::Unit::Wavenumber, quartic, 4, &error),
             qPrintable(error));
    const double x = 7.0;
    const double expected = 1.0 + 2.0 * x + 0.5 * x * x - 0.1 * x * x * x
                            + 0.02 * x * x * x * x;
    QVERIFY(qAbs(calibration.mapIndex(x) - expected) < 1e-7);

    // Index 不需要标定点，原样返回索引
    QCOMPARE(AxisCalibration::unitName(AxisCalibration::Unit::Index),
             QStringLiteral("Pixel"));
    QCOMPARE(AxisCalibration::axisLabel(AxisCalibration::Unit::Index),
             QStringLiteral("Pixel"));
    QVERIFY(calibration.fit(AxisCalibration::Unit::Index, {}, 0, &error));
    QCOMPARE(calibration.unit(), AxisCalibration::Unit::Index);
    QCOMPARE(calibration.mapIndex(123.5), 123.5);
}

void TestGuiServices::test_axisCalibrationCsv()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    const QVector<AxisCalibration::Point> points{
        {0.0, 400.125},
        {1.0, 405.5},
        {2.0, 411.0},
        {3.0, 416.25},
        {4.0, 421.75},
    };
    const QString path = dir.filePath(QStringLiteral("axis.csv"));
    QString error;
    QVERIFY2(AxisCalibrationCsv::save(path, points, AxisCalibration::Unit::Wavelength, &error),
             qPrintable(error));

    QFile exported(path);
    QVERIFY(exported.open(QIODevice::ReadOnly | QIODevice::Text));
    const QString header = QString::fromUtf8(exported.readLine()).trimmed();
    QCOMPARE(header, QStringLiteral("Pixel,Wavelength"));
    const QList<QByteArray> exportedRows = exported.readAll().split('\n');
    QVERIFY(!exportedRows.isEmpty());
    QCOMPARE(exportedRows.first(), QByteArray("1,400.125"));

    QVector<AxisCalibration::Point> loaded;
    QVERIFY2(AxisCalibrationCsv::load(path, &loaded, &error), qPrintable(error));
    QCOMPARE(loaded.size(), points.size());
    for (int i = 0; i < points.size(); ++i)
    {
        QVERIFY(qAbs(loaded.at(i).index - points.at(i).index) < 1e-12);
        QVERIFY(qAbs(loaded.at(i).value - points.at(i).value) < 1e-12);
    }

    const QString commented = dir.filePath(QStringLiteral("comments.csv"));
    QFile comments(commented);
    QVERIFY(comments.open(QIODevice::WriteOnly | QIODevice::Text));
    comments.write("# pixel, wavenumber\n\nPixel,Wavenumber\n1,1000\n2, 900.5\n");
    comments.close();
    QVector<AxisCalibration::Point> parsed;
    QVERIFY2(AxisCalibrationCsv::load(commented, &parsed, &error), qPrintable(error));
    QCOMPARE(parsed.size(), 2);
    QCOMPARE(parsed.at(1).value, 900.5);
    // CSV 的 Pixel 是 1-based，读进来后转成内部 0-based 索引
    QCOMPARE(parsed.at(0).index, 0.0);
    QCOMPARE(parsed.at(1).index, 1.0);

    const QString malformed = dir.filePath(QStringLiteral("bad.csv"));
    QFile bad(malformed);
    QVERIFY(bad.open(QIODevice::WriteOnly | QIODevice::Text));
    bad.write("0,100\n1,abc\n");
    bad.close();
    error.clear();
    QVERIFY(!AxisCalibrationCsv::load(malformed, &parsed, &error));
    QVERIFY(!error.isEmpty());
}

void TestGuiServices::test_spectrumCsvExport()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    const QString path = dir.filePath(QStringLiteral("spectrum.csv"));
    QString error;
    QVERIFY2(SpectrumCsvExporter::write(path, {400.5, 401.25, 402.0},
                                       {10.0, 20.5, 30.0},
                                       QStringLiteral("Wavelength"), &error),
             qPrintable(error));

    QFile file(path);
    QVERIFY(file.open(QIODevice::ReadOnly | QIODevice::Text));
    const QStringList lines = QString::fromUtf8(file.readAll()).split(QLatin1Char('\n'),
                                                                     Qt::SkipEmptyParts);
    QCOMPARE(lines.size(), 4);
    QCOMPARE(lines.at(0), QStringLiteral("Wavelength,Intensity"));
    QCOMPARE(lines.at(1), QStringLiteral("400.5,10"));
    QCOMPARE(lines.at(2), QStringLiteral("401.25,20.5"));
    QCOMPARE(lines.at(3), QStringLiteral("402,30"));

    error.clear();
    QVERIFY(!SpectrumCsvExporter::write(dir.filePath(QStringLiteral("bad.csv")),
                                        {1.0, 2.0}, {1.0},
                                        QStringLiteral("Index"), &error));
    QVERIFY(!error.isEmpty());
    error.clear();
    QVERIFY(!SpectrumCsvExporter::write(dir.filePath(QStringLiteral("empty.csv")),
                                        {}, {}, QStringLiteral("Index"), &error));
    QVERIFY(!error.isEmpty());
}

QTEST_GUILESS_MAIN(TestGuiServices)
