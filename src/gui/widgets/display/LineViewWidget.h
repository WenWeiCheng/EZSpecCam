#ifndef LINEVIEWWIDGET_H
#define LINEVIEWWIDGET_H

#include <QWidget>
#include <QImage>
#include <QVector>
#include <QMouseEvent>
#include <QShowEvent>
#include <QString>
#include <QRubberBand>

#include <functional>

#include "../../qcustomplot.h"

class QCPGraph;
class QCPItemLine;
class QCPItemText;
class QMenu;

//! 通用 x-y 曲线控件：主界面的光谱图、Profile 窗口和参数历史窗口都复用它。
//! 除了 setValues() / setFromImage() 这两个把一维数据摊成 (x, y) 的适配器，
//! 它不包含任何领域逻辑。
class LineViewWidget : public QWidget
{
    Q_OBJECT
public:
    enum class AxisRangeMode {
        Auto,
        Manual
    };
    Q_ENUM(AxisRangeMode)

    enum class LineStyle {
        Line,
        LineAndPoints,
        Points
    };
    Q_ENUM(LineStyle)

    enum class ScaleType {
        Linear,
        Log
    };
    Q_ENUM(ScaleType)

    explicit LineViewWidget(QWidget *parent = nullptr);
    ~LineViewWidget() override;

    //! 显式 x/y 数据。x 必须按升序排列：光标按 x 找最近采样点
    void setData(const QVector<double> &x, const QVector<double> &y);
    //! 只有 y 时 x 取 0..n-1
    void setValues(const QVector<double> &values);
    void setValues(const QVector<quint64> &values);
    //! 把 1 行图像摊成曲线（光谱、图像剖面）
    void setFromImage(const QImage &image);
    //! 额外叠加一组散点（标定点等），与主曲线共用坐标轴。传空数据清除。
    void setScatterData(const QVector<double> &x, const QVector<double> &y);
    void clearScatterData();
    QVector<double> scatterXData() const;
    QVector<double> scatterYData() const;
    bool hasScatterData() const { return !m_scatterXData.isEmpty(); }
    //! 把原始 x 映射成显示坐标（光谱横轴标定）。传空函数恢复原始 x
    using XAxisMapping = std::function<double(double)>;
    void setXAxisMapping(const XAxisMapping &mapping);
    bool hasXAxisMapping() const { return static_cast<bool>(m_xAxisMapping); }

    QVector<double> xData() const;
    //! 显示用 y（已按 Scale Factor 缩小）
    QVector<double> yData() const;
    //! 原始、未经纵轴缩放的 y，顺序与 xData() 一致；保存数据时用
    QVector<double> rawYData() const;
    bool hasData() const;
    void clearData();

    LineStyle lineStyle() const { return m_lineStyle; }
    void setLineStyle(LineStyle style);

    double valueAt(double x) const;

    //! 读数框的小数位。默认 (1, 0)：与改通用化之前的光谱读数一致
    void setCursorDecimals(int xDecimals, int yDecimals);
    int cursorXDecimals() const { return m_xCursorDecimals; }
    int cursorYDecimals() const { return m_yCursorDecimals; }

    void setXAxisLabel(const QString &label);
    void setYAxisLabel(const QString &label);

    ScaleType scaleType() const { return m_scaleType; }
    void setScaleType(ScaleType type);
    //! 纵轴显示缩放：显示值 = 原始值 / factor。factor 只能 >= 1（只缩小）
    double yScaleFactor() const { return m_yScaleFactor; }
    void setYScaleFactor(double factor);

    AxisRangeMode xAxisRangeMode() const { return m_xAxisRangeMode; }
    void setXAxisRangeMode(AxisRangeMode mode);

    AxisRangeMode yAxisRangeMode() const { return m_yAxisRangeMode; }
    void setYAxisRangeMode(AxisRangeMode mode);

    void setManualXRange(double min, double max);
    void setManualYRange(double min, double max);

