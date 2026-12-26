#include <QApplication>
#include "editor.hpp"
import std;

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    QApplication::setApplicationName("Leaf");
    if (app.arguments().contains("--version")) {
        std::println("Leaf 0.1.0 • Qt {}", qVersion());
        return 0;
    }
    leaf::Editor editor;
    editor.styleEditor(false, 17, false);
    editor.resize(940, 720);
    editor.show();
    return app.exec();
}
