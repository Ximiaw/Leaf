#include "reader_input.hpp"
#include <QElapsedTimer>
#include <QFile>
#include <QImage>
#include <QScrollBar>
#include <QTemporaryDir>
#include <QThread>
#include <QUrl>
import mcpplibs.mtest;
import leaf.links;
import leaf.reader;
using namespace mcpplibs::mtest;

namespace {
// Capture argv from the actual child process without opening desktop apps.
void checkLaunch(const QString& log, const QStringList& args) {
    QFile file(log);
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < 3000) {
        QApplication::processEvents();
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
        script.write("#!/bin/sh\n");
        if (path == reader)
            script.write("if [ \"$3\" = - ]; then /bin/cat > \"$LEAF_LOG.png\"; fi\n");
        else
            script.write("if [ -n \"$LEAF_TEST_NO_VIEWER\" ]; then exit 4; fi\n");
        script.write("printf '%s\\n' \"$$\" \"$@\" > \"$LEAF_LOG\"\n");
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
    auto original = dir.filePath("o.png");
    expect(red.save(original));
    expect(leaf::openLink(QUrl::fromLocalFile(original), {}, reader));
    checkLaunch(log, {original});
    // A 2 x 2 red WebP, even on machines without Qt's optional WebP plugin.
    QFile webp(dir.filePath("图.WEBP"));
    expect(webp.open(QFile::WriteOnly));
    webp.write(QByteArray::fromBase64("UklGRhwAAABXRUJQVlA4TA8AAAAvAUAAAAcQ/Y/+ByKi/wEA"));
    webp.close();
    expect(leaf::openLink(QUrl("图.WEBP"), dir.path(), reader));
    checkLaunch(log, {webp.fileName()});
    expect(leaf::openCachedImage(red, reader));
    checkLaunch(log, {"--image", "--", "-"});
    expect(QImage(log + ".png").pixelColor(20, 20) == QColor(Qt::red));
    expect(QFile::copy(dir.filePath("xdg-open"), dir.filePath("fake.png")));
    expect(!leaf::openLink(QUrl("fake.png"), dir.path(), reader));
    expect(!leaf::openLink(QUrl("missing.png"), dir.path(), reader));
    leaf::Reader view;
    view.resize(600, 420);
    view.show();
    view.render("[打开网页](https://example.test/page?name=leaf&amp;lang=zh)", {});
    QApplication::processEvents();
    click(view.viewport(), {42, 55});
    checkLaunch(log, {"https://example.test/page?name=leaf&lang=zh"});
    view.render("[原始设定图](o.png)", dir.path());
    QApplication::processEvents();
    click(view.viewport(), {42, 55});
    checkLaunch(log, {original});
    view.render("![图](<示例 图.png>)", dir.path());
    QApplication::processEvents();
    click(view.viewport(), {300, 90});
    checkLaunch(log, {dir.filePath("示例 图.png")});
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
    click(view.viewport(), point / shot.devicePixelRatio());
    checkLaunch(log, {"https://example.test/a%20b?x=1&y=2#test"});
    expect(view.verticalScrollBar()->value() == 0);
    view.goToAnchor("目标");
    expect(view.verticalScrollBar()->value() > 0);
    view.goToAnchor({});
    expect(view.verticalScrollBar()->value() == 0);

    // Missing association and missing launcher both use a separate Leaf.
    qputenv("LEAF_TEST_NO_VIEWER", "1");
    expect(leaf::openLink(QUrl("o.png"), dir.path(), reader));
    checkLaunch(log, {"--image", "--", original});
    qputenv("PATH", dir.filePath("empty").toUtf8());
    expect(leaf::openLink(QUrl("o.png"), dir.path(), reader));
    checkLaunch(log, {"--image", "--", original});
}};
