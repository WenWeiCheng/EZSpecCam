#include <QTest>
#include <QSignalSpy>
#include <QDebug>
#include <QFile>
#include <QSharedPointer>
#include <QTemporaryDir>

#include "core/ICameraDriver.h"
#include "core/CameraTypes.h"
#include "plugins/mock/MockCameraDriver.h"
#include "cli/HeadlessController.h"
#include "cli/SequenceRunner.h"

class TestHeadlessController : public QObject
{
    Q_OBJECT

private slots:
    void init()
    {
        m_driver = new MockCameraDriver();
        QVERIFY(m_driver->connectToCamera("mock-001"));
        m_driver->setParameter("exposure", 1.0);
        QVERIFY(m_driver->commitParameters());
        QVERIFY(m_outputDir.isValid());
    }

    void cleanup()
    {
        if (m_driver) {
            if (m_driver->isConnected()) {
                m_driver->disconnectCamera();
            }
            delete m_driver;
            m_driver = nullptr;
        }
    }

    /// Regression test: cli::captureFrames() must accept and capture exactly
    /// the requested number of frames, with no spurious "stopped
    /// unexpectedly" warnings triggered by stale connections from prior calls.
    void test_two_consecutive_captures_both_succeed()
    {
        const int framesPerCall = 3;
        const QString outDir = m_outputDir.path();

        int rc1 = cli::captureFrames(m_driver, framesPerCall,
                                     outDir, QStringLiteral("tiff"),
                                     QStringLiteral("call1_"),
                                     QString());
        QCOMPARE(rc1, framesPerCall);

        int rc2 = cli::captureFrames(m_driver, framesPerCall,
                                     outDir, QStringLiteral("tiff"),
                                     QStringLiteral("call2_"),
                                     QString());
        QCOMPARE(rc2, framesPerCall);
    }

    /// Three consecutive captureFrames() calls (the runSequence() scenario)
    /// must all complete with their requested frame count. Without the fix,
    /// stale lambdas from earlier calls accumulate on the driver and can
    /// either crash on dangling references or short-circuit later loops.
    void test_run_sequence_three_capture_steps()
    {
        const int framesPerStep = 2;
        const QString outDir = m_outputDir.path();

        int rc1 = cli::captureFrames(m_driver, framesPerStep,
                                     outDir, QStringLiteral("tiff"),
                                     QStringLiteral("seq1_"), QString());
        int rc2 = cli::captureFrames(m_driver, framesPerStep,
                                     outDir, QStringLiteral("tiff"),
                                     QStringLiteral("seq2_"), QString());
        int rc3 = cli::captureFrames(m_driver, framesPerStep,
                                     outDir, QStringLiteral("tiff"),
                                     QStringLiteral("seq3_"), QString());

        QCOMPARE(rc1, framesPerStep);
        QCOMPARE(rc2, framesPerStep);
        QCOMPARE(rc3, framesPerStep);
    }

    /// Direct test of the connection-lifecycle contract that the fix enforces.
    /// We replicate the connection pattern from captureFrames() twice in a
    /// row: the first call uses the *fixed* pattern (&loop context) and the
    /// second uses the *buggy* pattern (no context). After each block ends,
    /// we manually emit captureStopped and observe whether a stale lambda
    /// still fires.
    ///
    /// The buggy pattern (no context receiver) leaves the lambda connected to
    /// the driver for the rest of the process's lifetime; the fixed pattern
    /// (QObject as context) auto-disconnects when the QObject is destroyed.
    /// We detect this with a value-captured counter that survives the
    /// dangling-pointer UB of the buggy pattern.
    void test_no_stale_lambda_after_qobject_context_destroyed()
    {
        int buggyCounter = 0;
        int fixedCounter = 0;

        // --- Fixed pattern: &loop (a stack QObject) as context receiver ---
        {
            QObject loopContext;
            QObject::connect(m_driver, &ICameraDriver::captureStopped,
                             &loopContext,
                             [&fixedCounter](const QString &) { ++fixedCounter; });
            // loopContext goes out of scope here → all its connections torn down.
        }

        // --- Buggy pattern: no context receiver → lambda leaks ---
        {
            QObject::connect(m_driver, &ICameraDriver::captureStopped,
                             [&buggyCounter](const QString &) { ++buggyCounter; });
            // No context, no auto-cleanup. The lambda is still connected to
            // m_driver and uses a stack-allocated capture that survives only
            // because buggyCounter lives in the outer scope.
        }

        emit m_driver->captureStopped(m_driver->cameraId());

        QCOMPARE(fixedCounter, 0);
        QCOMPARE(buggyCounter, 1);
    }

