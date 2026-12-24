#include "ImageViewWidget.h"
#include <QVBoxLayout>
#include <QMouseEvent>
#include <QKeyEvent>
#include <QContextMenuEvent>
#include <QMenu>
#include <QAction>
#include <QtMath>
#include <QDebug>
#include <QFontMetricsF>
#include <QTimer>
#include <QToolTip>
#include <qpoint.h>
#include "../../Theme.h"
#include "../../qcustomplot.h"

namespace {
// Gradient thickness of the colour strip; kept in sync with setBarWidth() below.
constexpr int kColorBarWidth = 20;
// Never narrower than this, so the bar still reads as a bar on tiny fonts.
constexpr int kMinColorScaleWidth = 60;
// Minimum space reserved for tick labels and axis titles when the axes are
// shown. updatePlotGeometry() subtracts these before fitting the image aspect,
// so they have to be at least as large as the labels QCustomPlot draws;
// auto margins (left/bottom) are still enabled as a safety net for larger fonts.
constexpr int kAxesLeftMargin = 90;
constexpr int kAxesRightMargin = 25;
constexpr int kAxesTopMargin = 15;
constexpr int kAxesBottomMargin = 60;

/**
 * 十字线。图像可以换成 Hot / Cold / Jet 等任意色图，单色线一旦落在同色像素上就
 * 看不出来了，所以每条线画两遍：先用描边色铺一条更宽的实线，再叠上主色的虚线。
 * 描边与主色的亮度相反（亮绿配黑、暗绿配白），无论底图是亮是暗、是什么颜色，
 * 两道里总有一道能和它分开。
 *
 * 用子类而不是再建一个 QCPItemLine：一个十字线仍然只有两个 item，坐标、裁剪、
 * 增删逻辑都不用动。
 */
class CrosshairLine : public QCPItemLine
{
public:
    explicit CrosshairLine(QCustomPlot *plot)
        : QCPItemLine(plot)
    {
        setSelectable(false);
    }

    void setHaloPen(const QPen &pen) { mHaloPen = pen; }

protected:
    void draw(QCPPainter *painter) override
    {
        const QPen core = pen();
        if (mHaloPen.style() != Qt::NoPen) {
            // setPen() 只是赋值，不会触发 replot，所以可以在 draw 里来回换
            setPen(mHaloPen);
            QCPItemLine::draw(painter);
        }
        setPen(core);
        QCPItemLine::draw(painter);
    }

private:
    QPen mHaloPen;
};
} // namespace

ImageViewWidget::ImageViewWidget(QWidget *parent)
    : QWidget(parent)
    , m_plot(nullptr)
    , m_colorMap(nullptr)
    , m_colorScalePlot(nullptr)
    , m_colorScale(nullptr)
    , m_imageValid(false)
    , m_resizeTimer(new QTimer(this))
    , m_rubberBand(nullptr)
{
    m_plot = new QCustomPlot(this);
    m_rubberBand = new QRubberBand(QRubberBand::Rectangle, m_plot);

    m_plot->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
    m_plot->installEventFilter(this);

    m_colorScalePlot = new QCustomPlot(this);
    m_colorScalePlot->setVisible(true);

    connect(m_resizeTimer, &QTimer::timeout, this, &ImageViewWidget::onResizeTimeout);

    setupPlot();
    setupColorScalePlot();

    connect(Theme::instance(), &Theme::themeChanged, this, &ImageViewWidget::applyTheme);
    setFocusPolicy(Qt::StrongFocus);
}

ImageViewWidget::~ImageViewWidget() = default;

void ImageViewWidget::setupPlot()
{
    m_colorMap = new QCPColorMap(m_plot->xAxis, m_plot->yAxis);
    m_colorMap->setInterpolate(false);
    m_colorMap->setTightBoundary(false);

    applyColorMap();

    m_plot->xAxis->setLabel("X (pixels)");
    m_plot->yAxis->setLabel("Y (pixels)");
    m_plot->xAxis->setRange(0, 100);
    m_plot->yAxis->setRange(0, 100);
    m_plot->yAxis->setRangeReversed(true);

    m_plot->setInteractions(QCP::iSelectItems | QCP::iSelectPlottables);
    m_plot->setMouseTracking(true);
    m_plot->axisRect()->setAutoMargins(QCP::msNone);

    // m_plot->setOpenGl(true);
    m_plot->setNoAntialiasingOnDrag(true);

    m_axesVisible = false;
    m_plot->xAxis->setVisible(false);
    m_plot->yAxis->setVisible(false);
    m_plot->axisRect()->setMargins(QMargins(3, 3, 3, 3));

    m_plot->replot(QCustomPlot::rpQueuedReplot);
}

void ImageViewWidget::setupColorScalePlot()
{
    m_colorScalePlot->plotLayout()->clear();

    m_colorScale = new QCPColorScale(m_colorScalePlot);
    m_colorScale->setType(QCPAxis::atRight);
    m_colorScale->setMargins(QMargins(2, 2, 2, 2));
    m_colorScale->setBarWidth(kColorBarWidth);

    m_colorScalePlot->plotLayout()->addElement(0, 0, m_colorScale);
    m_colorScalePlot->plotLayout()->setRowSpacing(0);
    m_colorScalePlot->plotLayout()->setColumnSpacing(0);
    m_colorScalePlot->plotLayout()->setMargins(QMargins(0, 0, 0, 0));

    m_colorScale->setGradient(m_colorMap->gradient());
    m_colorScale->setDataRange(m_colorMap->dataRange());
    m_colorScale->setDataScaleType(m_colorMap->dataScaleType());

    applyTheme();
}

