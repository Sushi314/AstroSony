#include "mainwindow.h"
#include "style.h"

#include <QApplication>
#include <QStyleFactory>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("AstroSony"));
    QApplication::setOrganizationName(QStringLiteral("AstroSony"));
    QApplication::setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    app.setStyleSheet(QString::fromUtf8(applicationStyle));
    MainWindow window;
    window.show();
    return app.exec();
}
