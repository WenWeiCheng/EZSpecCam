#include "SequenceRunner.h"

#include "CliFormat.h"

#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QtMath>

#include <cmath>
#include <limits>

namespace
{

constexpr double kMaxRangeValueCount = 1000000.0;

bool isArrayValue(const QVariant &value)
{
    return value.typeId() == QMetaType::QVariantList;
}

bool parseNumberToken(const QString &token, double &value)
{
    bool ok = false;
    value = token.trimmed().toDouble(&ok);
    return ok && std::isfinite(value);
}

bool isIntegerToken(const QString &token)
{
    bool ok = false;
    token.trimmed().toLongLong(&ok);
    return ok;
}

QVariant makeRangeValue(double value, bool allIntegers)
{
    if (allIntegers && value >= std::numeric_limits<int>::min()
        && value <= std::numeric_limits<int>::max())
    {
        return QVariant(static_cast<int>(qRound(value)));
    }
    return QVariant(value);
}

} // namespace

bool expandParameterValue(const QVariant &value, QVariantList &values, QString &error)
{
    values.clear();
    error.clear();

    if (isArrayValue(value))
    {
        values = value.toList();
        return true;
    }

    if (value.typeId() != QMetaType::QString)
    {
        values.append(value);
        return true;
    }

    const QString text = value.toString();
    const QStringList parts = text.split(':');
    if (parts.size() != 3)
    {
        values.append(value);
        return true;
    }

    double min = 0.0;
    double max = 0.0;
    double step = 0.0;
    if (!parseNumberToken(parts[0], min)
        || !parseNumberToken(parts[1], max)
        || !parseNumberToken(parts[2], step))
    {
        values.append(value);
        return true;
    }

    if (step <= 0.0)
    {
        error = QStringLiteral("step must be greater than 0");
        return false;
    }
    if (min > max)
    {
        error = QStringLiteral("min must not be greater than max");
        return false;
    }

    const double intervalCount = std::floor((max - min) / step);
    if (!std::isfinite(intervalCount) || intervalCount > kMaxRangeValueCount)
    {
        error = QStringLiteral("range expands to more than %1 values")
            .arg(static_cast<qint64>(kMaxRangeValueCount));
        return false;
    }

    const bool allIntegers = isIntegerToken(parts[0])
        && isIntegerToken(parts[1])
        && isIntegerToken(parts[2]);
    const double epsilon = qMax(step, qMax(qAbs(max), 1.0)) * 1e-12;
    const int count = static_cast<int>(intervalCount);
    values.reserve(count + 2);
    for (int i = 0; i <= count; ++i)
    {
        double current = min + step * i;
        if (current > max)
            current = max;
        values.append(makeRangeValue(current, allIntegers));
    }

    double last = values.last().toDouble();
    if (last < max)
    {
        if (max - last <= epsilon)
        {
            values.last() = makeRangeValue(max, allIntegers);
        }
        else
        {
            values.append(makeRangeValue(max, allIntegers));
        }
    }
    return true;
}

namespace
{

bool readConfigure(const QJsonObject &cfg, QVariantMap &parameters, int stepIndex, QString &error)
{
    for (auto it = cfg.begin(); it != cfg.end(); ++it)
    {
        QVariant value = it.value().toVariant();
        if (isArrayValue(value) && value.toList().isEmpty())
        {
            error = QString("Step %1: parameter '%2' has an empty array")
                .arg(stepIndex).arg(it.key());
            return false;
        }
        QVariantList expanded;
        QString rangeError;
        if (!expandParameterValue(value, expanded, rangeError))
        {
            error = QString("Step %1: parameter '%2' has invalid range '%3': %4")
                .arg(stepIndex).arg(it.key()).arg(value.toString(), rangeError);
            return false;
        }
        parameters[it.key()] = value;
    }
    return true;
}

}

