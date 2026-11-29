#include "MainWindow.h"

#include <QApplication>
#include <QStyleFactory>

int main(int argc, char* argv[]) {
    QApplication app(argc, argv);
    app.setApplicationName("CrossPlatformTaskManager");
    app.setOrganizationName("KubSU");

    if (QStyleFactory::keys().contains("Fusion")) {
        app.setStyle("Fusion");
    }

    MainWindow window;
    window.show();
    return app.exec();
}
