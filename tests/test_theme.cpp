#include <QApplication>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusVariant>
#include <QDBusVirtualObject>
#include <QDir>
#include <QElapsedTimer>
#include <QMenu>
#include <QPlainTextEdit>
#include <QProcess>
#include <QSaveFile>
#include <QScrollBar>
#include <QSettings>
#include <QTemporaryDir>
#include <QThread>
#include <QToolButton>
import mcpplibs.mtest;
import leaf.window;
using namespace mcpplibs::mtest;

namespace {
constexpr auto portalPath = "/org/freedesktop/portal/desktop";
constexpr auto portalInterface = "org.freedesktop.portal.Settings";

struct Portal : QDBusVirtualObject {
    uint scheme = 1;
    QString introspect(const QString&) const override { return {}; }
    bool handleMessage(const QDBusMessage& msg, const QDBusConnection& bus) override {
        if (msg.interface() != portalInterface || msg.member() != "Read" ||
            msg.arguments() != QVariantList{"org.freedesktop.appearance", "color-scheme"}) return false;
        auto inner = QVariant::fromValue(QDBusVariant(scheme));
        return bus.send(msg.createReply(QVariant::fromValue(QDBusVariant(inner))));
    }
    void change(uint value) {
        scheme = value;
        auto msg = QDBusMessage::createSignal(portalPath, portalInterface, "SettingChanged");
        msg << "org.freedesktop.appearance" << "color-scheme" << QVariant::fromValue(QDBusVariant(value));
        expect(QDBusConnection::sessionBus().send(msg));
    }
};

bool waitFor(auto condition) {
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < 1500) {
        QApplication::processEvents();
        if (condition()) return true;
        QThread::msleep(5);
    }
    return false;
}

void choose(leaf::Window& w, const QString& name) {
    bool found = false;
    QMetaObject::invokeMethod(&w, [&] {
        auto popup = qobject_cast<QMenu*>(QApplication::activePopupWidget());
        if (!popup) return;
        for (auto item : popup->actions()) {
            if (!item->menu()) continue;
            for (auto option : item->menu()->actions()) {
                if (option->text() == name) {
                    option->trigger();
                    found = true;
                }
            }
        }
        popup->close();
    }, Qt::QueuedConnection);
    w.findChild<QToolButton*>("more")->click();
    expect(found);
}
}

UTest theme{"follow portal changes and synchronize theme choices without reopening documents", [] {
    QTemporaryDir dir;
    QProcess daemon;
    daemon.start("dbus-daemon", {"--session", "--nofork", "--print-address=1"});
    auto ready = daemon.waitForReadyRead(3000);
    expect(ready);
    if (!ready) return;
    qputenv("DBUS_SESSION_BUS_ADDRESS", daemon.readLine().trimmed());
    qputenv("QT_QPA_PLATFORM", "offscreen");
    qputenv("XDG_CONFIG_HOME", dir.path().toUtf8());
    int argc = 1;
    char name[] = "test_theme";
    char* argv[] = {name, nullptr};
    QApplication app(argc, argv);
    app.setOrganizationName("LeafTests");
    Portal portal;
    auto bus = QDBusConnection::sessionBus();
    expect(bus.registerVirtualObject(portalPath, &portal));
    expect(bus.registerService("org.freedesktop.portal.Desktop"));

    leaf::Window first, second;
    first.show();
    second.show();
    auto editor = first.findChild<QPlainTextEdit*>("editor");
    auto reader = second.findChild<QAbstractScrollArea*>("reader");
    auto other = second.findChild<QPlainTextEdit*>("editor");
    auto text = QString("一段未保存的文字 **Leaf**\n\n").repeated(100);
    editor->insertPlainText(text);
    editor->selectAll();
    other->insertPlainText(text);
    expect(second.switchMode());
    auto matches = [&](const char* color) {
        return first.palette().window().color() == QColor(color)
            && editor->palette().base().color() == QColor(color)
            && reader->palette().base().color() == QColor(color);
    };
    auto dark = [&] { return matches("#1c211f"); };
    auto light = [&] { return matches("#fcfbf8"); };
    auto pixels = [&](const char* color, QString name) {
        for (auto view : {editor->viewport(), reader->viewport()}) {
            auto shot = view->grab().toImage();
            expect(shot.pixelColor(3, 3) == QColor(color));
        }
        auto shots = qEnvironmentVariable("LEAF_SHOTS");
        if (!shots.isEmpty()) {
            expect(QDir().mkpath(shots));
            expect(second.grab().save(shots + "/" + name + ".png"));
            expect(first.grab().save(shots + "/" + name + "-editor.png"));
        }
    };
    expect(dark());
    QApplication::processEvents();
    auto scroll = reader->verticalScrollBar();
    scroll->setValue(531);
    QApplication::processEvents();
    int position = scroll->value();
    expect(position > 0);
    pixels("#1c211f", "system-dark");
    portal.change(2);
    expect(waitFor(light));
    pixels("#fcfbf8", "system-light");
    portal.change(1);
    expect(waitFor(dark));
    pixels("#1c211f", "system-restored");
    choose(first, "浅色");
    expect(waitFor(light));
    pixels("#fcfbf8", "manual-light");
    portal.change(2);
    portal.change(1);
    QApplication::processEvents();
    expect(light());
    choose(second, "跟随系统");
    expect(waitFor(dark));
    choose(first, "深色");
    portal.change(2);
    QApplication::processEvents();
    expect(dark());
    // Simulate an atomic preferences save by a different Leaf process.
    QSaveFile config(QSettings().fileName());
    expect(config.open(QFile::WriteOnly));
    config.write("[General]\ntheme=0\npixels=19\n");
    expect(config.commit());
    expect(waitFor(light));
    expect(scroll->value() == position);
    expect(editor->document()->isModified() && editor->textCursor().hasSelection());
    expect(editor->toPlainText() == text);
    editor->undo();
    expect(editor->toPlainText().isEmpty());
    daemon.terminate();
    daemon.waitForFinished(2000);
}};
