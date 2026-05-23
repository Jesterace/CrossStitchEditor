#include <QApplication>
#include "MainWindow.h"

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);

    QApplication::setApplicationName("CrossStitchEditor");
    QApplication::setApplicationVersion("0.13.00");
    QApplication::setOrganizationName("Jesterace");

    MainWindow window;
    window.show();

    return app.exec();
}