void ImageViewWidget::applyTheme()
{
    const Theme::PlotColors &c = Theme::instance()->plotColors();

    Theme::instance()->applyToPlot(m_plot);
    Theme::instance()->applyToPlot(m_colorScalePlot);

    // 色标有自己的内部轴，挂在 QCPColorScale 上而不是 plot->axisRect() 里，
    // applyToPlot 遍历不到，得单独上色，否则深色下刻度数字是黑底黑字
    if (m_colorScale) {
        QCPAxis *colorAxis = m_colorScale->axis();
        if (colorAxis) {
            colorAxis->setBasePen(QPen(c.axis));
            colorAxis->setTickPen(QPen(c.axis));
            colorAxis->setTickLabelColor(c.text);
        }
    }

    // 十字线是取色时现建的，主题变了得回头给已经画上的那些补一遍
    for (const auto &pair : m_crosshairs) {
        for (QCPItemLine *line : { pair.first, pair.second }) {
            line->setPen(crosshairPen());
            static_cast<CrosshairLine *>(line)->setHaloPen(crosshairHaloPen());
        }
    }

    m_plot->replot(QCustomPlot::rpQueuedReplot);
}

QPen ImageViewWidget::crosshairPen() const
{
    QPen pen(Theme::instance()->plotColors().crosshair);
    pen.setWidth(1);
    pen.setStyle(Qt::DashLine);
    return pen;
}

QPen ImageViewWidget::crosshairHaloPen() const
{
    QPen pen(Theme::instance()->plotColors().crosshairHalo);
    pen.setWidth(3); // 1 px 主线两侧各露 1 px
    // 节距要手动换算：Qt 的 dashPattern 以线宽为单位，直接沿用 Qt::DashLine 会让
    // 3 px 的描边节距变成主线的 3 倍，和主线错相，看着像两条不相干的线。
    // 这里把 1 px 的默认节距（4 实 2 空）按线宽折算，两道的虚实就对齐了。
    pen.setStyle(Qt::CustomDashLine);
    pen.setDashPattern({ 4.0 / 3.0, 2.0 / 3.0 });
    return pen;
}

void ImageViewWidget::setImage(const QImage &image)
{
    if (image.isNull()) {
        return;
    }

    m_originalImage = image;
    m_currentImage = image;
    m_imageValid = true;

    m_displayImage = QImage();

    updateDisplayData();

    updatePlotGeometry();

    if (!m_crosshairs.isEmpty()) {
        int x = static_cast<int>(m_currentCrosshairPos.x());
        int y = static_cast<int>(m_currentCrosshairPos.y());
        int value = pixelValue(x, y);
        emit crosshairMoved(QPointF(x, y), value);
    }

    // 放在 updatePlotGeometry() 之后：widgetToImageCoords() 依赖坐标轴，
    // 而坐标轴范围要先随新图定下来
    if (m_cursorActive) {
        updateCursorReadout(m_lastMousePos);
    }
}

void ImageViewWidget::updateColorMap(const QImage &image)
{
    if (image.isNull()) {
        return;
    }

    const int origWidth = m_originalImage.width();
    const int origHeight = m_originalImage.height();

    const int dataWidth = image.width();
    const int dataHeight = image.height();

    QCPRange keyRange;
    QCPRange valueRange;
    if (m_userHasZoomed) {
        keyRange = m_plot->xAxis->range();
        valueRange = m_plot->yAxis->range();
    } else {
        keyRange = QCPRange(0, origWidth);
        valueRange = QCPRange(0, origHeight);
    }

    QCPColorMapData *newMapData = new QCPColorMapData(dataWidth, dataHeight,
                                                       keyRange,
                                                       valueRange);

    if (image.format() == QImage::Format_Grayscale16) {
        for (int y = 0; y < dataHeight; ++y) {
            const quint16 *sourceLine = reinterpret_cast<const quint16 *>(
                image.constBits() + y * image.bytesPerLine());
            for (int x = 0; x < dataWidth; ++x) {
                newMapData->setCell(x, y, static_cast<double>(sourceLine[x]));
            }
        }
    } else {
        for (int y = 0; y < dataHeight; ++y) {
            for (int x = 0; x < dataWidth; ++x) {
                QRgb pixel = image.pixel(x, y);
                newMapData->setCell(x, y, static_cast<double>(qGray(pixel)));
            }
        }
    }

    m_colorMap->setData(newMapData, false);

    m_colorMap->rescaleDataRange();
    applyColorScaleMode();

    if (!m_userHasZoomed) {
        m_plot->xAxis->setRange(0, origWidth);
        m_plot->yAxis->setRange(0, origHeight);
    }
    m_plot->replot(QCustomPlot::rpQueuedReplot);
}

