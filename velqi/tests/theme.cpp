#include "VelqiTheme.h"
#include "VelqiWidgets.h"

#include <QApplication>
#include <QComboBox>
#include <QTemporaryDir>
#include <QTest>

int main(int argc, char **argv) {
    QTemporaryDir home;
    if (!home.isValid()) return 1;
    qputenv("HOME", home.path().toUtf8());
    QApplication app(argc, argv);
    auto &theme = Velqi::Theme::instance();
    theme.applyToApplication();
    QWidget window;
    QVBoxLayout layout(&window);
    Velqi::Button button("Install", Velqi::Button::Filled, &window);
    QComboBox combo;
    combo.addItems({"X", "Y"});
    layout.addWidget(&button);
    layout.addWidget(&combo);
    window.show();
    for (bool dark : {false, true}) {
        theme.setDark(dark);
        theme.setFontScale(1.15);
        theme.reload();
        if (theme.isDark() != dark || !qFuzzyCompare(theme.fontScale(), 1.15)) return 2;
        if (app.styleSheet().contains("font-family: \"#")) return 3;
        window.activateWindow();
        QTest::qWait(30);
        combo.setFocus(Qt::TabFocusReason);
        QTest::keyClick(&combo, Qt::Key_Backtab);
        if (!button.hasFocus()) return 7;
        QTest::qWait(80);
        const auto focused = button.grab().toImage();
        QTest::keyClick(&button, Qt::Key_Tab);
        if (!combo.hasFocus() || focused == button.grab().toImage()) return 4;
        QTest::keyClick(&combo, Qt::Key_Down);
        if (combo.currentIndex() != 1) return 5;
        combo.setCurrentIndex(0);
        combo.setDisabled(true);
        if (combo.hasFocus()) return 6;
        combo.setEnabled(true);
    }
    return 0;
}
