#include <QAction>
#include <QActionGroup>
#include <QMainWindow>
#include <QMenu>
#include <QMenuBar>
#include <QTest>
#include <QWidget>

#include "ui/MainWindowUi.h"

namespace
{

//! 在当前菜单的 actions() 里找对象名匹配的子菜单。subMenuOf(menu, "plotMenu")。
QMenu *subMenuOf(QMenu *menu, const QString &objectName)
{
    if (!menu) {
        return nullptr;
    }
    for (QAction *action : menu->actions()) {
        if (action->menu() && action->menu()->objectName() == objectName) {
            return action->menu();
        }
    }
    return nullptr;
}

QMenu *menuBarViewMenu(QMainWindow &window)
{
    for (QAction *action : window.menuBar()->actions()) {
        if (action->menu() && action->menu()->objectName() == QStringLiteral("viewMenu")) {
            return action->menu();
        }
    }
    return nullptr;
}

} // namespace

class TestViewMenu : public QObject
{
    Q_OBJECT

private slots:
    void test_view_menu_structure();
    void test_view_menu_can_be_reused_in_context_menu();
};

void TestViewMenu::test_view_menu_structure()
{
    QMainWindow window;
    MainWindowUi ui;
    QWidget image;
    QWidget spectrum;
    ui.setupUi(&window, &image, &spectrum);

    QMenu *viewMenu = menuBarViewMenu(window);
    QVERIFY2(viewMenu, "主菜单栏缺少 View 菜单");
    QCOMPARE(viewMenu->title(), QStringLiteral("&View"));

    QMenu *plotMenu = subMenuOf(viewMenu, QStringLiteral("plotMenu"));
    QMenu *axisMenu = subMenuOf(viewMenu, QStringLiteral("axisMenu"));
    QMenu *themeMenu = subMenuOf(viewMenu, QStringLiteral("themeMenu"));
    QVERIFY2(plotMenu, "View 下缺少 Plot 子菜单");
    QVERIFY2(axisMenu, "View 下缺少 Axis 子菜单");
    QVERIFY2(themeMenu, "View 下缺少 Theme 子菜单");

    // Plot：Fill Window 与 Display Style
    QVERIFY(plotMenu->actions().contains(ui.menuActionFillWindow));
    QVERIFY(plotMenu->actions().contains(ui.menuActionDisplayStyle));

    // Axis：Show Image Axes、Axis...、Scale...
    QVERIFY(axisMenu->actions().contains(ui.menuActionShowAxes));
    QVERIFY(axisMenu->actions().contains(ui.menuActionAxis));
    QVERIFY(axisMenu->actions().contains(ui.menuActionScale));

    // 这几项不再平级挂在 View 下，View 下也没有单独的 Scale 菜单
    QVERIFY(!viewMenu->actions().contains(ui.menuActionScale));
    QVERIFY(!viewMenu->actions().contains(ui.menuActionShowAxes));
    QVERIFY(!viewMenu->actions().contains(ui.menuActionDisplayStyle));
    QVERIFY(!viewMenu->actions().contains(ui.menuActionFillWindow));
    for (QAction *action : viewMenu->actions()) {
        QString text = action->text();
        text.remove(QLatin1Char('&'));
        QVERIFY2(text != QStringLiteral("Scale..."), "View 下仍有平级的 Scale 项");
    }

    // 其余项仍在 View 顶层
    QVERIFY(viewMenu->actions().contains(ui.menuActionProfile));
    QVERIFY(viewMenu->actions().contains(ui.menuActionHistogram));
    QCOMPARE(themeMenu->actions().size(), 3);
    QVERIFY(themeMenu->actions().contains(ui.menuActionThemeSystem));
    QVERIFY(themeMenu->actions().contains(ui.menuActionThemeLight));
    QVERIFY(themeMenu->actions().contains(ui.menuActionThemeDark));

    // Theme 三项互斥
    ui.menuActionThemeLight->trigger();
    QVERIFY(ui.menuActionThemeLight->isChecked());
    QVERIFY(!ui.menuActionThemeSystem->isChecked());
    ui.menuActionThemeDark->trigger();
    QVERIFY(ui.menuActionThemeDark->isChecked());
    QVERIFY(!ui.menuActionThemeLight->isChecked());
}

void TestViewMenu::test_view_menu_can_be_reused_in_context_menu()
{
    QMainWindow window;
    MainWindowUi ui;
    QWidget image;
    QWidget spectrum;
    ui.setupUi(&window, &image, &spectrum);

    QMenu *barView = menuBarViewMenu(window);
    QVERIFY(barView);

    QMenu contextMenu;
    QMenu *contextView = ui.createViewMenu(&contextMenu);
    QVERIFY(contextView);
    contextMenu.addMenu(contextView);

    // 每次都要是新的 QMenu：QMenu 不能同时挂在主菜单和右键菜单下面
    QVERIFY(contextView != barView);
    QMenu *barPlot = subMenuOf(barView, QStringLiteral("plotMenu"));
    QMenu *contextPlot = subMenuOf(contextView, QStringLiteral("plotMenu"));
    QVERIFY(barPlot);
    QVERIFY(contextPlot);
    QVERIFY(barPlot != contextPlot);
    QVERIFY(subMenuOf(barView, QStringLiteral("axisMenu"))
            != subMenuOf(contextView, QStringLiteral("axisMenu")));
    QVERIFY(subMenuOf(barView, QStringLiteral("themeMenu"))
            != subMenuOf(contextView, QStringLiteral("themeMenu")));

    // 两个菜单里放的是同一组 QAction：状态天然同步
    QVERIFY(barPlot->actions().contains(ui.menuActionFillWindow));
    QVERIFY(contextPlot->actions().contains(ui.menuActionFillWindow));
    QVERIFY(barView->actions().contains(ui.menuActionProfile));
    QVERIFY(contextView->actions().contains(ui.menuActionProfile));
    ui.menuActionShowAxes->setChecked(true);
    QVERIFY(subMenuOf(contextView, QStringLiteral("axisMenu"))
                ->actions().contains(ui.menuActionShowAxes));
}

QTEST_MAIN(TestViewMenu)
#include "test_view_menu.moc"