    /// capture.configure accepts arrays; expansion produces the cartesian
    /// product while scalar parameters stay fixed.
    void test_capture_configure_parameter_scan_is_parsed()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath("scan.json");
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(R"({
            "steps": [
                {
                    "capture": {
                        "configure": {
                            "exposure": [100, 200],
                            "gain": [1.0, 2.0]
                        },
                        "frames": 5,
                        "output": "./qhy990/dark",
                        "prefix": "emva_dark"
                    }
                }
            ]
        })");
        file.close();

        SequenceRunner runner;
        QVERIFY2(runner.loadFromFile(path), qPrintable(runner.errorString()));
        QCOMPARE(runner.steps().size(), 1);

        const SequenceStep &step = runner.steps().first();
        QCOMPARE(step.type, SequenceStep::Capture);
        QCOMPARE(step.frames, 5);
        QCOMPARE(step.outputDir, QStringLiteral("./qhy990/dark"));
        QCOMPARE(step.prefix, QStringLiteral("emva_dark"));
        QVERIFY(step.parameters.value("exposure").typeId() == QMetaType::QVariantList);
        QCOMPARE(step.parameters.value("exposure").toList().size(), 2);

        const QVector<QVariantMap> combinations =
            expandParameterCombinations(step.parameters);
        QCOMPARE(combinations.size(), 4);

        const double expected[][2] = {
            {100.0, 1.0}, {100.0, 2.0}, {200.0, 1.0}, {200.0, 2.0}
        };
        for (int i = 0; i < 4; ++i)
        {
            QCOMPARE(combinations[i].size(), 2);
            QCOMPARE(combinations[i].value("exposure").toDouble(), expected[i][0]);
            QCOMPARE(combinations[i].value("gain").toDouble(), expected[i][1]);
        }
    }

    void test_sequence_rejects_empty_parameter_array()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath("empty.json");
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(R"({
            "steps": [
                {
                    "capture": {
                        "configure": { "exposure": [] }
                    }
                }
            ]
        })");
        file.close();

        SequenceRunner runner;
        QVERIFY(!runner.loadFromFile(path));
        QVERIFY(runner.errorString().contains("empty array"));
    }

    /// A "min:max:step" string is shorthand for an inclusive range and can be
    /// combined with arrays to form the cartesian product.
    void test_range_string_in_capture_configure_is_parsed()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath("range.json");
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(R"({
            "steps": [
                {
                    "capture": {
                        "configure": {
                            "exposure": "100:300:100",
                            "gain": [1.0, 2.0]
                        },
                        "frames": 1
                    }
                }
            ]
        })");
        file.close();

        SequenceRunner runner;
        QVERIFY2(runner.loadFromFile(path), qPrintable(runner.errorString()));
        QCOMPARE(runner.steps().size(), 1);

        const QVector<QVariantMap> combinations =
            expandParameterCombinations(runner.steps().first().parameters);
        QCOMPARE(combinations.size(), 6);

        const double expected[][2] = {
            {100.0, 1.0}, {100.0, 2.0},
            {200.0, 1.0}, {200.0, 2.0},
            {300.0, 1.0}, {300.0, 2.0}
        };
        for (int i = 0; i < 6; ++i)
        {
            QCOMPARE(combinations[i].size(), 2);
            QCOMPARE(combinations[i].value("exposure").toDouble(), expected[i][0]);
            QCOMPARE(combinations[i].value("gain").toDouble(), expected[i][1]);
        }
    }

    void test_range_string_in_standalone_configure_is_parsed()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath("standalone_range.json");
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(R"({
            "steps": [
                { "configure": { "exposure": "1:3:1" } }
            ]
        })");
        file.close();

        SequenceRunner runner;
        QVERIFY2(runner.loadFromFile(path), qPrintable(runner.errorString()));
        const QVector<QVariantMap> combinations =
            expandParameterCombinations(runner.steps().first().parameters);
        QCOMPARE(combinations.size(), 3);
        QCOMPARE(combinations[0].value("exposure").toInt(), 1);
        QCOMPARE(combinations[1].value("exposure").toInt(), 2);
        QCOMPARE(combinations[2].value("exposure").toInt(), 3);
    }

    /// The maximum is always included, even when the span is not a multiple
    /// of the step; fractional ranges work the same way.
    void test_range_expression_always_includes_max()
    {
        QVariantList values;
        QString error;
        QVERIFY(expandParameterValue(QVariant(QStringLiteral("0:10:3")), values, error));
        QCOMPARE(values.size(), 5);
        const double expected[] = { 0.0, 3.0, 6.0, 9.0, 10.0 };
        for (int i = 0; i < 5; ++i)
            QCOMPARE(values[i].toDouble(), expected[i]);

        QVERIFY(expandParameterValue(QVariant(QStringLiteral("0.5:2.0:0.25")), values, error));
        QCOMPARE(values.size(), 7);
        const double fractional[] = { 0.5, 0.75, 1.0, 1.25, 1.5, 1.75, 2.0 };
        for (int i = 0; i < 7; ++i)
            QCOMPARE(values[i].toDouble(), fractional[i]);
    }

    void test_range_expression_single_value()
    {
        QVariantList values;
        QString error;
        QVERIFY(expandParameterValue(QVariant(QStringLiteral("5:5:1")), values, error));
        QCOMPARE(values.size(), 1);
        QCOMPARE(values.first().toInt(), 5);
    }

    /// Array elements are literal, giving string parameters an escape hatch
    /// when their value happens to contain two colons.
    void test_array_elements_are_not_range_expressions()
    {
        QVariantList values;
        QString error;
        QVERIFY(expandParameterValue(
            QVariant(QVariantList{ QVariant(QStringLiteral("1:2:3")) }), values, error));
        QCOMPARE(values.size(), 1);
        QCOMPARE(values.first().toString(), QStringLiteral("1:2:3"));
    }

    void test_sequence_rejects_invalid_range()
    {
        const QStringList invalid = { "100:1000:0", "1000:100:10", "100:1000:-10" };
        for (const QString &range : invalid)
        {
            QTemporaryDir dir;
            QVERIFY(dir.isValid());
            const QString path = dir.filePath("bad_range.json");
            QFile file(path);
            QVERIFY(file.open(QIODevice::WriteOnly));
            file.write(QString(R"({
                "steps": [
                    { "configure": { "exposure": "%1" } }
                ]
            })").arg(range).toUtf8());
            file.close();

            SequenceRunner runner;
            QVERIFY2(!runner.loadFromFile(path), qPrintable(range));
            QVERIFY2(runner.errorString().contains("invalid range"),
                     qPrintable(runner.errorString()));
            QVERIFY2(runner.errorString().contains("exposure"),
                     qPrintable(runner.errorString()));
        }
    }

private:
    MockCameraDriver *m_driver = nullptr;
    QTemporaryDir m_outputDir;
};

QTEST_MAIN(TestHeadlessController)
#include "test_headless_controller.moc"
