#include <QApplication>

#include "Theme.h"
#include "mainwindow.h"

int main(int argc, char* argv[]) {
    QApplication app(argc, argv);
    QCoreApplication::setOrganizationName("MonitoringSystem");
    QCoreApplication::setApplicationName("ServerUI");
    theme::apply(app);

    MainWindow window;
    window.show();
    return app.exec();
}
