#include "app/Theme.h"
#include "core/Song.h"
#include "ui/MainWindow.h"

#include <QApplication>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("Snowar"));
    app.setOrganizationDomain(QStringLiteral("snowar.local"));
    app.setApplicationName(QStringLiteral("Snowar Music Online"));
    app.setApplicationDisplayName(QStringLiteral("Snowar Music"));

    qRegisterMetaType<Song>("Song");

    ThemeManager::inst().load();

    MainWindow w;
    w.show();
    return app.exec();
}