void ImageViewWidget::applyColorScaleMode()
{
    switch (m_intensityScaleType) {
        case IntensityScaleType::Linear:
            m_colorMap->setDataScaleType(QCPAxis::stLinear);
            break;
        case IntensityScaleType::Log:
            m_colorMap->setDataScaleType(QCPAxis::stLogarithmic);
            break;
    }

    switch (m_colorScaleMode) {
        case ColorScaleMode::Auto:
            m_colorMap->rescaleDataRange();
            break;
        case ColorScaleMode::Fixed8Bit:
            m_colorMap->setDataRange(QCPRange(0, 255));
            break;
        case ColorScaleMode::Fixed16Bit:
            m_colorMap->setDataRange(QCPRange(0, 65535));
            break;
    }

    if (m_colorScale) {
        m_colorScale->setDataRange(m_colorMap->dataRange());
        m_colorScale->setDataScaleType(m_colorMap->dataScaleType());
        if (m_colorScaleVisible) {
            m_colorScalePlot->replot(QCustomPlot::rpQueuedReplot);
        }
    }
}

void ImageViewWidget::setColorMap(ColorMap map)
{
    if (m_colorMapPreset == map) {
        return;
    }

    m_colorMapPreset = map;

    if (m_imageValid && !m_currentImage.isNull()) {
        applyColorMap();
        m_plot->replot(QCustomPlot::rpQueuedReplot);
    }
}

void ImageViewWidget::applyColorMap()
{
    static const QCPColorGradient::GradientPreset presets[] = {
        QCPColorGradient::gpGrayscale,
        QCPColorGradient::gpHot,
        QCPColorGradient::gpCold,
        QCPColorGradient::gpNight,
        QCPColorGradient::gpCandy,
        QCPColorGradient::gpGeography,
        QCPColorGradient::gpIon,
        QCPColorGradient::gpThermal,
        QCPColorGradient::gpPolar,
        QCPColorGradient::gpSpectrum,
        QCPColorGradient::gpJet
    };

    int index = static_cast<int>(m_colorMapPreset);
    if (index >= 0 && index < static_cast<int>(sizeof(presets) / sizeof(presets[0]))) {
        QCPColorGradient gradient(presets[index]);
        m_colorMap->setGradient(gradient);
        if (m_colorScale) {
            m_colorScale->setGradient(gradient);
            if (m_colorScaleVisible) {
                m_colorScalePlot->replot(QCustomPlot::rpQueuedReplot);
            }
        }
    }
}

void ImageViewWidget::setFitMode(FitMode mode)
{
    if (m_fitMode == mode) {
        return;
    }

    m_fitMode = mode;

    if (m_imageValid && !m_originalImage.isNull()) {
        updatePlotGeometry();
        m_plot->replot(QCustomPlot::rpQueuedReplot);
    }
}

void ImageViewWidget::setColorScaleMode(ColorScaleMode mode)
{
    if (m_colorScaleMode == mode) {
        return;
    }

    m_colorScaleMode = mode;

    if (m_imageValid && !m_currentImage.isNull()) {
        applyColorScaleMode();
        m_plot->replot(QCustomPlot::rpQueuedReplot);
    }
}

void ImageViewWidget::setIntensityScaleType(IntensityScaleType type)
{
    if (m_intensityScaleType == type) {
        return;
    }

    m_intensityScaleType = type;

    if (m_imageValid && !m_currentImage.isNull()) {
        applyColorScaleMode();
        m_plot->replot(QCustomPlot::rpQueuedReplot);
    }
}

void ImageViewWidget::setAxesVisible(bool visible)
{
    if (m_axesVisible == visible) {
        return;
    }

    m_axesVisible = visible;
    m_plot->xAxis->setVisible(visible);
    m_plot->yAxis->setVisible(visible);

    // 边距和等比例缩放都交给 updatePlotGeometry()：在这里单独设一次边距会把
    // 图像比例改掉，而下一次 resize 又会把坐标轴需要的边距覆盖成对称居中边距
    updatePlotGeometry();
    m_plot->replot(QCustomPlot::rpQueuedReplot);
}

void ImageViewWidget::setColorScaleVisible(bool visible)
{
    if (m_colorScaleVisible == visible) {
        return;
    }

    m_colorScaleVisible = visible;

    m_colorScalePlot->setVisible(visible);

    updatePlotGeometry();

    if (m_colorScale && m_imageValid) {
        m_colorScalePlot->replot(QCustomPlot::rpQueuedReplot);
    }
    if (m_imageValid && !m_currentImage.isNull()) {
        m_plot->replot(QCustomPlot::rpQueuedReplot);
    }
}

QImage ImageViewWidget::image() const
{
    return m_currentImage;
}

bool ImageViewWidget::hasImage() const
{
    return m_imageValid && !m_originalImage.isNull();
}

QList<QPointF> ImageViewWidget::crosshairPositions() const
{
    QList<QPointF> positions;
    if (!m_crosshairs.isEmpty()) {
        positions.append(m_currentCrosshairPos);
    }
    return positions;
}

int ImageViewWidget::crosshairCount() const
{
    return m_crosshairs.size();
}

void ImageViewWidget::clearCrosshairs()
{
    for (auto &pair : m_crosshairs) {
        m_plot->removeItem(pair.first);
        m_plot->removeItem(pair.second);
    }
    m_crosshairs.clear();
    m_currentCrosshairPos = QPointF();
    m_plot->replot(QCustomPlot::rpQueuedReplot);

    emit crosshairsCleared();
}

