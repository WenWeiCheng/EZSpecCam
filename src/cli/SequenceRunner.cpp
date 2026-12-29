#include "SequenceRunner.h"

#include "CliFormat.h"

#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>

namespace
{

bool isArrayValue(const QVariant &value)
{
    return value.typeId() == QMetaType::QVariantList;
}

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
        QVector<QVariant> values;
        if (isArrayValue(it.value()))
            values = it.value().toList();
        else
            values = { it.value() };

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
