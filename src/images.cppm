module;
#include <QBuffer>
#include <QCache>
#include <QFileInfo>
#include <QImageReader>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QSet>
#include <QTimer>

export module leaf.images;
import std;
import leaf.links;

export namespace leaf {
class Pictures {
    static constexpr qint64 maxBytes = 64 * 1024 * 1024;
    QCache<QString, QImage> cache{32768};
    QSet<QString> pending;
    QHash<QString, QImage> visible;
    QSet<QString> painted;
    std::unique_ptr<QNetworkAccessManager> network;

    static QImage decode(QImageReader& input) {
        input.setAutoTransform(true);
        auto size = input.size();
        if (size.isEmpty() || qint64(size.width()) * size.height() > 64000000) return {};
        if (size.width() > 1800 || size.height() > 1800)
            input.setScaledSize(size.scaled(1800, 1800, Qt::KeepAspectRatio).expandedTo({1, 1}));
        return input.read();
    }
    void store(const QString& src, const QImage& image) {
        cache.insert(src, new QImage(image), 1 + image.sizeInBytes() / 1024);
    }

public:
    void reset() {
        // The manager owns the replies. No in-flight request or permission
        // should carry over to another document, even in the same directory.
        network.reset();
        pending.clear();
        visible.clear();
        painted.clear();
        cache.clear();
    }
    bool enabled() const { return bool(network); }
    bool loaded(const QString& src) const { return visible.contains(src) || (cache.contains(src) && !failed(src)); }
    bool failed(const QString& src) const {
        auto image = cache.object(src);
        return image && image->isNull();
    }
    void enable(const QString& src) {
        if (!network) network = std::make_unique<QNetworkAccessManager>();
        cache.remove(src); // A click on a failed image retries just that URL.
    }
    QImage get(const QString& src, const QString& folder) {
        if (auto found = cache.object(src)) return *found;
        if (visible.contains(src)) return visible.value(src);
        auto path = localPath(QUrl(src), folder);
        if (path.isEmpty()) return {};
        QFileInfo info(path);
        QImage image;
        if (info.isFile() && info.size() <= maxBytes) {
            QImageReader input(path);
            image = decode(input);
        }
        store(src, image);
        return image;
    }

    // A row of large originals can exceed the decode cache. Keep only
    // screen-sized copies while visible so eviction cannot loop downloads.
    void keepVisible(const QString& src, const QImage& image, QSize pixels) {
        if (!network || !webUrl(QUrl(src))) return;
        painted.insert(src);
        if (visible.contains(src)) return;
        visible.insert(src, image.width() > pixels.width() || image.height() > pixels.height()
            ? image.scaled(pixels, Qt::IgnoreAspectRatio, Qt::SmoothTransformation) : image);
    }
    void finishPaint() {
        if (!network) return;
        visible.removeIf([this](auto it) { return !painted.contains(it.key()); });
        painted.clear();
    }

    // Only painted placeholders request a download. Each completion schedules
    // a repaint, which also lets the next visible image take a free slot.
    void request(const QString& src, std::function<void()> repaint) {
        if (!network || cache.contains(src) || pending.contains(src) || pending.size() >= 4) return;
        QUrl url(src);
        if (!webUrl(url)) return;
        pending.insert(src);
        QNetworkRequest req(url);
        req.setMaximumRedirectsAllowed(5);
        req.setAttribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Manual);
        req.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);
        auto reply = network->get(req);
        auto deadline = new QTimer(reply);
        deadline->setSingleShot(true);
        QObject::connect(deadline, &QTimer::timeout, reply, &QNetworkReply::abort);
        deadline->start(15000);
        reply->setReadBufferSize(maxBytes + 1);
        QObject::connect(reply, &QNetworkReply::metaDataChanged, reply, [reply] {
            if (reply->header(QNetworkRequest::ContentLengthHeader).toLongLong() > maxBytes)
                reply->abort();
        });
        QObject::connect(reply, &QNetworkReply::readyRead, reply, [reply] {
            if (reply->bytesAvailable() > maxBytes) reply->abort();
        });
        QObject::connect(reply, &QNetworkReply::finished, network.get(), [this, reply, src, repaint] {
            pending.remove(src);
            QImage image;
            if (reply->error() == QNetworkReply::NoError && reply->bytesAvailable() <= maxBytes) {
                auto bytes = reply->readAll();
                QBuffer buffer(&bytes);
                buffer.open(QIODevice::ReadOnly);
                QImageReader input(&buffer);
                image = decode(input);
            }
            reply->deleteLater();
            store(src, image);
            repaint();
        });
    }
};
}