void ImageViewWidget::addCrosshair(int x, int y)
{
    if (!m_imageValid || m_originalImage.isNull()) {
        return;
    }

    clearCrosshairs();

    const QPen pen = crosshairPen();
    const QPen haloPen = crosshairHaloPen();

    auto *verticalLine = new CrosshairLine(m_plot);
    verticalLine->setPen(pen);
    verticalLine->setHaloPen(haloPen);
    verticalLine->start->setCoords(x + 0.5, 0);
    verticalLine->end->setCoords(x + 0.5, m_originalImage.height());

    auto *horizontalLine = new CrosshairLine(m_plot);
    horizontalLine->setPen(pen);
    horizontalLine->setHaloPen(haloPen);
    horizontalLine->start->setCoords(0, y + 0.5);
    horizontalLine->end->setCoords(m_originalImage.width(), y + 0.5);

    m_crosshairs.append(qMakePair(verticalLine, horizontalLine));
    m_currentCrosshairPos = QPointF(x, y);
    m_plot->replot(QCustomPlot::rpQueuedReplot);

    int value = pixelValue(x, y);
    emit crosshairMoved(QPointF(x, y), value);
}

void ImageViewWidget::mousePressEvent(QMouseEvent *event)
{
    QWidget::mousePressEvent(event);
}

void ImageViewWidget::mouseMoveEvent(QMouseEvent *event)
{
    if (!m_imageValid || m_originalImage.isNull()) {
        QWidget::mouseMoveEvent(event);
        return;
    }

    m_lastMousePos = event->pos();
    updateCursorReadout(event->pos());

    QWidget::mouseMoveEvent(event);
}

// 读数只由两样东西决定：鼠标停在哪、当前这一帧该点的像素值。
// 抽出来是因为 setImage() 每来一帧也要走一遍——鼠标不动时，
// 挂在屏幕上的 tooltip 得跟着新数据换数字，否则 live 模式下读到的是上一帧的值
void ImageViewWidget::updateCursorReadout(const QPoint &widgetPos)
{
    QPointF imageCoords = widgetToImageCoords(widgetPos.x(), widgetPos.y());
    int x = static_cast<int>(imageCoords.x());
    int y = static_cast<int>(imageCoords.y());

    if (x < 0 || x >= m_originalImage.width() ||
        y < 0 || y >= m_originalImage.height()) {
        m_cursorActive = false;
        setToolTip(QString());
        return;
    }

    m_cursorActive = true;

    int value = pixelValue(x, y);

    QString tooltip = QString("X: %1, Y: %2, Value: %3")
                      .arg(x)
                      .arg(y)
                      .arg(value);

    setToolTip(tooltip);

    // 关键点：setToolTip() 只改属性，屏幕上已经弹出来的那条不会重画，
    // 数字会一直停在旧值上。重新 showText() 一次才会换字；
    // 实测不需要先 hideText()，所以不会出现消失再出现的闪烁。
    // 只有真显示着的时候才重弹，否则会把用户还没等出来的那条提前按出来
    if (QToolTip::isVisible()) {
        QToolTip::showText(mapToGlobal(widgetPos), tooltip, this);
    }

    emit pixelInfo(x, y, value);
}

void ImageViewWidget::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Space && !event->isAutoRepeat()) {
        resetZoomToFit();
        event->accept();
        return;
    }

    if (!m_imageValid || m_originalImage.isNull()) {
        QWidget::keyPressEvent(event);
        return;
    }

    if (m_crosshairs.isEmpty()) {
        QWidget::keyPressEvent(event);
        return;
    }

    int x = static_cast<int>(m_currentCrosshairPos.x());
    int y = static_cast<int>(m_currentCrosshairPos.y());

    switch (event->key()) {
        case Qt::Key_Up:
            y -= 1;
            break;
        case Qt::Key_Down:
            y += 1;
            break;
        case Qt::Key_Left:
            x -= 1;
            break;
        case Qt::Key_Right:
            x += 1;
            break;
        default:
            QWidget::keyPressEvent(event);
            return;
    }

    if (x < 0) x = 0;
    if (y < 0) y = 0;
    if (x >= m_originalImage.width()) x = m_originalImage.width() - 1;
    if (y >= m_originalImage.height()) y = m_originalImage.height() - 1;

    auto &pair = m_crosshairs.first();
    pair.first->start->setCoords(x + 0.5, 0);
    pair.first->end->setCoords(x + 0.5, m_originalImage.height());
    pair.second->start->setCoords(0, y + 0.5);
    pair.second->end->setCoords(m_originalImage.width(), y + 0.5);

    m_currentCrosshairPos = QPointF(x, y);
    m_plot->replot(QCustomPlot::rpQueuedReplot);

    int value = pixelValue(x, y);
    emit crosshairMoved(QPointF(x, y), value);

    event->accept();
}

void ImageViewWidget::leaveEvent(QEvent *event)
{
    m_cursorActive = false;
    m_lastMousePos = QPoint(-1, -1);
    setToolTip(QString());
    QWidget::leaveEvent(event);
}

void ImageViewWidget::resizeEvent(QResizeEvent *event)
{
    if (m_plot) {
        QTimer::singleShot(0, this, [this]() {
            updatePlotGeometry();
        });
    }

    if (event) {
        if (m_resizeTimer->isActive()) {
            m_resizeTimer->stop();
        }
        m_resizeTimer->setSingleShot(true);
        m_resizeTimer->start(100);
    }

    QWidget::resizeEvent(event);
}

void ImageViewWidget::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    QTimer::singleShot(0, this, [this]() {
        updatePlotGeometry();
        update();
        m_plot->replot();
        qApp->processEvents();
        updateDisplayData();
    });
    m_resizeTimer->start(50);
}

