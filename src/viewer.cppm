module;
#include <cstdio>
#include <QFile>
#include <QFileInfo>
#include <QGraphicsView>
#include <QImageReader>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QScreen>
#include <QWheelEvent>

export module leaf.viewer;
import leaf.images;

export namespace leaf {
// A separate, read-only window. It never creates a document or writes settings.
class ImageViewer final : public QGraphicsView {
    QGraphicsScene canvas;
    bool fitting = true;

    void fit() {
        fitting = true;
        resetTransform();
        if (canvas.sceneRect().width() > viewport()->width() ||
            canvas.sceneRect().height() > viewport()->height())
            fitInView(canvas.sceneRect(), Qt::KeepAspectRatio);
        centerOn(canvas.sceneRect().center());
    }
    void zoom(double factor) {
        fitting = false;
        auto current = transform().m11();
        auto change = qBound(qMin(current, 0.01), current * factor, 32.0) / current;
        scale(change, change);
    }

protected:
    void resizeEvent(QResizeEvent* event) override {
        QGraphicsView::resizeEvent(event);
        if (fitting) fit();
    }
    void wheelEvent(QWheelEvent* event) override {
        if (auto delta = event->angleDelta().y()) zoom(delta > 0 ? 1.25 : 0.8);
        event->accept();
    }
    void mouseDoubleClickEvent(QMouseEvent* event) override {
        if (event->button() != Qt::LeftButton) return;
        if (fitting) { fitting = false; resetTransform(); }
        else fit();
    }
    void keyPressEvent(QKeyEvent* event) override {
        if (event->key() == Qt::Key_Escape || event->matches(QKeySequence::Close)) close();
        else if (event->key() == Qt::Key_0) fit();
        else if (event->key() == Qt::Key_Plus || event->key() == Qt::Key_Equal) zoom(1.25);
        else if (event->key() == Qt::Key_Minus) zoom(0.8);
        else QGraphicsView::keyPressEvent(event);
    }

public:
    ImageViewer() {
        setScene(&canvas);
        setFrameShape(QFrame::NoFrame);
        setBackgroundBrush(QColor("#202322"));
        setRenderHint(QPainter::SmoothPixmapTransform);
        setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        setDragMode(ScrollHandDrag);
        setTransformationAnchor(AnchorUnderMouse);
    }
    bool open(const QString& path) {
        QFile file(path);
        if (path == "-") {
            if (!file.open(stdin, QIODevice::ReadOnly)) return false;
        } else if (!QFileInfo(path).isFile() || !file.open(QIODevice::ReadOnly)) return false;
        if (file.size() > maxImageBytes) return false;
        QImageReader input(&file);
        auto image = decodeImage(input);
        if (image.isNull()) return false;
        canvas.clear();
        canvas.addPixmap(QPixmap::fromImage(image));
        canvas.setSceneRect(image.rect());
        setWindowTitle((path == "-" ? QString("网络图片") : QFileInfo(path).fileName()) + "  —  Leaf");
        auto bounds = screen()->availableGeometry().size() * 0.85;
        resize(image.size().expandedTo({480, 320}).boundedTo(bounds));
        fit();
        return true;
    }
};
}