    double manualXMin() const { return m_manualXMin; }
    double manualXMax() const { return m_manualXMax; }
    double manualYMin() const { return m_manualYMin; }
    double manualYMax() const { return m_manualYMax; }

    int dataWidth() const { return m_xData.isEmpty() ? 0 : m_xData.size(); }

    double currentXMin() const { return m_plot->xAxis->range().lower; }
    double currentXMax() const { return m_plot->xAxis->range().upper; }
    double currentYMin() const { return m_plot->yAxis->range().lower; }
    double currentYMax() const { return m_plot->yAxis->range().upper; }

    void resetZoom();
    //! 允许外部（MainWindow）在右键菜单里追加与主菜单一致的子菜单，例如 View
    void setContextMenuExtender(const std::function<void(QMenu *)> &extender);
#ifdef CURVE_VIEW_AXIS_RANGE_TESTING
    void setZoomedForTest(bool zoomed) { m_userHasZoomed = zoomed; }
#endif

signals:
    void cursorPosition(double x, double y);
    void cursorLeft();

protected:
    void mouseMoveEvent(QMouseEvent *event) override;
    void leaveEvent(QEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void showEvent(QShowEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    bool eventFilter(QObject *obj, QEvent *event) override;

private:
    void setupPlot();
    void applyTheme();
    void updateCursor(double x, double y);
    void applyCursor(double x, double y);
    //! m_xData 升序时，返回离 x 最近的采样点下标
    int nearestSampleIndex(double x) const;
    double widgetToDataX(int widgetX) const;
    QVector<double> extractRowData(const QImage &image) const;
    void applyAxisRange();
    void showContextMenu(const QPoint &widgetPos);
    //! 把 m_xData / m_yData 交给曲线并刷新坐标范围与光标读数
    void refreshGraphData();
    //! 按 m_xAxisMapping 从原始数据重建显示用 x / y
    void rebuildDisplayData();

    QCustomPlot *m_plot;
    QCPGraph *m_graph;
    QCPGraph *m_scatterGraph;
    QCPItemLine *m_cursorLine;
    QCPItemText *m_cursorLabel;
    //! 原始数据；m_xData / m_yData 是映射后的显示数据
    QVector<double> m_baseXData;
    QVector<double> m_baseYData;
    QVector<double> m_xData;
    QVector<double> m_yData;
    //! 与 m_xData 同序的原始 y（未除以 Scale Factor），保存数据时用
    QVector<double> m_rawYData;
    QVector<double> m_baseScatterXData;
    QVector<double> m_baseScatterYData;
    QVector<double> m_scatterXData;
    QVector<double> m_scatterYData;
    XAxisMapping m_xAxisMapping;
    bool m_dataValid;
    QString m_xAxisLabel;
    QString m_yAxisLabel;
    AxisRangeMode m_xAxisRangeMode = AxisRangeMode::Auto;
    AxisRangeMode m_yAxisRangeMode = AxisRangeMode::Auto;
    LineStyle m_lineStyle = LineStyle::Line;
    ScaleType m_scaleType = ScaleType::Linear;
    double m_yScaleFactor = 1.0;
    double m_manualXMin = 0.0;
    double m_manualXMax = 100.0;
    double m_manualYMin = 0.0;
    double m_manualYMax = 100.0;

    QRubberBand *m_rubberBand = nullptr;
    QPoint m_rubberBandOrigin;
    bool m_userHasZoomed = false;
    std::function<void(QMenu *)> m_contextMenuExtender;
    //! 鼠标最后一次悬停的 x。数据刷新而鼠标未动时靠它重新取当前值
    double m_lastCursorX = 0.0;
    //! 光标当前是否还「在场」——鼠标进过画面且尚未离开
    bool m_cursorActive = false;
    int m_xCursorDecimals = 1;
    int m_yCursorDecimals = 0;
};

#endif // LINEVIEWWIDGET_H