int ImageViewWidget::computeColorScaleWidth()
{
    QCPAxis *axis = m_colorScale ? m_colorScale->axis() : nullptr;
    if (!axis) {
        return kMinColorScaleWidth;
    }

    // QCustomPlot gives the tick labels their room before the gradient gets any,
    // so a fixed strip width collapses to a line as soon as the labels outgrow
    // it. Size the strip from the widest label the axis can produce over the
    // current range; erring wide only costs a few pixels of image area.
    // The ticker labels with round values, so the integer form of the range
    // bound bounds the label width; below 1 a decimal point can appear.
    const QFontMetricsF fm(axis->tickLabelFont());
    const QCPRange range = axis->range();
    const double magnitude = qMax(qAbs(range.lower), qAbs(range.upper));
    const int decimals = (magnitude < 10.0) ? 1 : 0;
    const int widestLabel = qCeil(
        fm.horizontalAdvance(QString::number(magnitude, 'f', decimals)));

    const QMargins margins = m_colorScale->margins();
    const int width = margins.left() + margins.right()
                    + kColorBarWidth
                    + axis->tickLengthIn()
                    + axis->tickLabelPadding()
                    + axis->padding()
                    + widestLabel
                    + 4; // tick labels overhang the plot area slightly

    return qMax(width, kMinColorScaleWidth);
}

void ImageViewWidget::updatePlotGeometry()
{
    if (!m_plot) {
        return;
    }

    QSize availableSize = size();
    if (availableSize.width() <= 0 || availableSize.height() <= 0) {
        return;
    }

    int colorScaleW = 0;
    if (m_colorScalePlot && m_colorScaleVisible) {
        colorScaleW = computeColorScaleWidth();
    }

    int imageW = availableSize.width() - colorScaleW;
    if (imageW <= 0) imageW = 1;

    m_plot->setGeometry(0, 0, imageW, availableSize.height());

    if (m_colorScalePlot && m_colorScaleVisible) {
        m_colorScalePlot->setGeometry(imageW, 0, colorScaleW, availableSize.height());
    }

    // 显示坐标轴时刻度数字和轴标题要占用绘图区边缘；等比例缩放只能在扣掉
    // 这部分之后的区域里做，否则轴会被挤到窗口外。左/下再启用 QCP 自动边距，
    // 字体变大时由它兜底；minimumMargins 保证不会把这里算的居中留白压掉。
    const QCP::MarginSides autoMargins =
        m_axesVisible ? (QCP::msLeft | QCP::msBottom) : QCP::msNone;
    m_plot->axisRect()->setAutoMargins(autoMargins);

    const int axisLeft = m_axesVisible ? kAxesLeftMargin : 0;
    const int axisRight = m_axesVisible ? kAxesRightMargin : 0;
    const int axisTop = m_axesVisible ? kAxesTopMargin : 0;
    const int axisBottom = m_axesVisible ? kAxesBottomMargin : 0;

    if (m_fitMode == FitMode::FillWindow) {
        const QMargins margins(axisLeft, axisTop, axisRight, axisBottom);
        m_plot->axisRect()->setMargins(margins);
        m_plot->axisRect()->setMinimumMargins(margins);
        m_plot->axisRect()->setMinimumSize(0, 0);
        m_plot->axisRect()->setMaximumSize(QWIDGETSIZE_MAX, QWIDGETSIZE_MAX);
        return;
    }

    const int innerWidth = qMax(1, imageW - axisLeft - axisRight);
    const int innerHeight = qMax(1, availableSize.height() - axisTop - axisBottom);

    double xRange = m_plot->xAxis->range().upper - m_plot->xAxis->range().lower;
    double yRange = m_plot->yAxis->range().upper - m_plot->yAxis->range().lower;
    double currentAspect = (yRange > 0) ? (xRange / yRange) : 1.0;

    int plotWidth, plotHeight;
    if (currentAspect > static_cast<double>(innerWidth) / innerHeight) {
        plotWidth = innerWidth;
        plotHeight = qMax(1, static_cast<int>(innerWidth / currentAspect));
    } else {
        plotHeight = innerHeight;
        plotWidth = qMax(1, static_cast<int>(innerHeight * currentAspect));
    }

    int hmargin = qMax(0, (innerWidth - plotWidth) / 2);
    int vmargin = qMax(0, (innerHeight - plotHeight) / 2);

    const QMargins margins(axisLeft + hmargin, axisTop + vmargin,
                           axisRight + hmargin, axisBottom + vmargin);
    m_plot->axisRect()->setMargins(margins);
    m_plot->axisRect()->setMinimumMargins(margins);
    m_plot->axisRect()->setMinimumSize(0, 0);
    m_plot->axisRect()->setMaximumSize(QWIDGETSIZE_MAX, QWIDGETSIZE_MAX);
}

void ImageViewWidget::onResizeTimeout()
{
    updatePlotGeometry();
    update();
    m_plot->replot();
    qApp->processEvents();
    QSize currentSize = QSize(m_plot->axisRect()->width(), m_plot->axisRect()->height());

    if (currentSize != m_lastViewportSize) {
        m_lastViewportSize = currentSize;
        updateDisplayData();
    }
}

