#include <QApplication>
#include <QScrollBar>
#include <QTemporaryDir>
#include <QAbstractScrollArea>
import mcpplibs.mtest;
import leaf.reader;
using namespace mcpplibs::mtest;

UTest reading{"render, search and copy virtualized paragraphs across screen boundaries", [] {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    int argc = 1;
    char name[] = "test_reader";
    char* argv[] = {name, nullptr};
    QApplication app(argc, argv);
    leaf::Reader reader;
    reader.resize(780, 500);
    reader.show();
    QTemporaryDir dir;
    QImage image(160, 80, QImage::Format_RGB32);
    image.fill(Qt::red);
    expect(image.save(dir.filePath("图.png")));
    QString start = "# Leaf\n\n> 窗外一场 **春雨**。\n\n![测试](图.png)\n\n"
                    "|语言|用途|\n|--|--|\n|中文|阅读|\n\n```cpp\nauto text = 1;\n```\n\n";
    QString large = QString(u'林').repeated(12000) + "远方" + QString(u'海').repeated(3000);
    reader.render(start + large, dir.path());
    QApplication::processEvents();
    auto picture = reader.grab().toImage();
    bool red = false;
    for (int y = 0; y < picture.height(); ++y)
        if (picture.pixelColor(picture.width()/2, y) == QColor(Qt::red)) red = true;
    expect(red);
    expect(reader.find("远方", false, false));
    expect(reader.selectedText() == "远方");
    expect(reader.toSource(reader.selectionStart()) == start.size() + 12000);
    expect(reader.verticalScrollBar()->value() > 0);
    reader.selectAll();
    expect(reader.selectedText().endsWith(large));
    reader.styleReader(true, 21);
    reader.resize(400, 320);
    QApplication::processEvents();
    expect(reader.find("春雨", true, false));
    expect(reader.toSource(reader.selectionStart()) == start.indexOf("春雨"));
    reader.render({}, {});
    expect(reader.sourceTop() == 0);
}};
