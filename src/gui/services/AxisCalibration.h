#ifndef AXISCALIBRATION_H
#define AXISCALIBRATION_H

#include <QString>
#include <QMetaType>
#include <QVector>

//! 光谱横轴标定：把原始像素索引映射到波数 / 波长。
//!
//! 单位是 Index（界面显示为 Pixel）时不需要标定，mapIndex() 原样返回索引。波数和波长都用
//! 用户给出的 (index, value) 点做最小二乘多项式拟合。多项式次数由调用方
//! 指定；至少需要 5 个点（无论次数高低），这样标定结果不会只被 2、3 个
//! 点唯一确定。
class AxisCalibration
{
public:
    enum class Unit
    {
        Index = 0,
        Wavenumber = 1,
        Wavelength = 2
    };

    struct Point
    {
        //! 内部的 0-based 索引；界面和 CSV 里的 Pixel 是 1-based，进出时转换
        double index = 0.0;
        double value = 0.0;
    };

    static constexpr int kMinPoints = 5;
    static constexpr int kMaxDegree = 9;

    AxisCalibration() = default;

    //! 用 @p points 拟合当前单位的多项式。失败时不改动已有模型并返回 false。
    //! Unit::Index 不需要标定点，总是成功。
    bool fit(Unit unit, const QVector<Point> &points, int degree,
             QString *error = nullptr);

    Unit unit() const { return m_unit; }
    int degree() const { return m_degree; }
    bool isValid() const { return m_valid; }

    //! 把原始（0-based）索引换算成显示坐标。坐标为 Index 或模型无效时
    //! 原样返回索引。
    double mapIndex(double index) const;

    static QString unitName(Unit unit);
    //! 标定值那一列 / CSV 第二列的名字，例如 Wavelength。
    static QString valueName(Unit unit);
    //! 光谱 X 轴标题。
    static QString axisLabel(Unit unit);

private:
    void clear();

    Unit m_unit = Unit::Index;
    int m_degree = 0;
    bool m_valid = true;
    //! 为了数值稳定，先把索引线性缩放到 [-1, 1] 再拟合
    double m_mean = 0.0;
    double m_scale = 1.0;
    //! 按 t 的升幂排列，t = (index - m_mean) / m_scale
    QVector<double> m_coefficients;
};

namespace AxisCalibrationCsv
{

//! 读取 CSV：第 1 列是 1-based Pixel，第 2 列波长或波数。允许首行是表头，也允许 # 注释。
//! 表头为 "Index" 的旧文件按 0-based 索引读取，保持向后兼容。
//! 解析在局部变量中完成，只有全部成功才写入 @p points。
bool load(const QString &filePath, QVector<AxisCalibration::Point> *points,
          QString *error = nullptr);

//! 导出标定点，带 "Pixel,<unit>" 表头。可被 load() 重新读回。
bool save(const QString &filePath, const QVector<AxisCalibration::Point> &points,
          AxisCalibration::Unit unit, QString *error = nullptr);

} // namespace AxisCalibrationCsv

Q_DECLARE_METATYPE(AxisCalibration)

#endif // AXISCALIBRATION_H