bool ImageViewWidget::eventFilter(QObject *obj, QEvent *event)
{
    if (obj == m_plot) {
        if (event->type() == QEvent::KeyPress) {
            auto *ke = static_cast<QKeyEvent *>(event);
            if (ke->key() == Qt::Key_Space && !ke->isAutoRepeat()) {
                resetZoomToFit();
                ke->accept();
                return true;
            }
        } else if (event->type() == QEvent::MouseButtonPress) {
            auto *me = static_cast<QMouseEvent *>(event);
            if (me->button() == Qt::LeftButton) {
                if (me->modifiers() & Qt::ControlModifier) {
                    QPointF imageCoords = widgetToImageCoords(me->pos().x(), me->pos().y());
                    addCrosshair(imageCoords.x(), imageCoords.y());
                } else {
                    QRect axisRect = m_plot->axisRect()->rect();
                    if (axisRect.contains(me->pos())) {
                        m_rubberBandOrigin = me->pos();
                        m_rubberBand->setGeometry(QRect(m_rubberBandOrigin, QSize()));
                        m_rubberBand->show();
                    }
                }
                return true;
            }
        } else if (event->type() == QEvent::ContextMenu) {
            auto *ce = static_cast<QContextMenuEvent *>(event);
            // Ctrl+右键仍是「删掉十字线」的快捷操作；普通右键弹出菜单，
            // 让只有鼠标的用户也能增删十字线、看 profile
            if (ce->modifiers() & Qt::ControlModifier) {
                clearCrosshairs();
            } else {
                showContextMenu(ce->pos());
            }
            return true;
        } else if (event->type() == QEvent::MouseMove) {
            auto *me = static_cast<QMouseEvent *>(event);
            if (m_rubberBand->isVisible()) {
                m_rubberBand->setGeometry(QRect(m_rubberBandOrigin, me->pos()).normalized());
                return true;
            }
            mouseMoveEvent(me);
            return true;
        } else if (event->type() == QEvent::MouseButtonRelease) {
            auto *me = static_cast<QMouseEvent *>(event);
            if (m_rubberBand->isVisible()) {
                m_rubberBand->hide();
                if (me->button() == Qt::LeftButton) {
                    if (m_imageValid && !m_originalImage.isNull()) {
                        QRectF selectionRect = QRectF(m_rubberBandOrigin, me->pos()).normalized();

                        // 选框拖到图像外面时，pixelToCoord 会沿直线外推，给出一个越界的坐标。
                        // 越界的轴范围会让读数和画面对不上：裁剪出来的图像照旧被拉伸铺满绘图区，
                        // 看着像一次正常缩放，但十字线和 tooltip 都得多带上那一段根本不存在的空白。
                        // 所以先和图像边界求交，越界部分直接丢掉。
                        const double maxX = m_originalImage.width();
                        const double maxY = m_originalImage.height();

                        double x1 = qBound(0.0, m_plot->xAxis->pixelToCoord(selectionRect.left()), maxX);
                        double x2 = qBound(0.0, m_plot->xAxis->pixelToCoord(selectionRect.right()), maxX);
                        double y1 = qBound(0.0, m_plot->yAxis->pixelToCoord(selectionRect.top()), maxY);
                        double y2 = qBound(0.0, m_plot->yAxis->pixelToCoord(selectionRect.bottom()), maxY);
                        if (x2 < x1) qSwap(x1, x2);
                        if (y2 < y1) qSwap(y1, y2);

                        if (x2 > x1 && y2 > y1) {
                            m_plot->xAxis->setRange(x1, x2);
                            m_plot->yAxis->setRange(y1, y2);
                            m_plot->replot(QCustomPlot::rpQueuedReplot);
                            updatePlotGeometry();
                            m_userHasZoomed = true;
                            updateDisplayData();
                        }
                    }
                }
                return true;
            }
        } else if (event->type() == QEvent::Leave) {
            leaveEvent(event);
            return true;
        }
    }
    return QWidget::eventFilter(obj, event);
}

int ImageViewWidget::pixelValue(int x, int y) const
{
    if (!m_imageValid || m_originalImage.isNull()) {
        return 0;
    }

    if (x < 0 || x >= m_originalImage.width() ||
        y < 0 || y >= m_originalImage.height()) {
        return 0;
    }

    if (m_originalImage.format() == QImage::Format_Grayscale16) {
        const uchar *bits = m_originalImage.constBits();
        const ushort *gray16 = reinterpret_cast<const ushort *>(bits + y * m_originalImage.bytesPerLine());
        return static_cast<int>(gray16[x]);
    } else {
        QRgb pixel = m_originalImage.pixel(x, y);
        return qGray(pixel);
    }
}

QPointF ImageViewWidget::widgetToImageCoords(int widgetX, int widgetY) const
{
    if (!m_plot) {
        return QPointF(0, 0);
    }

    double x = m_plot->xAxis->pixelToCoord(widgetX);
    double y = m_plot->yAxis->pixelToCoord(widgetY);

    return QPointF(x, y);
}

