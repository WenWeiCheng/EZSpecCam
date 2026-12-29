#pragma once

#include <QString>
#include <QVector>
#include <QVariantMap>

struct SequenceStep
{
    enum Type { Configure, Capture, WaitStable };
    Type type = Configure;

    /// Configure step: parameters to set. Capture step: the optional
    /// "configure" sub-object applied before each combination of a scan.
    /// Values may be arrays (see expandParameterCombinations()).
    QVariantMap parameters;
    int frames = 1;

    QString stableParam;
    double stableTarget = 0.0;
    double stableTolerance = 0.1;
    double stableWindowSec = 10.0;
    double stableTimeoutSec = 300.0;

    QString outputDir;
    QString outputExtension;   ///< file extension ("tiff"/"csv"), translated from JSON "format" at load time
    QString prefix;
    QString suffix;
};

/**
 * @brief Expand array-valued parameters into a cartesian product.
 *
 * Non-array values stay fixed. Each array contributes its elements, and the
 * resulting maps contain only scalar values. Keys are visited in QVariantMap
 * order (sorted by name); later keys vary fastest. A map with no array values
 * yields the map itself. An empty array yields no combinations.
 */
QVector<QVariantMap> expandParameterCombinations(const QVariantMap &params);

/**
 * @brief Parses a JSON event sequence file.
 *
 * Expected JSON format:
 * @code
 * {
 *   "settings": { "output": "./", "format": "tiff", ... },
 *   "steps": [
 *     { "configure": { "exposure": 100 } },
 *     { "capture": { "configure": { "exposure": [100, 200] }, "frames": 10 } },
 *     { "wait_stable": { "parameter": "cooling_sensor_temp", "target": -20, ... } },
 *     { "capture": { "frames": 5 } }
 *   ]
 * }
 * @endcode
 *
 * Parameter arrays in a "configure" block (standalone or inside "capture")
 * describe a parameter scan: the cartesian product of all arrays is executed.
 *
 * 注：save_metadata 字段已废弃（被忽略），metadata 总是随帧一起保存。
 *
 * The JSON `format` field is translated to a file extension via
 * app::cliFormatToExtension at load time; consumers receive `outputExtension`
 * already in extension form.
 */
class SequenceRunner
{
public:
    bool loadFromFile(const QString &filePath);

    const QVector<SequenceStep> &steps() const { return m_steps; }
    QString errorString() const { return m_error; }

    QString defaultOutputDir;
    QString defaultOutputExtension;
    QString defaultPrefix;
    QString defaultSuffix;

private:
    QVector<SequenceStep> m_steps;
    QString m_error;
};
