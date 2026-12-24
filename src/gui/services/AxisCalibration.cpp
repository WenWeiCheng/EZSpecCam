#include "AxisCalibration.h"

#include <QFile>
#include <QStringList>
#include <QTextStream>

#include <algorithm>
#include <cmath>
#include <limits>

namespace
{

constexpr double kRankTolerance = 1e-12;

double polynomialValue(const QVector<double> &coefficients, double t)
{
    double result = 0.0;
    for (int i = coefficients.size() - 1; i >= 0; --i)
    {
        result = result * t + coefficients[i];
    }
    return result;
}

//! Householder QR 最小二乘。@p a 是 n x m 的 Vandermonde 矩阵，@p b 是 y。
//! 成功时 @p coefficients 为最小二乘解（升幂）。
bool leastSquares(QVector<QVector<double>> a, QVector<double> b,
                  QVector<double> *coefficients)
{
    const int rows = a.size();
    if (rows == 0)
    {
        return false;
    }
    const int cols = a.first().size();
    if (rows < cols || cols == 0)
    {
        return false;
    }

    for (int k = 0; k < cols; ++k)
    {
        double normSquared = 0.0;
        for (int i = k; i < rows; ++i)
        {
            normSquared += a[i][k] * a[i][k];
        }
        const double norm = std::sqrt(normSquared);
        if (!std::isfinite(norm) || norm <= kRankTolerance)
        {
            return false;
        }

        const double alpha = a[k][k] >= 0.0 ? -norm : norm;
        QVector<double> v(rows - k);
        for (int i = k; i < rows; ++i)
        {
            v[i - k] = a[i][k];
        }
        v[0] -= alpha;

        double vNormSquared = 0.0;
        for (double value : v)
        {
            vNormSquared += value * value;
        }
        if (vNormSquared > 0.0)
        {
            for (int j = k; j < cols; ++j)
            {
                double dot = 0.0;
                for (int i = k; i < rows; ++i)
                {
                    dot += v[i - k] * a[i][j];
                }
                const double factor = 2.0 * dot / vNormSquared;
                for (int i = k; i < rows; ++i)
                {
                    a[i][j] -= factor * v[i - k];
                }
            }
            double dot = 0.0;
            for (int i = k; i < rows; ++i)
            {
                dot += v[i - k] * b[i];
            }
            const double factor = 2.0 * dot / vNormSquared;
            for (int i = k; i < rows; ++i)
            {
                b[i] -= factor * v[i - k];
            }
        }

        for (int i = k + 1; i < rows; ++i)
        {
            a[i][k] = 0.0;
        }
    }

    QVector<double> result(cols, 0.0);
    for (int i = cols - 1; i >= 0; --i)
    {
        double sum = b[i];
        for (int j = i + 1; j < cols; ++j)
        {
            sum -= a[i][j] * result[j];
        }
        if (!std::isfinite(a[i][i]) || std::abs(a[i][i]) <= kRankTolerance)
        {
            return false;
        }
        result[i] = sum / a[i][i];
        if (!std::isfinite(result[i]))
        {
            return false;
        }
    }

    *coefficients = result;
    return true;
}

QString fieldText(const QStringList &fields, int index)
{
    QString text = fields.size() > index ? fields.at(index).trimmed() : QString();
    if (index == 0 && !text.isEmpty() && text.at(0) == QChar::ByteOrderMark)
    {
        text.remove(0, 1);
    }
    return text;
}

} // namespace

bool AxisCalibration::fit(Unit unit, const QVector<Point> &points, int degree,
                          QString *error)
{
    if (unit == Unit::Index)
    {
        clear();
        m_unit = Unit::Index;
        m_valid = true;
        return true;
    }

    if (points.size() < kMinPoints)
    {
        if (error)
        {
            *error = QStringLiteral("At least %1 calibration points are required; got %2.")
                         .arg(kMinPoints)
                         .arg(points.size());
        }
        return false;
    }
    if (degree < 1 || degree > kMaxDegree)
    {
        if (error)
        {
            *error = QStringLiteral("Polynomial degree must be between 1 and %1.")
                         .arg(kMaxDegree);
        }
        return false;
    }
    if (points.size() < degree + 1)
    {
        if (error)
        {
            *error = QStringLiteral("A degree-%1 polynomial needs at least %2 points.")
                         .arg(degree)
                         .arg(degree + 1);
        }
        return false;
    }

    QVector<double> indices;
    indices.reserve(points.size());
    for (int i = 0; i < points.size(); ++i)
    {
        const Point &point = points.at(i);
        if (!std::isfinite(point.index) || !std::isfinite(point.value))
        {
            if (error)
            {
                *error = QStringLiteral("Calibration point %1 is not a finite number.")
                             .arg(i + 1);
            }
            return false;
        }
        indices.append(point.index);
    }

    QVector<double> sortedIndices = indices;
    std::sort(sortedIndices.begin(), sortedIndices.end());
    int distinct = 0;
    double previous = std::numeric_limits<double>::quiet_NaN();
    for (double value : sortedIndices)
    {
        if (distinct == 0 || value != previous)
        {
            ++distinct;
            previous = value;
        }
    }
    if (distinct < degree + 1)
    {
        if (error)
        {
            *error = QStringLiteral("A degree-%1 polynomial needs at least %2 distinct indices.")
                         .arg(degree)
                         .arg(degree + 1);
        }
        return false;
    }

    double sumIndices = 0.0;
    for (double index : indices)
    {
        sumIndices += index;
    }
    const double mean = sumIndices / indices.size();
    double scale = 0.0;
    for (double index : indices)
    {
        scale = std::max(scale, std::abs(index - mean));
    }
    if (scale <= 0.0)
    {
        if (error)
        {
            *error = QStringLiteral("Calibration points have no variation in their indices.");
        }
        return false;
    }

    const int columns = degree + 1;
    QVector<QVector<double>> matrix(points.size(), QVector<double>(columns, 0.0));
    QVector<double> rhs(points.size(), 0.0);
    for (int i = 0; i < points.size(); ++i)
    {
        const double t = (points.at(i).index - mean) / scale;
        double power = 1.0;
        for (int j = 0; j < columns; ++j)
        {
            matrix[i][j] = power;
            power *= t;
        }
        rhs[i] = points.at(i).value;
    }

    QVector<double> coefficients;
    if (!leastSquares(matrix, rhs, &coefficients))
    {
        if (error)
        {
            *error = QStringLiteral("The calibration points cannot determine a "
                                    "degree-%1 polynomial (they are degenerate or "
                                    "numerically unstable).")
                         .arg(degree);
        }
        return false;
    }

    // 拟合成功才替换，失败时调用方仍保留上一份可用标定
    m_unit = unit;
    m_degree = degree;
    m_valid = true;
    m_mean = mean;
    m_scale = scale;
    m_coefficients = coefficients;
    return true;
}

