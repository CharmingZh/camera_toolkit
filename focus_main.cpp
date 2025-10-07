#include <QApplication>

#include "focus/FocusAssistWindow.h"

int main(int argc, char* argv[]) {
    QApplication app(argc, argv);
    FocusAssistWindow window;
    window.show();
    return app.exec();
}
