#include "SpectrumCsvExporter.h"

#include <QFile>
#include <QTextStream>

namespace SpectrumCsvExporter
{

bool write(const QString &filePath, const QVector<double> &xValues,
           const QVector<double> &intensity, const QString &xLabel,
           QString *error)
{
    if (xValues.isEmpty() || intensity.isEmpty())
    {
        if (error)
        {
            *error = QStringLiteral("There is no spectrum data to export.");
        }
        return false;
    }
    if (xValues.size() != intensity.size())
    {
        if (error)
        {
            *error = QStringLiteral("Spectrum x and intensity sizes do not match.");
        }
        return false;
    }

    QFile file(filePath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text))
    {
        if (error)
        {
            *error = QStringLiteral("Cannot open %1 for writing: %2")
                         .arg(filePath, file.errorString());
        }
        return false;
    }

    QTextStream stream(&file);
    stream << (xLabel.isEmpty() ? QStringLiteral("X") : xLabel)
           << ",Intensity\n";
    for (int i = 0; i < xValues.size(); ++i)
    {
        stream << QString::number(xValues.at(i), 'g', 17) << ','
               << QString::number(intensity.at(i), 'g', 17) << '\n';
    }
    stream.flush();
    if (file.error() != QFileDevice::NoError)
    {
        if (error)
        {
            *error = QStringLiteral("Failed to write %1: %2")
                         .arg(filePath, file.errorString());
        }
        return false;
    }
    return true;
}

} // namespace SpectrumCsvExporter
