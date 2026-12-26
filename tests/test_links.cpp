#include <QApplication>
#include <QElapsedTimer>
#include <QFile>
#include <QImage>
#include <QMouseEvent>
#include <QScrollBar>
#include <QTemporaryDir>
#include <QThread>
#include <QUrl>
import mcpplibs.mtest;
import leaf.links;
import leaf.reader;
using namespace mcpplibs::mtest;

namespace {
void click(QWidget* view, QPoint point) {
    for (auto type : {QEvent::MouseButtonPress, QEvent::MouseButtonRelease}) {
        QMouseEvent event(type, point, view->mapToGlobal(point), Qt::LeftButton,
                          type == QEvent::MouseButtonPress ? Qt::LeftButton : Qt::NoButton, {});
        QApplication::sendEvent(view, &event);
    }
}

// Capture argv from the actual detached process without opening desktop apps.
void checkLaunch(const QString& log, const QStringList& args) {
    QFile file(log);
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < 3000) {
        if (file.open(QFile::ReadOnly)) {
            auto lines = QString::fromUtf8(file.readAll()).split('\n');
            file.close();
            if (lines.size() >= 3 && lines.last().isEmpty()) {
                auto pid = lines.takeFirst().toLongLong();
                expect(pid > 0 && pid != QCoreApplication::applicationPid());
                lines.removeLast();
                expect(lines == args);
                expect(file.remove());
                return;
            }
        }
        QThread::msleep(5);
    }
    expect(false);
}
}

UTest links{"linked table images, anchors and detached document and web links", [] {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    int argc = 1;
    char name[] = "test_links";
    char* argv[] = {name, nullptr};
    QApplication app(argc, argv);
    QTemporaryDir dir;
    auto log = dir.filePath("launch.log");
    auto reader = dir.filePath("mock leaf");
    for (const auto& path : {dir.filePath("xdg-open"), reader}) {
        QFile script(path);
        expect(script.open(QFile::WriteOnly));
        script.write("#!/bin/sh\nprintf '%s\\n' \"$$\" \"$@\" > \"$LEAF_LOG\"\n");
        script.close();
        expect(script.setPermissions(QFile::ReadOwner | QFile::ExeOwner));
    }
    qputenv("LEAF_LOG", log.toUtf8());
    qputenv("PATH", dir.path().toUtf8());
    auto path = dir.filePath("-中文 文档.md");
    QFile file(path);
    expect(file.open(QFile::WriteOnly));
    file.close();
    expect(leaf::openLink(QUrl("-%E4%B8%AD文%20文档.md#章节"), dir.path(), reader));
    checkLaunch(log, {"--read", "--anchor=章节", "--", path});
    expect(leaf::openLink(QUrl::fromLocalFile(path), {}, reader));
    checkLaunch(log, {"--read", "--", path});
    expect(!leaf::openLink(QUrl("javascript:alert(1)"), dir.path(), reader));
    expect(!leaf::openLink(QUrl("file://other/path.md"), dir.path(), reader));
    expect(!leaf::openLink(QUrl("xdg-open"), dir.path(), reader));
    expect(!leaf::openLink(QUrl("missing.md"), dir.path(), reader));
    expect(leaf::openLink(QUrl("mailto:leaf@example.test"), {}, reader));
    checkLaunch(log, {"mailto:leaf@example.test"});

    QImage red(480, 120, QImage::Format_RGB32);
    red.fill(Qt::red);
    expect(red.save(dir.filePath("示例 图.png")));
    leaf::Reader view;
    view.resize(600, 420);
    view.show();
    view.render("|图片|说明|\n|--|--|\n"
                "|[![图](示例%20图.png)](https://example.test/a%20b?x=1&amp;y=2#test)|说明|\n\n"
                "[跳转](#目标)\n\n" + QString("段落\n\n").repeated(30) + "# 目标\n\n末尾", dir.path());
    QApplication::processEvents();
    auto shot = view.viewport()->grab().toImage();
    QPoint point(shot.width()/4, 0);
    while (point.y() < shot.height() && shot.pixelColor(point) != QColor(Qt::red)) point.ry()++;
    expect(point.y() < shot.height());
    if (point.y() >= shot.height()) return;
    expect(shot.pixelColor(shot.width()*3/4, point.y()) != QColor(Qt::red));
    point.ry() += 3;
    click(view.viewport(), (point / shot.devicePixelRatio()));
    checkLaunch(log, {"https://example.test/a%20b?x=1&y=2#test"});
    expect(view.verticalScrollBar()->value() == 0);
    view.goToAnchor("目标");
    expect(view.verticalScrollBar()->value() > 0);
    view.goToAnchor({});
    expect(view.verticalScrollBar()->value() == 0);
}};
