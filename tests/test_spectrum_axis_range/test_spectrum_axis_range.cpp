#include <QAction>
#include <QContextMenuEvent>
#include <QCoreApplication>
#include <QMenu>
#include <QObject>
#include <QTest>
#include <QVector>
#include <QtMath>
#include "LineViewWidget.h"

class TestSpectrumAxisRange : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase() {}
    void cleanupTestCase() {}
    void init() {}
    void cleanup() {}

    void test_default_modes_are_auto()
    {
        LineViewWidget widget;
        widget.resize(800, 600);

        QVector<double> x(100), y(100);
        for (int i = 0; i < 100; ++i) {
            x[i] = i;
            y[i] = i * 10.0;
        }
        widget.setData(x, y);

        QCOMPARE(widget.xAxisRangeMode(), LineViewWidget::AxisRangeMode::Auto);
        QCOMPARE(widget.yAxisRangeMode(), LineViewWidget::AxisRangeMode::Auto);

        const double expXMin = 0.0 - 99.0 * 0.02;
        const double expXMax = 99.0 + 99.0 * 0.02;
        const double expYMin = 0.0 - 990.0 * 0.02;
        const double expYMax = 990.0 + 990.0 * 0.02;
        QVERIFY(qAbs(widget.currentXMin() - expXMin) < 0.5);
        QVERIFY(qAbs(widget.currentXMax() - expXMax) < 0.5);
        QVERIFY(qAbs(widget.currentYMin() - expYMin) < 0.5);
        QVERIFY(qAbs(widget.currentYMax() - expYMax) < 0.5);
    }

    void test_manual_x_range_applies()
    {
        LineViewWidget widget;
        widget.resize(800, 600);

        QVector<double> x(100), y(100);
        for (int i = 0; i < 100; ++i) {
            x[i] = i;
            y[i] = i;
        }
        widget.setData(x, y);

        widget.setXAxisRangeMode(LineViewWidget::AxisRangeMode::Manual);
        widget.setManualXRange(10.0, 50.0);

        QCOMPARE(widget.currentXMin(), 10.0);
        QCOMPARE(widget.currentXMax(), 50.0);
        const double expYMin = 0.0 - 99.0 * 0.02;
        const double expYMax = 99.0 + 99.0 * 0.02;
        QVERIFY(qAbs(widget.currentYMin() - expYMin) < 0.5);
        QVERIFY(qAbs(widget.currentYMax() - expYMax) < 0.5);
    }

    void test_manual_y_range_applies()
    {
        LineViewWidget widget;
        widget.resize(800, 600);

        QVector<double> x(100), y(100);
        for (int i = 0; i < 100; ++i) {
            x[i] = i;
            y[i] = i;
        }
        widget.setData(x, y);

        widget.setYAxisRangeMode(LineViewWidget::AxisRangeMode::Manual);
        widget.setManualYRange(0.0, 1000.0);

        QCOMPARE(widget.currentYMin(), 0.0);
        QCOMPARE(widget.currentYMax(), 1000.0);
        const double expXMin = 0.0 - 99.0 * 0.02;
        const double expXMax = 99.0 + 99.0 * 0.02;
        QVERIFY(qAbs(widget.currentXMin() - expXMin) < 0.5);
        QVERIFY(qAbs(widget.currentXMax() - expXMax) < 0.5);
    }

    void test_right_click_resets_manual()
    {
        LineViewWidget widget;
        widget.resize(800, 600);

        QVector<double> x(100), y(100);
        for (int i = 0; i < 100; ++i) {
            x[i] = i;
            y[i] = i;
        }
        widget.setData(x, y);

        widget.setXAxisRangeMode(LineViewWidget::AxisRangeMode::Manual);
        widget.setYAxisRangeMode(LineViewWidget::AxisRangeMode::Manual);
        widget.setManualXRange(20.0, 80.0);
        widget.setManualYRange(-5.0, 50.0);

        widget.setZoomedForTest(true);
        widget.resetZoom();

        QCOMPARE(widget.currentXMin(), 20.0);
        QCOMPARE(widget.currentXMax(), 80.0);
        QCOMPARE(widget.currentYMin(), -5.0);
        QCOMPARE(widget.currentYMax(), 50.0);
    }

    void test_right_click_resets_auto_to_data_bounds()
    {
        LineViewWidget widget;
        widget.resize(800, 600);

        QVector<double> x(100), y(100);
        for (int i = 0; i < 100; ++i) {
            x[i] = i;
            y[i] = i;
        }
        widget.setData(x, y);

        widget.setManualXRange(20.0, 80.0);
        widget.setManualYRange(-5.0, 50.0);
        widget.setXAxisRangeMode(LineViewWidget::AxisRangeMode::Manual);
        widget.setYAxisRangeMode(LineViewWidget::AxisRangeMode::Manual);

        widget.setZoomedForTest(true);

        widget.setXAxisRangeMode(LineViewWidget::AxisRangeMode::Auto);
        widget.setYAxisRangeMode(LineViewWidget::AxisRangeMode::Auto);

        widget.resetZoom();

        const double expXMin = 0.0 - 99.0 * 0.02;
        const double expXMax = 99.0 + 99.0 * 0.02;
        const double expYMin = 0.0 - 99.0 * 0.02;
        const double expYMax = 99.0 + 99.0 * 0.02;
        QVERIFY(qAbs(widget.currentXMin() - expXMin) < 0.5);
        QVERIFY(qAbs(widget.currentXMax() - expXMax) < 0.5);
        QVERIFY(qAbs(widget.currentYMin() - expYMin) < 0.5);
        QVERIFY(qAbs(widget.currentYMax() - expYMax) < 0.5);
    }

    void test_right_click_mixed_modes()
    {
        LineViewWidget widget;
        widget.resize(800, 600);

        QVector<double> x(100), y(100);
        for (int i = 0; i < 100; ++i) {
            x[i] = i;
            y[i] = i;
        }
        widget.setData(x, y);

        widget.setXAxisRangeMode(LineViewWidget::AxisRangeMode::Manual);
        widget.setYAxisRangeMode(LineViewWidget::AxisRangeMode::Auto);
        widget.setManualXRange(10.0, 90.0);

        widget.setZoomedForTest(true);
        widget.resetZoom();

        QCOMPARE(widget.currentXMin(), 10.0);
        QCOMPARE(widget.currentXMax(), 90.0);
        const double expYMin = 0.0 - 99.0 * 0.02;
        const double expYMax = 99.0 + 99.0 * 0.02;
        QVERIFY(qAbs(widget.currentYMin() - expYMin) < 0.5);
        QVERIFY(qAbs(widget.currentYMax() - expYMax) < 0.5);
    }

    void test_new_data_preserves_zoom()
    {
        LineViewWidget widget;
        widget.resize(800, 600);

        QVector<double> x(100), y(100);
        for (int i = 0; i < 100; ++i) {
            x[i] = i;
            y[i] = i;
        }
        widget.setData(x, y);

        widget.setZoomedForTest(true);
        widget.setXAxisRangeMode(LineViewWidget::AxisRangeMode::Manual);
        widget.setYAxisRangeMode(LineViewWidget::AxisRangeMode::Manual);
        widget.setManualXRange(20.0, 60.0);
        widget.setManualYRange(10.0, 70.0);

        QVector<double> y2(100);
        for (int i = 0; i < 100; ++i) {
            y2[i] = (i + 500) * 1.0;
        }
        widget.setData(x, y2);

        QCOMPARE(widget.currentXMin(), 20.0);
        QCOMPARE(widget.currentXMax(), 60.0);
        QCOMPARE(widget.currentYMin(), 10.0);
        QCOMPARE(widget.currentYMax(), 70.0);
    }

    void test_new_data_rescales_when_not_zoomed()
    {
        LineViewWidget widget;
        widget.resize(800, 600);

        QVector<double> x(100), y(100);
        for (int i = 0; i < 100; ++i) {
            x[i] = i;
            y[i] = i;
        }
        widget.setData(x, y);

        QVector<double> y2(100);
        for (int i = 0; i < 100; ++i) {
            y2[i] = (i + 500) * 1.0;
        }
        widget.setData(x, y2);

        const double expYMin = 500.0 - 99.0 * 0.02;
        const double expYMax = 599.0 + 99.0 * 0.02;
        QVERIFY(qAbs(widget.currentYMin() - expYMin) < 0.5);
        QVERIFY(qAbs(widget.currentYMax() - expYMax) < 0.5);
    }

    void test_axis_modes_independent()
    {
        LineViewWidget widget;
        widget.resize(800, 600);

        QVector<double> x(10), y(10);
        for (int i = 0; i < 10; ++i) {
            x[i] = i;
            y[i] = i;
        }
        widget.setData(x, y);

        widget.setXAxisRangeMode(LineViewWidget::AxisRangeMode::Manual);
        QCOMPARE(widget.yAxisRangeMode(), LineViewWidget::AxisRangeMode::Auto);

        widget.setYAxisRangeMode(LineViewWidget::AxisRangeMode::Manual);
        QCOMPARE(widget.xAxisRangeMode(), LineViewWidget::AxisRangeMode::Manual);

        widget.setXAxisRangeMode(LineViewWidget::AxisRangeMode::Auto);
        QCOMPARE(widget.yAxisRangeMode(), LineViewWidget::AxisRangeMode::Manual);
    }

    void test_top_and_right_axes_complete_the_box()
    {
        LineViewWidget widget;
        widget.resize(800, 600);

        QVector<double> x(100), y(100);
        for (int i = 0; i < 100; ++i) {
            x[i] = i;
            y[i] = i * 10.0;
        }
        widget.setData(x, y);

        auto *plot = widget.findChild<QCustomPlot *>();
        QVERIFY(plot);
        QCPAxisRect *rect = plot->axisRect();

        QCOMPARE(rect->axisCount(QCPAxis::atTop), 1);
        QCOMPARE(rect->axisCount(QCPAxis::atRight), 1);

        QCPAxis *top = rect->axis(QCPAxis::atTop);
        QCPAxis *right = rect->axis(QCPAxis::atRight);
        QVERIFY(top->visible());
        QVERIFY(right->visible());

        // 刻度标签只在左、下，上、右重复一遍会挤掉绘图区
        QVERIFY(!top->tickLabels());
        QVERIFY(!right->tickLabels());

        // 范围跟着左、下走，否则对角刻度线会和轴标签对不齐
        QCOMPARE(top->range().lower, widget.currentXMin());
        QCOMPARE(top->range().upper, widget.currentXMax());
        QCOMPARE(right->range().lower, widget.currentYMin());
        QCOMPARE(right->range().upper, widget.currentYMax());
    }

    void test_y_axis_label_gets_room_for_wide_tick_labels()
    {
        LineViewWidget widget;
        widget.resize(800, 600);
        widget.setYAxisLabel(QStringLiteral("Intensity"));

        QVector<double> x(2), y(2);
        x[0] = 0.0;
        x[1] = 1.0;
        y[0] = 0.0;
        y[1] = 2500000.0;
        widget.setData(x, y);

        auto *plot = widget.findChild<QCustomPlot *>();
        QVERIFY(plot);
        plot->replot();

        const QMargins margins = plot->axisRect()->margins();
        QVERIFY(plot->axisRect()->autoMargins().testFlag(QCP::msLeft));
        QVERIFY2(margins.left() > 80,
                 qPrintable(QStringLiteral("left margin = %1").arg(margins.left())));
    }

    void test_right_axis_follows_manual_and_zoom_ranges()
    {
        LineViewWidget widget;
        widget.resize(800, 600);

        QVector<double> x(100), y(100);
        for (int i = 0; i < 100; ++i) {
            x[i] = i;
            y[i] = i;
        }
        widget.setData(x, y);

        auto *plot = widget.findChild<QCustomPlot *>();
        QVERIFY(plot);
        QCPAxis *top = plot->axisRect()->axis(QCPAxis::atTop);
        QCPAxis *right = plot->axisRect()->axis(QCPAxis::atRight);

        widget.setXAxisRangeMode(LineViewWidget::AxisRangeMode::Manual);
        widget.setManualXRange(10.0, 90.0);
        widget.setYAxisRangeMode(LineViewWidget::AxisRangeMode::Manual);
        widget.setManualYRange(-5.0, 50.0);

        QCOMPARE(top->range().lower, 10.0);
        QCOMPARE(top->range().upper, 90.0);
        QCOMPARE(right->range().lower, -5.0);
        QCOMPARE(right->range().upper, 50.0);
    }

    void test_right_axis_follows_log_scale()
    {
        LineViewWidget widget;
        widget.resize(800, 600);

        QVector<double> x(100), y(100);
        for (int i = 0; i < 100; ++i) {
            x[i] = i;
            y[i] = (i + 1) * 10.0;
        }
        widget.setData(x, y);

        widget.setScaleType(LineViewWidget::ScaleType::Log);

        auto *plot = widget.findChild<QCustomPlot *>();
        QVERIFY(plot);
        QCPAxis *right = plot->axisRect()->axis(QCPAxis::atRight);

        // 右侧刻度线的位置由自己的刻度算法决定，必须和左侧一样切到对数
        QCOMPARE(right->scaleType(), QCPAxis::stLogarithmic);
        QVERIFY(dynamic_cast<QCPAxisTickerLog *>(right->ticker().data()) != nullptr);
    }

    void test_single_point_keeps_a_usable_span()
    {
        LineViewWidget widget;
        widget.resize(800, 600);

        // 历史曲线刚打开时常常只有一个点；两端重合的话图上什么都看不到
        widget.setData({ 42.0 }, { 7.0 });

        QVERIFY2(widget.currentXMax() - widget.currentXMin() >= 1.0,
                 qPrintable(QStringLiteral("x span = %1")
                                .arg(widget.currentXMax() - widget.currentXMin())));
        QVERIFY2(widget.currentYMax() - widget.currentYMin() >= 2.0,
                 qPrintable(QStringLiteral("y span = %1")
                                .arg(widget.currentYMax() - widget.currentYMin())));
    }

    void test_space_resets_zoom()
    {
        LineViewWidget widget;
        widget.resize(800, 600);

        QVector<double> x(100), y(100);
        for (int i = 0; i < 100; ++i) {
            x[i] = i;
            y[i] = i;
        }
        widget.setData(x, y);

        const double initialXMin = widget.currentXMin();
        const double initialXMax = widget.currentXMax();
        const double initialYMin = widget.currentYMin();
        const double initialYMax = widget.currentYMax();

        auto *plot = widget.findChild<QCustomPlot *>();
        QVERIFY(plot);

        // 点击绘图区后焦点在 QCustomPlot 上，空格由 eventFilter 接住
        widget.setZoomedForTest(true);
        plot->xAxis->setRange(20, 40);
        plot->yAxis->setRange(20, 40);
        plot->replot();
        QTest::keyClick(plot, Qt::Key_Space);
        QVERIFY(qAbs(widget.currentXMin() - initialXMin) < 1e-9);
        QVERIFY(qAbs(widget.currentXMax() - initialXMax) < 1e-9);
        QVERIFY(qAbs(widget.currentYMin() - initialYMin) < 1e-9);
        QVERIFY(qAbs(widget.currentYMax() - initialYMax) < 1e-9);

        // 控件自身有焦点时走 keyPressEvent
        widget.setZoomedForTest(true);
        plot->xAxis->setRange(20, 40);
        plot->yAxis->setRange(20, 40);
        QTest::keyClick(&widget, Qt::Key_Space);
        QVERIFY(qAbs(widget.currentXMin() - initialXMin) < 1e-9);
        QVERIFY(qAbs(widget.currentXMax() - initialXMax) < 1e-9);
    }

    void test_x_axis_mapping()
    {
        LineViewWidget widget;
        widget.resize(800, 600);
        widget.setValues(QVector<double>{10.0, 20.0, 30.0, 40.0});
        QVERIFY(!widget.hasXAxisMapping());

        widget.setXAxisMapping([](double index) { return 100.0 + index * 2.0; });
        QVERIFY(widget.hasXAxisMapping());
        QCOMPARE(widget.xData().first(), 100.0);
        QCOMPARE(widget.xData().last(), 106.0);
        QCOMPARE(widget.yData().first(), 10.0);

        // 映射对之后到来的新数据继续生效
        widget.setValues(QVector<double>{1.0, 2.0, 3.0, 4.0});
        QCOMPARE(widget.xData().first(), 100.0);
        QCOMPARE(widget.xData().last(), 106.0);
        QCOMPARE(widget.yData().first(), 1.0);

        // 物理坐标随索引下降时，整条曲线反向以保持 x 升序
        widget.setXAxisMapping([](double index) { return 200.0 - index * 3.0; });
        QCOMPARE(widget.xData().first(), 191.0);
        QCOMPARE(widget.xData().last(), 200.0);
        QCOMPARE(widget.yData().first(), 4.0);
        QCOMPARE(widget.yData().last(), 1.0);

        widget.setXAxisMapping(LineViewWidget::XAxisMapping());
        QVERIFY(!widget.hasXAxisMapping());
        QCOMPARE(widget.xData().first(), 0.0);
        QCOMPARE(widget.yData().first(), 1.0);
    }

    void test_y_scale_factor_divides_display_values()
    {
        LineViewWidget widget;
        widget.resize(800, 600);
        widget.setData({ 0.0, 1.0, 2.0 }, { 0.0, 10000.0, 20000.0 });

        widget.setYScaleFactor(10000.0);
        QCOMPARE(widget.yScaleFactor(), 10000.0);
        QCOMPARE(widget.yData().at(1), 1.0);
        QCOMPARE(widget.yData().at(2), 2.0);
        // 保存仍取原始计数，不被显示缩放改掉
        QCOMPARE(widget.rawYData().at(1), 10000.0);
        QCOMPARE(widget.rawYData().at(2), 20000.0);

        // 自动纵轴范围跟着缩小后的数据显示（跨度太小时 yPadding 兜底为 1）
        QVERIFY(qAbs(widget.currentYMin() - (-1.0)) < 0.01);
        QVERIFY(qAbs(widget.currentYMax() - 3.0) < 0.01);

        // 手动范围也按缩小后的单位解释
        widget.setYAxisRangeMode(LineViewWidget::AxisRangeMode::Manual);
        widget.setManualYRange(0.5, 1.5);
        QCOMPARE(widget.currentYMin(), 0.5);
        QCOMPARE(widget.currentYMax(), 1.5);

        // 小于 1 会把数值放大，只缩小的话按 1 处理
        widget.setYScaleFactor(0.5);
        QCOMPARE(widget.yScaleFactor(), 1.0);
        QCOMPARE(widget.yData().at(2), 20000.0);
    }

    void test_y_scale_factor_applies_to_new_data()
    {
        LineViewWidget widget;
        widget.resize(800, 600);
        widget.setYScaleFactor(100.0);
        widget.setValues(QVector<double>{ 100.0, 200.0, 300.0 });

        QCOMPARE(widget.yData().first(), 1.0);
        QCOMPARE(widget.yData().last(), 3.0);
        QCOMPARE(widget.rawYData().last(), 300.0);
    }
    void test_right_click_opens_menu_instead_of_resetting_zoom()
    {
        LineViewWidget widget;
        widget.resize(800, 600);
        widget.show();

        QVector<double> x(100), y(100);
        for (int i = 0; i < 100; ++i) {
            x[i] = i;
            y[i] = i;
        }
        widget.setData(x, y);
        QCoreApplication::processEvents();

        auto *plot = widget.findChild<QCustomPlot *>();
        QVERIFY(plot);
        plot->replot();
        QCoreApplication::processEvents();

        plot->xAxis->setRange(20.0, 40.0);
        plot->replot();
        QCOMPARE(widget.currentXMin(), 20.0);

        QContextMenuEvent event(QContextMenuEvent::Mouse, plot->rect().center(),
                                plot->mapToGlobal(plot->rect().center()));
        QCoreApplication::sendEvent(plot, &event);
        QCoreApplication::processEvents();

        QMenu *menu = widget.findChild<QMenu *>(QStringLiteral("lineViewContextMenu"));
        QVERIFY2(menu, "右键没有弹出菜单");
        // 右键只弹菜单，不能像之前那样立刻复位缩放
        QCOMPARE(widget.currentXMin(), 20.0);

        auto *reset = widget.findChild<QAction *>(
            QStringLiteral("lineContextActionResetZoom"));
        QVERIFY2(reset, "右键菜单缺少 Reset zoom 项");
        QVERIFY(reset->isEnabled());
        reset->trigger();
        QCoreApplication::processEvents();
        QVERIFY(widget.currentXMin() < 0.0);
        QVERIFY(widget.currentXMax() > 99.0);
    }

    void test_context_menu_extender_adds_view_submenu()
    {
        LineViewWidget widget;
        widget.resize(800, 600);
        widget.show();
        widget.setValues(QVector<double>{1.0, 2.0, 3.0});
        QCoreApplication::processEvents();

        widget.setContextMenuExtender([](QMenu *menu) {
            QMenu *viewMenu = menu->addMenu(QStringLiteral("View"));
            viewMenu->setObjectName(QStringLiteral("testViewMenu"));
            viewMenu->addAction(QStringLiteral("Show Image Axes"));
        });

        auto *plot = widget.findChild<QCustomPlot *>();
        QVERIFY(plot);
        QContextMenuEvent event(QContextMenuEvent::Mouse, plot->rect().center(),
                                plot->mapToGlobal(plot->rect().center()));
        QCoreApplication::sendEvent(plot, &event);
        QCoreApplication::processEvents();

        QMenu *menu = widget.findChild<QMenu *>(QStringLiteral("lineViewContextMenu"));
        QVERIFY(menu);
        QMenu *viewMenu = menu->findChild<QMenu *>(QStringLiteral("testViewMenu"));
        QVERIFY2(viewMenu, "右键菜单没有追加 MainWindow 提供的 View 子菜单");
        QCOMPARE(viewMenu->actions().size(), 1);
        QVERIFY2(widget.findChild<QAction *>(QStringLiteral("lineContextActionResetZoom")),
                 "追加 View 子菜单后 Reset zoom 仍应保留");
    }
};

QTEST_MAIN(TestSpectrumAxisRange)
#include "test_spectrum_axis_range.moc"
