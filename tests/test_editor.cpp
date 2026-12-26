#include <QApplication>
#include "../src/editor.hpp"
import mcpplibs.mtest;

using namespace mcpplibs::mtest;

UTest input{"plain source, list continuation, undo and input method composition", [] {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    int argc = 1;
    char name[] = "test_editor";
    char* argv[] = {name, nullptr};
    QApplication app(argc, argv);
    leaf::Editor editor;
    editor.styleEditor(false, 17, true);
    editor.show();
    auto key = [&](int k, const QString& s) {
        QKeyEvent event(QEvent::KeyPress, k, Qt::NoModifier, s);
        QApplication::sendEvent(&editor, &event);
    };
    key(Qt::Key_BracketLeft, "[");
    expect(editor.toPlainText() == "[]");
    key(Qt::Key_Backspace, "");
    expect(editor.toPlainText().isEmpty());
    editor.insertPlainText("09. [X] 打开文件");
    key(Qt::Key_Return, "\r");
    expect(editor.toPlainText() == "09. [X] 打开文件\n10. [ ] ");
    key(Qt::Key_Return, "\r");
    expect(editor.toPlainText() == "09. [X] 打开文件\n");
    editor.undo();
    expect(editor.toPlainText().endsWith("10. [ ] "));
    editor.clear();
    QInputMethodEvent preedit("nihao", {}), commit;
    QApplication::sendEvent(&editor, &preedit);
    expect(editor.composing());
    key(Qt::Key_Return, "\r");
    expect(editor.toPlainText().isEmpty());
    commit.setCommitString("你好");
    QApplication::sendEvent(&editor, &commit);
    expect(!editor.composing());
    expect(editor.toPlainText() == "你好");
}};
