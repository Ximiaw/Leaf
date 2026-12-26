#include <QApplication>
#include <QDir>
#include <QGraphicsView>
#include <QKeyEvent>
#include <QTemporaryDir>
import mcpplibs.mtest;
import leaf.viewer;
using namespace mcpplibs::mtest;

UTest viewer{"image-only view fits the original, zooms, resets and closes", [] {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    int argc = 1;
    char name[] = "test_viewer";
    char* argv[] = {name, nullptr};
    QApplication app(argc, argv);
    QTemporaryDir dir;
    auto path = dir.filePath("原始 设定图.PNG");
    QImage image(2000, 1000, QImage::Format_RGB32);
    image.fill(Qt::red);
    expect(image.save(path));
    leaf::ImageViewer viewer;
    expect(!viewer.open(dir.filePath("missing.png")));
    expect(viewer.open(path));
    viewer.resize(520, 320);
    viewer.show();
    QApplication::processEvents();
    expect(viewer.sceneRect().size() == QSizeF(2000, 1000));
    auto shot = viewer.viewport()->grab().toImage();
    auto shots = qEnvironmentVariable("LEAF_SHOTS");
    if (!shots.isEmpty()) {
        expect(QDir().mkpath(shots));
        expect(shot.save(shots + "/viewer.png"));
    }
    expect(shot.pixelColor(shot.rect().center()) == QColor(Qt::red));
    expect(shot.pixelColor(shot.width()/2, 1) != QColor(Qt::red));
    auto key = [&](int code) {
        QKeyEvent event(QEvent::KeyPress, code, Qt::NoModifier);
        QApplication::sendEvent(&viewer, &event);
    };
    auto fit = viewer.transform().m11();
    expect(fit > 0 && fit < 1);
    key(Qt::Key_Plus);
    expect(viewer.transform().m11() > fit);
    key(Qt::Key_0);
    expect(qFuzzyCompare(viewer.transform().m11(), fit));
    key(Qt::Key_Escape);
    expect(!viewer.isVisible());
}};
