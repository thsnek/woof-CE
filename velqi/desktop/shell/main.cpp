#include "ShellWidgets.h"

#include <QApplication>

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("velqi-shell"));
    app.setQuitOnLastWindowClosed(false);

    Velqi::ShellController shell;
    shell.start();
    return app.exec();
}
