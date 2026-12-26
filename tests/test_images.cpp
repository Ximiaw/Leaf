#include "reader_input.hpp"
#include <QBuffer>
#include <QDir>
#include <QElapsedTimer>
#include <QImage>
#include <QNetworkProxy>
#include <QScrollBar>
#include <QSslSocket>
#include <QTcpServer>
#include <QTcpSocket>
#include <QThread>
import mcpplibs.mtest;
import leaf.reader;
using namespace mcpplibs::mtest;

namespace {
bool waitFor(auto condition, int limit = 3000) {
    QElapsedTimer timer;
    timer.start();
    do {
        QApplication::processEvents();
        if (condition()) return true;
        QThread::msleep(5);
    } while (timer.elapsed() < limit);
    return false;
}

int redHeight(QWidget* view) {
    auto shot = view->grab().toImage();
    int red = 0;
    for (int y = 0; y < shot.height(); ++y)
        if (shot.pixelColor(shot.width()/2, y) == QColor(Qt::red)) ++red;
    return qRound(red / shot.devicePixelRatio());
}
}

UTest images{"network images require a click per document, share requests and retry failures", [] {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    int argc = 1;
    char name[] = "test_images";
    char* argv[] = {name, nullptr};
    QApplication app(argc, argv);
    QNetworkProxy::setApplicationProxy(QNetworkProxy::NoProxy);
    expect(QSslSocket::supportsSsl());
    QTcpServer server;
    expect(server.listen(QHostAddress::LocalHost));
    if (!server.isListening()) return;
    auto base = QString("http://127.0.0.1:%1/").arg(server.serverPort());
    QImage red(128, 64, QImage::Format_RGB32);
    red.fill(Qt::red);
    QBuffer png;
    png.open(QIODevice::WriteOnly);
    expect(red.save(&png, "PNG"));
    int first = 0, second = 0, retry = 0, slow = 0;
    bool disconnected = false;
    QObject::connect(&server, &QTcpServer::newConnection, [&] {
        auto socket = server.nextPendingConnection();
        QObject::connect(socket, &QTcpSocket::readyRead, socket, [&, socket] {
            if (!socket->peek(socket->bytesAvailable()).contains("\r\n\r\n")) return;
            auto request = socket->readAll();
            if (request.startsWith("GET /first ")) ++first;
            else if (request.startsWith("GET /second ")) ++second;
            else if (request.startsWith("GET /retry ")) {
                if (!retry++) {
                    socket->write("HTTP/1.1 200 OK\r\nContent-Length: 67108865\r\n\r\n");
                    return; // The client should reject the advertised size immediately.
                }
            } else if (request.startsWith("GET /slow ")) {
                ++slow;
                QObject::connect(socket, &QTcpSocket::disconnected, [&] { disconnected = true; });
                return;
            } else expect(false);
            socket->write("HTTP/1.1 200 OK\r\nContent-Type: image/png\r\nConnection: close\r\n"
                          "Content-Length: " + QByteArray::number(png.size()) + "\r\n\r\n" + png.data());
            socket->disconnectFromHost();
        });
    });
    leaf::Reader reader;
    reader.resize(540, 420);
    reader.show();
    auto view = reader.viewport();
    QPoint center(view->width()/2, 55);
    auto document = QString("[![图](%1first)](#末尾)\n\n![](%1first)\n\n![](%1second)\n\n").arg(base)
                    + QString("正文\n\n").repeated(30) + "# 末尾";
    reader.render(document, {});
    expect(redHeight(view) == 0);
    auto shots = qEnvironmentVariable("LEAF_SHOTS");
    if (!shots.isEmpty()) {
        expect(QDir().mkpath(shots));
        expect(reader.grab().save(shots + "/offline.png"));
    }
    expect(!waitFor([&] { return first || second; }, 100));
    click(view, center);
    expect(waitFor([&] { return redHeight(view) == 3 * 64; }));
    if (!shots.isEmpty()) expect(reader.grab().save(shots + "/loaded.png"));
    expect(first == 1 && second == 1 && reader.verticalScrollBar()->value() == 0);
    click(view, center);
    expect(reader.verticalScrollBar()->value() > 0);

    reader.render("![重试](" + base + "retry)", {});
    expect(!waitFor([&] { return retry; }, 100));
    click(view, center);
    expect(waitFor([&] { return retry == 1; }));
    expect(!waitFor([&] { return retry > 1; }, 100));
    click(view, center);
    expect(waitFor([&] { return redHeight(view) == 64; }));
    expect(retry == 2);

    reader.render("![](" + base + "slow)", {});
    click(view, center);
    expect(waitFor([&] { return slow == 1; }));
    reader.render(document, {});
    expect(waitFor([&] { return disconnected; }));
    expect(redHeight(view) == 0);
    expect(!waitFor([&] { return first > 1 || second > 1; }, 100));

    // The three decoded PNGs together exceed the 32 MiB cache.
    QImage large(1800, 1800, QImage::Format_RGB32);
    large.fill(Qt::red);
    png.seek(0);
    expect(large.save(&png, "PNG"));
    reader.render(QString("|A|B|C|\n|--|--|--|\n|![](%1first)|![](%1second)|![](%1retry)|").arg(base), {});
    click(view, {100, 100});
    auto fullRow = [&] {
        auto shot = view->grab().toImage();
        for (int x : {100, 260, 420})
            if (shot.pixelColor(QPoint(x, 120) * shot.devicePixelRatio()) != QColor(Qt::red)) return false;
        return true;
    };
    expect(waitFor(fullRow));
    auto requests = first + second + retry;
    expect(!waitFor([&] { return !fullRow() || first + second + retry > requests; }, 150));
}};