void AxisCalibration::clear()
{
    m_degree = 0;
    m_mean = 0.0;
    m_scale = 1.0;
    m_coefficients.clear();
}

double AxisCalibration::mapIndex(double index) const
{
    if (m_unit == Unit::Index || !m_valid || m_coefficients.isEmpty())
    {
        return index;
    }
    const double t = (index - m_mean) / m_scale;
    return polynomialValue(m_coefficients, t);
}

QString AxisCalibration::unitName(Unit unit)
{
    switch (unit)
    {
        case Unit::Index:
            return QStringLiteral("Pixel");
        case Unit::Wavenumber:
            return QStringLiteral("Wavenumber");
        case Unit::Wavelength:
            return QStringLiteral("Wavelength");
    }
    return QStringLiteral("Pixel");
}

QString AxisCalibration::valueName(Unit unit)
{
    return unit == Unit::Index ? QStringLiteral("Value") : unitName(unit);
}

QString AxisCalibration::axisLabel(Unit unit)
{
    return unitName(unit);
}

namespace AxisCalibrationCsv
{

bool load(const QString &filePath, QVector<AxisCalibration::Point> *points,
          QString *error)
{
    if (!points)
    {
        if (error)
        {
            *error = QStringLiteral("No destination for calibration points.");
        }
        return false;
    }

    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
    {
        if (error)
        {
            *error = QStringLiteral("Cannot open %1 for reading: %2")
                         .arg(filePath, file.errorString());
        }
        return false;
    }

    QTextStream stream(&file);
    QVector<AxisCalibration::Point> loaded;
    int lineNumber = 0;
    bool sawData = false;
    bool legacyZeroBased = false;
    while (!stream.atEnd())
    {
        const QString line = stream.readLine().trimmed();
        ++lineNumber;
        if (line.isEmpty() || line.startsWith(QLatin1Char('#')))
        {
            continue;
        }

        const QStringList fields = line.split(QLatin1Char(','));
        if (fields.size() < 2)
        {
            if (error)
            {
                *error = QStringLiteral("Line %1: expected two columns (index, value).")
                             .arg(lineNumber);
            }
            return false;
        }

        const QString indexText = fieldText(fields, 0);
        const QString valueText = fieldText(fields, 1);
        bool indexOk = false;
        bool valueOk = false;
        const double index = indexText.toDouble(&indexOk);
        const double value = valueText.toDouble(&valueOk);

        // 首个数据行允许是表头；表头之后必须每行都是数字
        if (!sawData && !indexOk && !valueOk)
        {
            // 旧版本导出的表头是 "Index,"，里面是 0-based 索引；现在的
            // "Pixel,"（以及无表头的文件）按 1-based 读取。
            if (indexText.compare(QStringLiteral("Index"), Qt::CaseInsensitive) == 0)
            {
                legacyZeroBased = true;
            }
            continue;
        }
        if (!indexOk || !valueOk)
        {
            if (error)
            {
                *error = QStringLiteral("Line %1: both columns must be numbers.")
                             .arg(lineNumber);
            }
            return false;
        }
        if (!std::isfinite(index) || !std::isfinite(value))
        {
            if (error)
            {
                *error = QStringLiteral("Line %1: both columns must be finite numbers.")
                             .arg(lineNumber);
            }
            return false;
        }

        loaded.append(AxisCalibration::Point{legacyZeroBased ? index : index - 1.0, value});
        sawData = true;
    }

    if (loaded.isEmpty())
    {
        if (error)
        {
            *error = QStringLiteral("%1 contains no calibration points.").arg(filePath);
        }
        return false;
    }

    *points = loaded;
    return true;
}

bool save(const QString &filePath, const QVector<AxisCalibration::Point> &points,
          AxisCalibration::Unit unit, QString *error)
{
    if (points.isEmpty())
    {
        if (error)
        {
            *error = QStringLiteral("There are no calibration points to export.");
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
    stream << "Pixel," << AxisCalibration::valueName(unit) << '\n';
    for (const AxisCalibration::Point &point : points)
    {
        stream << QString::number(point.index + 1.0, 'g', 17) << ','
               << QString::number(point.value, 'g', 17) << '\n';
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

} // namespace AxisCalibrationCsv
