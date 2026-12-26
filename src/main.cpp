#include <QApplication>
#include <QPlainTextEdit>
#include <md4c.h>
import std;

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    QApplication::setApplicationName("Leaf");
    if (app.arguments().contains("--version")) {
        std::println("Leaf 0.1.0 • Qt {}", qVersion());
        return 0;
    }
    QPlainTextEdit editor;
    editor.resize(940, 720);
    editor.show();
    return app.exec();
}