// 右键菜单要把「鼠标在哪」变成一个确定的像素。widgetToImageCoords() 对
// 绘图区外的点会沿直线外推，这里把结果夹回图像内；insideImage 额外告诉
// 调用方该点原本是否真的落在图像上——按比例居中时绘图区两侧有留白，
// 那里没有像素可读，菜单项应当置灰而不是悄悄落到最近的边缘
QPoint ImageViewWidget::imagePixelAt(const QPoint &widgetPos, bool *insideImage) const
{
    if (insideImage) {
        *insideImage = false;
    }

    if (!m_imageValid || m_originalImage.isNull() || !m_plot) {
        return QPoint(0, 0);
    }

    if (insideImage) {
        *insideImage = m_plot->axisRect()->rect().contains(widgetPos);
    }

    const QPointF coords = widgetToImageCoords(widgetPos.x(), widgetPos.y());
    const int x = qBound(0, static_cast<int>(qFloor(coords.x())), m_originalImage.width() - 1);
    const int y = qBound(0, static_cast<int>(qFloor(coords.y())), m_originalImage.height() - 1);
    return QPoint(x, y);
}

void ImageViewWidget::setContextMenuExtender(const std::function<void(QMenu *)> &extender)
{
    m_contextMenuExtender = extender;
}

QMenu *ImageViewWidget::createContextMenu(const QPoint &widgetPos)
{
    auto *menu = new QMenu(this);
    menu->setObjectName(QStringLiteral("imageContextMenu"));
    const bool hasImage = m_imageValid && !m_originalImage.isNull();

    bool insideImage = false;
    const QPoint pixel = imagePixelAt(widgetPos, &insideImage);

    QAction *addAction = menu->addAction(tr("Add crosshair at mouse"));
    addAction->setObjectName(QStringLiteral("contextActionAddCrosshair"));
    addAction->setEnabled(hasImage && insideImage);
    connect(addAction, &QAction::triggered, this, [this, pixel]() {
        addCrosshair(pixel.x(), pixel.y());
    });

    QAction *removeAction = menu->addAction(tr("Remove crosshair"));
    removeAction->setObjectName(QStringLiteral("contextActionRemoveCrosshair"));
    removeAction->setEnabled(!m_crosshairs.isEmpty());
    connect(removeAction, &QAction::triggered, this, &ImageViewWidget::clearCrosshairs);

    QMenu *profileMenu = menu->addMenu(tr("View profile"));
    profileMenu->setObjectName(QStringLiteral("contextMenuProfile"));

    QAction *profileAtMouse = profileMenu->addAction(tr("At mouse"));
    profileAtMouse->setObjectName(QStringLiteral("contextActionProfileAtMouse"));
    profileAtMouse->setEnabled(hasImage && insideImage);
    connect(profileAtMouse, &QAction::triggered, this, [this, pixel]() {
        // 「在鼠标位置放置 crosshair 并显示 profile」：先落十字线，
        // 再让 MainWindow 按同一个坐标打开/刷新 Profile 窗口
        addCrosshair(pixel.x(), pixel.y());
        emit profileRequested(QPointF(pixel));
    });

    QAction *profileAtCrosshair = profileMenu->addAction(tr("At crosshair"));
    profileAtCrosshair->setObjectName(QStringLiteral("contextActionProfileAtCrosshair"));
    profileAtCrosshair->setEnabled(!m_crosshairs.isEmpty());
    connect(profileAtCrosshair, &QAction::triggered, this, [this]() {
        emit profileRequested(m_currentCrosshairPos);
    });

    // 主窗口在这里追加与主菜单一致的 View 子菜单
    if (m_contextMenuExtender) {
        m_contextMenuExtender(menu);
    }

    // 右键原本直接复位缩放。现在让位给菜单，这个常用操作收成菜单最后一项，
    // 纯鼠标用户仍然找得到
    menu->addSeparator();
    QAction *resetZoomAction = menu->addAction(tr("Reset zoom to fit"));
    resetZoomAction->setObjectName(QStringLiteral("contextActionResetZoom"));
    resetZoomAction->setEnabled(hasImage);
    connect(resetZoomAction, &QAction::triggered, this, &ImageViewWidget::resetZoomToFit);

    menu->setAttribute(Qt::WA_DeleteOnClose);
    return menu;
}

void ImageViewWidget::showContextMenu(const QPoint &widgetPos)
{
    QMenu *menu = createContextMenu(widgetPos);
    menu->popup(m_plot->mapToGlobal(widgetPos));
}

void ImageViewWidget::calculateDownsampleFactors()
{
    if (!m_imageValid || m_originalImage.isNull()) {
        m_downsampleX = 1;
        m_downsampleY = 1;
        return;
    }

    int viewWidth = m_plot->axisRect()->width();
    int viewHeight = m_plot->axisRect()->height();

    if (viewWidth <= 0 || viewHeight <= 0) {
        viewWidth = m_plot->width() - 100;
        viewHeight = m_plot->height() - 70;
    }

    if (viewWidth <= 0 || viewHeight <= 0) {
        m_downsampleX = 1;
        m_downsampleY = 1;
        return;
    }

    int imgWidth = m_originalImage.width();
    int imgHeight = m_originalImage.height();

    m_downsampleX = qMax(1, imgWidth / (viewWidth));
    m_downsampleY = qMax(1, imgHeight / (viewHeight));
}

QImage ImageViewWidget::downsampleImage(const QImage &source, int factorX, int factorY)
{
    if (factorX <= 1 && factorY <= 1) {
        return source;
    }

    int newWidth = source.width() / factorX;
    int newHeight = source.height() / factorY;

    if (newWidth <= 0) newWidth = 1;
    if (newHeight <= 0) newHeight = 1;

    return source.scaled(newWidth, newHeight, Qt::KeepAspectRatio, Qt::FastTransformation);
}

