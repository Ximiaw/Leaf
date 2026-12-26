#include <QApplication>
#include <QFile>
#include <QImage>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QScrollBar>
#include <QTemporaryDir>
#include <QElapsedTimer>
#include <QTimer>
import std;
import leaf.window;
import mcpplibs.mtest;
using namespace mcpplibs::mtest;

namespace {
void pump() { for (int i=0; i<3; ++i) QApplication::processEvents(); }
double rss() {
    QFile f("/proc/self/status");
    if (f.open(QIODevice::ReadOnly))
        for (auto& line : f.readAll().split('\n'))
            if (line.startsWith("VmRSS:")) return line.simplified().split(' ').at(1).toDouble()/1024;
    return 0;
}
void key(int k) {
    QKeyEvent press(QEvent::KeyPress, k, Qt::ControlModifier);
    QApplication::sendEvent(QApplication::focusWidget(), &press);
    pump();
}
QByteArray fixture(QString kind) {
    if (kind == "code") return QByteArray("```cpp\nint f(int x) { return x+1; }\n```\n\n").repeated(10000);
    if (kind == "images") return QByteArray("![图](a.png)\n\n").repeated(5000);
    if (kind == "line") return QString(500000, u'山').toUtf8();
    if (kind == "10MiB") {
        QByteArray p = QString(100, u'水').toUtf8() + "\n\n";
        return p.repeated(10485760/p.size()) + QByteArray(10485760%p.size(), 'a');
    }
    QString p = QString("山雨初晴，溪水漫过旧石桥。").repeated(10).left(100);
    return (p + "\n\n").repeated(kind.toInt()/100).toUtf8();
}

// LEAF_BENCH selects a workload. Use a fresh release test process per sample.
UTest measure{"performance fixture or short smoke check", [] {
    auto kind = qEnvironmentVariable("LEAF_BENCH", "10000");
    QTemporaryDir dir;
    qputenv("XDG_CONFIG_HOME", dir.path().toUtf8());
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QFile f(dir.filePath("bench.md"));
    expect(f.open(QIODevice::WriteOnly));
    auto data = fixture(kind);
    auto bytes = data.size();
    expect(f.write(data) == bytes);
    data.clear();
    f.close();
    QImage im(1000, 420, QImage::Format_RGB32);
    im.fill(Qt::green);
    expect(im.save(dir.filePath("a.png")));
    im = {};
    int argc = 1;
    char name[] = "test_perf";
    char* argv[] = {name, nullptr};
    QElapsedTimer clock;
    clock.start();
    auto elapsed = [&] { double ms = clock.nsecsElapsed()/1e6; clock.restart(); return ms; };
    QApplication app(argc, argv);
    app.setOrganizationName("LeafTests");
    leaf::Window w;
    w.resize(950, 760);
    double startup = elapsed();
    expect(w.open(f.fileName()));
    double open = elapsed();
    w.show();
    pump();
    double first = elapsed() + startup + open;
    auto memory = rss();
    auto scroll = w.findChild<QAbstractScrollArea*>("reader")->verticalScrollBar();
    std::vector<double> frames;
    for (int i=1; i<=50; ++i) {
        elapsed();
        scroll->setValue(qRound(i * scroll->maximum()/51.0));
        pump();
        frames.push_back(elapsed());
    }
    std::sort(frames.begin(), frames.end());
    key(Qt::Key_F);
    auto query = qobject_cast<QLineEdit*>(app.focusWidget());
    expect(query != nullptr);
    if (!query) return;
    elapsed();
    query->insert("内容中不存在的词条");
    pump();
    double find = elapsed();
    w.switchMode();
    pump();
    double edit = elapsed();
    auto editor = w.findChild<QPlainTextEdit*>("editor");
    std::vector<double> keys;
    for (int i=0; i<9; ++i) {
        elapsed();
        editor->insertPlainText("字");
        pump();
        keys.push_back(elapsed());
    }
    std::sort(keys.begin(), keys.end());
    double both = rss();
    elapsed();
    w.switchMode();
    pump();
    auto render = elapsed();
    expect(w.reading());
    if (!qEnvironmentVariableIsSet("LEAF_BENCH")) return;

    auto cpu = std::clock();
    QTimer timer;
    QEventLoop loop;
    QObject::connect(&timer, &QTimer::timeout, &loop, &QEventLoop::quit);
    timer.start(500);
    loop.exec();
    auto idle = 1000.0*(std::clock()-cpu)/CLOCKS_PER_SEC;
    std::println("BENCH {} {} {:.2f} {:.2f} {:.2f} {:.1f} {:.2f} {:.2f} {:.2f} {:.2f} {:.2f} {:.1f} {:.2f} {:.2f}",
        qPrintable(kind), bytes, startup, open, first, memory, frames[24], frames[47], find,
        edit, keys[4], both, render, idle);
}};
}