QVector<QVariantMap> expandParameterCombinations(const QVariantMap &params)
{
    QVector<QVariantMap> result;
    result.append(QVariantMap());

    for (auto it = params.constBegin(); it != params.constEnd(); ++it)
    {
        QVariantList values;
        QString error;
        if (!expandParameterValue(it.value(), values, error))
            return {};

        if (values.isEmpty())
            return {};

        QVector<QVariantMap> next;
        next.reserve(result.size() * values.size());
        for (const QVariantMap &combination : result)
        {
            for (const QVariant &value : values)
            {
                QVariantMap expanded = combination;
                expanded.insert(it.key(), value);
                next.append(expanded);
            }
        }
        result = next;
    }
    return result;
}

bool SequenceRunner::loadFromFile(const QString &filePath)
{
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly))
    {
        m_error = QString("Cannot open sequence file: %1").arg(filePath);
        return false;
    }

    QJsonParseError parseError;
    QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError)
    {
        m_error = QString("JSON parse error: %1").arg(parseError.errorString());
        return false;
    }

    QJsonObject root = doc.object();

    if (root.contains("settings"))
    {
        QJsonObject s = root["settings"].toObject();
        if (s.contains("output")) defaultOutputDir = s["output"].toString();
        if (s.contains("format"))  defaultOutputExtension = cli::cliFormatToExtension(s["format"].toString());
        if (s.contains("prefix")) defaultPrefix = s["prefix"].toString();
        if (s.contains("suffix")) defaultSuffix = s["suffix"].toString();
        // save_metadata 字段已废弃，被忽略（metadata 总是随帧一起保存）
    }

    QJsonArray stepsArray = root["steps"].toArray();
    for (const QJsonValue &stepVal : stepsArray)
    {
        QJsonObject stepObj = stepVal.toObject();
        SequenceStep step;
        step.outputDir = defaultOutputDir;
        step.outputExtension = defaultOutputExtension;
        step.prefix = defaultPrefix;
        step.suffix = defaultSuffix;

        if (stepObj.contains("configure"))
        {
            step.type = SequenceStep::Configure;
            QJsonObject cfg = stepObj["configure"].toObject();
            if (!readConfigure(cfg, step.parameters, m_steps.size(), m_error))
                return false;
        }
        else if (stepObj.contains("capture"))
        {
            step.type = SequenceStep::Capture;
            QJsonObject cap = stepObj["capture"].toObject();
            if (cap.contains("frames")) step.frames = cap["frames"].toInt(1);
            if (cap.contains("output")) step.outputDir = cap["output"].toString();
            if (cap.contains("format"))  step.outputExtension = cli::cliFormatToExtension(cap["format"].toString());
            if (cap.contains("prefix")) step.prefix = cap["prefix"].toString();
            if (cap.contains("suffix")) step.suffix = cap["suffix"].toString();
            if (cap.contains("configure"))
            {
                QJsonObject cfg = cap["configure"].toObject();
                if (!readConfigure(cfg, step.parameters, m_steps.size(), m_error))
                    return false;
            }
            // save_metadata 字段已废弃，被忽略
        }
        else if (stepObj.contains("wait_stable"))
        {
            step.type = SequenceStep::WaitStable;
            QJsonObject ws = stepObj["wait_stable"].toObject();
            step.stableParam = ws["parameter"].toString();
            step.stableTarget = ws["target"].toDouble();
            step.stableTolerance = ws["tolerance"].toDouble(0.1);
            step.stableWindowSec = ws["window_sec"].toDouble(10.0);
            step.stableTimeoutSec = ws["timeout_sec"].toDouble(300.0);
        }
        else
        {
            m_error = QString("Step %1: missing type key (configure/capture/wait_stable)")
                .arg(m_steps.size());
            return false;
        }

        m_steps.append(step);
    }

    if (m_steps.isEmpty())
    {
        m_error = "No steps defined in sequence file";
        return false;
    }

    return true;
}