void ImageViewWidget::updateDisplayData()
{
    if (!m_imageValid || m_originalImage.isNull()) {
        return;
    }

    m_originalPixelCount = m_originalImage.width() * m_originalImage.height();

    if (m_userHasZoomed) {
        QCPRange xRange = m_plot->xAxis->range();
        QCPRange yRange = m_plot->yAxis->range();

        // 下面这层 qMax/qMin 依赖一个前提：轴范围本身已经落在图像内（eventFilter()
        // 里的选框会先和图像边界求交）。否则裁剪出的数据就比 updateColorMap() 拿去
        // 当作 key/value 范围的轴范围小，两者对不上，读数会整体偏掉。
        int x0 = qMax(0, static_cast<int>(qFloor(xRange.lower)));
        int y0 = qMax(0, static_cast<int>(qFloor(yRange.lower)));
        int x1 = qMin(m_originalImage.width(), static_cast<int>(qCeil(xRange.upper)));
        int y1 = qMin(m_originalImage.height(), static_cast<int>(qCeil(yRange.upper)));

        int cropW = x1 - x0;
        int cropH = y1 - y0;
        if (cropW <= 0 || cropH <= 0) {
            return;
        }

        QImage crop = m_originalImage.copy(x0, y0, cropW, cropH);

        int viewWidth = m_plot->axisRect()->width();
        int viewHeight = m_plot->axisRect()->height();
        if (viewWidth <= 0 || viewHeight <= 0) {
            viewWidth = m_plot->width() - 100;
            viewHeight = m_plot->height() - 70;
        }
        if (viewWidth <= 0) viewWidth = 600;
        if (viewHeight <= 0) viewHeight = 400;

        // 这一段降采样没有开关，也不该有：放大之后要画的正是这块裁剪区，
        // 它比视口大时 QCPColorMap 根本画不动，只能减。整幅图的降采样同样如此。
        int factorX = qMax(1, cropW / viewWidth);
        int factorY = qMax(1, cropH / viewHeight);

        m_displayImage = downsampleImage(crop, factorX, factorY);
        m_displayPixelCount = m_displayImage.width() * m_displayImage.height();

        updateColorMap(m_displayImage);
        return;
    }

    int prevDownsampleX = m_downsampleX;
    int prevDownsampleY = m_downsampleY;

    calculateDownsampleFactors();

    if (prevDownsampleX == m_downsampleX &&
        prevDownsampleY == m_downsampleY &&
        !m_displayImage.isNull()) {
        return;
    }

    m_displayImage = downsampleImage(m_originalImage, m_downsampleX, m_downsampleY);
    m_displayPixelCount = m_displayImage.width() * m_displayImage.height();

    updateColorMap(m_displayImage);
}

QVector<double> ImageViewWidget::extractRowAsVector(int y) const
{
    QVector<double> data;
    if (!m_imageValid || m_originalImage.isNull()) {
        return data;
    }

    if (y < 0 || y >= m_originalImage.height()) {
        return data;
    }

    int width = m_originalImage.width();
    data.reserve(width);

    if (m_originalImage.format() == QImage::Format_Grayscale16) {
        const uchar *bits = m_originalImage.constBits();
        const ushort *gray16 = reinterpret_cast<const ushort *>(bits + y * m_originalImage.bytesPerLine());
        for (int x = 0; x < width; ++x) {
            data.append(static_cast<double>(gray16[x]));
        }
    } else if (m_originalImage.format() == QImage::Format_Grayscale8) {
        const uchar *gray8 = m_originalImage.constBits() + y * m_originalImage.bytesPerLine();
        for (int x = 0; x < width; ++x) {
            data.append(static_cast<double>(gray8[x]));
        }
    } else {
        for (int x = 0; x < width; ++x) {
            QRgb pixel = m_originalImage.pixel(x, y);
            data.append(static_cast<double>(qGray(pixel)));
        }
    }

    return data;
}

void ImageViewWidget::resetZoomToFit()
{
    if (!m_imageValid || m_originalImage.isNull()) {
        return;
    }

    m_userHasZoomed = false;
    m_displayImage = QImage();
    m_plot->xAxis->setRange(0, m_originalImage.width());
    m_plot->yAxis->setRange(0, m_originalImage.height());
    updatePlotGeometry();
    updateDisplayData();
}

QVector<double> ImageViewWidget::extractColumnAsVector(int x) const
{
    QVector<double> data;
    if (!m_imageValid || m_originalImage.isNull()) {
        return data;
    }

    if (x < 0 || x >= m_originalImage.width()) {
        return data;
    }

    int height = m_originalImage.height();
    data.reserve(height);

    if (m_originalImage.format() == QImage::Format_Grayscale16) {
        const uchar *bits = m_originalImage.constBits();
        const ushort *gray16 = reinterpret_cast<const ushort *>(bits);
        for (int y = 0; y < height; ++y) {
            data.append(static_cast<double>(gray16[y * m_originalImage.bytesPerLine() / 2 + x]));
        }
    } else if (m_originalImage.format() == QImage::Format_Grayscale8) {
        const uchar *gray8 = m_originalImage.constBits();
        for (int y = 0; y < height; ++y) {
            data.append(static_cast<double>(gray8[y * m_originalImage.bytesPerLine() + x]));
        }
    } else {
        for (int y = 0; y < height; ++y) {
            QRgb pixel = m_originalImage.pixel(x, y);
            data.append(static_cast<double>(qGray(pixel)));
        }
    }

    return data;
}