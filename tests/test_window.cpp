#include <QDragEnterEvent>
#include <QMimeData>
#include <QApplication>
#include <QClipboard>
#include <QDir>
#include <QFile>
#include <QInputMethodEvent>
#include <QLineEdit>
#include <QMessageBox>
#include <QPainter>
#include <QPlainTextEdit>
#include <QScrollBar>
#include <QSettings>
#include <QTemporaryDir>
#include <QTimer>
#include <QWidget>
import mcpplibs.mtest;
import leaf.window;

using namespace mcpplibs::mtest;

namespace {
void pump() { for (int i=0; i<3; ++i) QApplication::processEvents(); }

void key(int k, Qt::KeyboardModifiers mods = Qt::ControlModifier) {
    QKeyEvent press(QEvent::KeyPress, k, mods), release(QEvent::KeyRelease, k, mods);
    auto widget = QApplication::focusWidget();
    if (!widget) { expect(false); return; }
    QApplication::sendEvent(widget, &press);
    QApplication::sendEvent(widget, &release);
    pump();
}

void write(const QString& path, const QByteArray& text) {
    QFile f(path);
    expect(f.open(QIODevice::WriteOnly));
    expect(f.write(text) == text.size());
}
QByteArray read(const QString& path) {
    QFile f(path);
    expect(f.open(QIODevice::ReadOnly));
    return f.readAll();
}
void shot(QWidget& w, QString name) {
    pump();
    auto path = qEnvironmentVariable("LEAF_SHOTS");
    if (!path.isEmpty()) {
        QDir().mkpath(path);
        expect(w.grab().save(path + "/" + name + ".png"));
    }
}

UTest window{"read, locate, edit, undo, save, reload and preserve a 500k-character document", [] {
    QTemporaryDir dir;
    qputenv("QT_QPA_PLATFORM", "offscreen");
    qputenv("XDG_CONFIG_HOME", dir.path().toUtf8());
    int argc = 1;
    char name[] = "test_window";
    char* argv[] = {name, nullptr};
    QApplication app(argc, argv);
    app.setOrganizationName("LeafTests");
    QTimer guard;
    QObject::connect(&guard, &QTimer::timeout, [] {
        if (auto box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) {
            qWarning() << "Unexpected prompt:" << box->text();
            box->reject();
            expect(false);
        }
    });
    guard.start(1000);
    QSettings().setValue("theme", 1);

    QString path = dir.filePath("江上.md");
    QString paragraph = "太阳落下去了，江面上还留着一片薄薄的金色。远处的渡船慢慢靠岸，岸边的人收起伞，沿着青石铺成的小路走回家去。风从芦苇深处吹来，带着雨后草木的气息。\r\n\r\n";
    QString chapter = paragraph.repeated(250000 / (paragraph.size() - 4) + 1);
    QByteArray original = "\xef\xbb\xbf# 江上\r\n\r\n" + chapter.toUtf8() +
                          "桥边有一株白桦。\r\n\r\n" + chapter.toUtf8() + "尾声  ";
    write(path, original);
    {
        leaf::Window w;
        w.resize(900, 720);
        w.show();
        shot(w, "blank");
        expect(w.open(path));
        expect(w.reading());
        shot(w, "novel");
        expect(w.close());
        expect(read(path) == original);
    }
    leaf::Window w;
    w.show();
    w.activateWindow();
    expect(w.open(path));
    pump();
    auto editor = w.findChild<QPlainTextEdit*>("editor");
    auto reader = w.findChild<QAbstractScrollArea*>("reader");
    expect(editor && reader);
    if (!editor || !reader) return;
    key(Qt::Key_F);
    auto query = qobject_cast<QLineEdit*>(app.focusWidget());
    expect(query != nullptr);
    if (!query) return;
    query->insert("白桦");
    pump();
    key(Qt::Key_Escape, Qt::NoModifier);
    key(Qt::Key_C);
    expect(app.clipboard()->text() == "白桦");
    int position = reader->verticalScrollBar()->value();
    expect(position > 10000);
    key(Qt::Key_E);
    expect(!w.reading());
    expect(editor->textCursor().selectedText() == "白桦");
    expect(editor->viewport()->rect().contains(editor->cursorRect().center()));
    key(Qt::Key_E);
    key(Qt::Key_Escape, Qt::NoModifier);
    key(Qt::Key_E);
    expect(!editor->textCursor().hasSelection());
    key(Qt::Key_E);
    key(Qt::Key_F);
    query->selectAll();
    query->insert("白桦");
    key(Qt::Key_Escape, Qt::NoModifier);
    key(Qt::Key_E);
    expect(editor->textCursor().selectedText() == "白桦");
    editor->insertPlainText("青松");
    pump();
    int offset = editor->textCursor().position();
    for (int i=0; i<6; ++i) {
        key(Qt::Key_E);
        expect(w.reading());
        expect(qAbs(reader->verticalScrollBar()->value() - position) < 500);
        key(Qt::Key_E);
        expect(!w.reading());
        expect(editor->textCursor().position() == offset);
    }
    key(Qt::Key_Z);
    expect(!editor->document()->isModified());
    key(Qt::Key_Z, Qt::ControlModifier | Qt::ShiftModifier);
    expect(editor->document()->isModified());
    key(Qt::Key_S);
    expect(!editor->document()->isModified());
    expect(read(path) == QByteArray(original).replace("白桦", "青松"));
    expect(w.open(path, true));
    expect(editor->toPlainText().contains("桥边有一株青松。"));
    expect(editor->textCursor().position() == 0);
    key(Qt::Key_E);
    key(Qt::Key_A);
    key(Qt::Key_C);
    expect(app.clipboard()->text().contains("桥边有一株青松。"));
    key(Qt::Key_Escape, Qt::NoModifier);
    key(Qt::Key_F);
    query->selectAll();
    query->insert("青松");
    key(Qt::Key_Escape, Qt::NoModifier);
    reader->verticalScrollBar()->setValue(500);
    pump();
    key(Qt::Key_E);
    expect(!editor->textCursor().hasSelection());
    key(Qt::Key_H);
    if (auto line = qobject_cast<QLineEdit*>(app.focusWidget())) {
        line->selectAll();
        line->insert("青松");
        key(Qt::Key_Tab, Qt::NoModifier);
        if (auto to = qobject_cast<QLineEdit*>(app.focusWidget())) {
            to->insert("老树");
            key(Qt::Key_Return, Qt::NoModifier);
        }
    }
    expect(editor->toPlainText().contains("桥边有一株老树。"));
    key(Qt::Key_Escape, Qt::NoModifier);
    write(path, "external change");
    QMetaObject::invokeMethod(&app, [] {
        if (auto dialog = qobject_cast<QMessageBox*>(QApplication::activeModalWidget()))
            dialog->accept();
    }, Qt::QueuedConnection);
    key(Qt::Key_S);
    expect(read(path) == "external change");
    expect(editor->document()->isModified());
    expect(editor->toPlainText().contains("桥边有一株老树。"));
    expect(w.findChild<QWidget*>("conflict")->isVisible());
    QMetaObject::invokeMethod(&app, [] {
        if (auto dialog = qobject_cast<QMessageBox*>(QApplication::activeModalWidget()))
            dialog->reject();
    }, Qt::QueuedConnection);
    expect(!w.close());
    expect(w.isVisible());

    QString example = dir.filePath("旅行手记.md");
    QImage photo(1024, 278, QImage::Format_RGB32);
    photo.fill(QColor("#d6e6df"));
    QPainter p(&photo);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor("#fcf5dc"));
    p.drawEllipse(692, 35, 95, 95);
    p.setBrush(QColor("#acc9bc"));
    p.drawEllipse(-120, 80, 830, 450);
    p.setBrush(QColor("#73998d"));
    p.drawEllipse(345, 127, 900, 440);
    p.end();
    expect(photo.save(dir.filePath("hills.png")));
    write(example, R"md(# 山居短笺

清晨，从窗前能望见很远的山。薄雾贴着松林散开，石阶上还有几片**昨夜的落叶**。

> 雨停后，山谷的声音慢慢清晰了起来。

![清晨](hills.png)

## 沿溪而上

带上一本 *field guide*，记下路上的树与鸟。参见 [山径笔记](https://example.org)。[^1]

- [x] 记录水位
- [ ] 整理照片

[^1]: 溪边的小径在秋天格外安静。
)md");
    w.hide();
    leaf::Window demo;
    demo.resize(940, 840);
    demo.show();
    demo.activateWindow();
    QMimeData mime;
    mime.setUrls({QUrl::fromLocalFile(example)});
    QDragEnterEvent enter({50,50}, Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(&demo, &enter);
    expect(enter.isAccepted());
    QDropEvent drop(QPointF(50,50), Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(&demo, &drop);
    expect(drop.isAccepted() && demo.reading());
    shot(demo, "light");
    demo.resize(490, 660);
    shot(demo, "narrow");
    demo.resize(940, 840);
    expect(demo.switchMode());
    shot(demo, "source");
    expect(demo.switchMode());
    key(Qt::Key_F11, Qt::NoModifier);
    expect(demo.isFullScreen());
    shot(demo, "fullscreen");
    key(Qt::Key_Escape, Qt::NoModifier);
    expect(!demo.isFullScreen());
    write(example, R"md(# 从源码到段落

Leaf 使用 `MD4C` 解析 Markdown，并在可见区域完成排版。

## 一个小例子

```cpp
import std;

int main() {
    const int chapters = 12;
    std::println("共 {} 章", chapters);
    return 0;
}
```

| 模式 | 快捷键 | 默认字号 |
| :-- | :--: | --: |
| 阅读 | Ctrl + E | 19 px |
| 源码 | Ctrl + E | 17 px |

---

1. 保留原有的换行方式
2. 写入完成后再替换原文件
)md");
    expect(demo.open(example));
    shot(demo, "technical");
    QSettings().setValue("theme", 2);
    leaf::Window dark;
    dark.resize(880, 820);
    dark.show();
    expect(dark.open(example));
    shot(dark, "dark");
    write(example, "updated elsewhere");
    QTimer timer;
    QEventLoop loop;
    QObject::connect(&timer, &QTimer::timeout, &loop, &QEventLoop::quit);
    timer.start(450);
    loop.exec();
    expect(dark.findChild<QWidget*>("conflict")->isVisible());
    expect(!dark.windowTitle().contains("*"));
}};
}
