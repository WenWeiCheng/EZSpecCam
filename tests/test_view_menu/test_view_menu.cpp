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
    void test_context_menu_flattens_view_actions();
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

    // Plot / Axis 是打开对话框的普通动作，不再有子菜单
    QVERIFY(viewMenu->actions().contains(ui.menuActionPlot));
    QVERIFY(viewMenu->actions().contains(ui.menuActionAxis));
    QVERIFY2(!ui.menuActionPlot->menu(), "Plot 不应还是子菜单");
    QVERIFY2(!ui.menuActionAxis->menu(), "Axis 不应还是子菜单");
    QCOMPARE(ui.menuActionPlot->text(), QStringLiteral("Plot..."));
    QCOMPARE(ui.menuActionAxis->text(), QStringLiteral("Axis..."));

    // 旧的平级菜单项已经收进对话框
    for (QAction *action : viewMenu->actions()) {
        QString text = action->text();
        text.remove(QLatin1Char('&'));
        QVERIFY2(text != QStringLiteral("Fill Window"), "View 下不应再直接出现 Fill Window");
        QVERIFY2(text != QStringLiteral("Show Image Axes"), "View 下不应再直接出现 Show Image Axes");
        QVERIFY2(text != QStringLiteral("Scale..."), "View 下不应再直接出现 Scale");
        QVERIFY2(text != QStringLiteral("Display Style..."), "View 下不应再直接出现 Display Style");
    }
    QVERIFY2(!subMenuOf(viewMenu, QStringLiteral("plotMenu")), "View 下不应再有 Plot 子菜单");
    QVERIFY2(!subMenuOf(viewMenu, QStringLiteral("axisMenu")), "View 下不应再有 Axis 子菜单");

    // 其余项保持原样
    QVERIFY(viewMenu->actions().contains(ui.menuActionProfile));
    QVERIFY(viewMenu->actions().contains(ui.menuActionHistogram));
    QMenu *themeMenu = subMenuOf(viewMenu, QStringLiteral("themeMenu"));
    QVERIFY(themeMenu);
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

void TestViewMenu::test_context_menu_flattens_view_actions()
{
    QMainWindow window;
    MainWindowUi ui;
    QWidget image;
    QWidget spectrum;
    ui.setupUi(&window, &image, &spectrum);

    QMenu contextMenu;
    ui.addViewActionsToContextMenu(&contextMenu);

    const QList<QAction *> actions = contextMenu.actions();
    QVERIFY(actions.contains(ui.menuActionPlot));
    QVERIFY(actions.contains(ui.menuActionAxis));
    QVERIFY(actions.contains(ui.menuActionHistogram));
    QVERIFY2(!actions.contains(ui.menuActionProfile), "Profile 不应出现在右键菜单里");

    // 右键菜单里不是嵌套的 View 子菜单，Theme 仍是子菜单
    QVERIFY(!subMenuOf(&contextMenu, QStringLiteral("viewMenu")));
    QMenu *themeMenu = subMenuOf(&contextMenu, QStringLiteral("themeMenu"));
    QVERIFY(themeMenu);
    QCOMPARE(themeMenu->actions().size(), 3);
    QVERIFY(themeMenu->actions().contains(ui.menuActionThemeSystem));

    // Plot/Axis 与 Histogram 之间用分隔线隔开
    const int plotIndex = actions.indexOf(ui.menuActionPlot);
    const int axisIndex = actions.indexOf(ui.menuActionAxis);
    const int histogramIndex = actions.indexOf(ui.menuActionHistogram);
    QVERIFY(plotIndex >= 0);
    QVERIFY(axisIndex > plotIndex);
    QVERIFY(histogramIndex > axisIndex);
    bool separatorBetween = false;
    for (int i = axisIndex + 1; i < histogramIndex; ++i) {
        if (actions.at(i)->isSeparator()) {
            separatorBetween = true;
        }
    }
    QVERIFY(separatorBetween);

    // 每次调用都要新建 Theme 子菜单，不能把主菜单的子菜单抢走
    QMenu *barView = menuBarViewMenu(window);
    QVERIFY(barView);
    QMenu *barTheme = subMenuOf(barView, QStringLiteral("themeMenu"));
    QVERIFY(barTheme);
    QVERIFY(barTheme != themeMenu);

    QMenu anotherMenu;
    ui.addViewActionsToContextMenu(&anotherMenu);
    QVERIFY(subMenuOf(&anotherMenu, QStringLiteral("themeMenu")) != themeMenu);
}

QTEST_MAIN(TestViewMenu)
#include "test_view_menu.moc"
