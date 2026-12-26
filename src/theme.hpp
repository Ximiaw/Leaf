#pragma once

#include <QApplication>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusServiceWatcher>
#include <QDBusVariant>
#include <QDir>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QPalette>
#include <QSettings>
#include <QStyleHints>
#include <QTimer>

namespace leaf {

class Theme final : public QObject {
    static constexpr auto service = "org.freedesktop.portal.Desktop";
    static constexpr auto path = "/org/freedesktop/portal/desktop";
    static constexpr auto interface = "org.freedesktop.portal.Settings";
    static constexpr auto group = "org.freedesktop.appearance";
    static constexpr auto key = "color-scheme";

    QSettings& settings;
    QFileSystemWatcher config;
    QTimer refresh;
    int mode;
    bool night = false;

    static Qt::ColorScheme desktopScheme() {
        auto bus = QDBusConnection::sessionBus();
        if (!bus.isConnected()) return Qt::ColorScheme::Unknown;
        // Read works on both old and new portals. Bound the first paint wait
        // and unwrap the nested variant returned by older implementations.
        auto request = QDBusMessage::createMethodCall(service, path, interface, "Read");
        request << group << key;
        auto reply = bus.call(request, QDBus::Block, 60);
        if (reply.type() != QDBusMessage::ReplyMessage) return Qt::ColorScheme::Unknown;
        auto value = reply.arguments().value(0);
        while (value.metaType() == QMetaType::fromType<QDBusVariant>())
            value = value.value<QDBusVariant>().variant();
        switch (value.toUInt()) {
        case 1: return Qt::ColorScheme::Dark;
        case 2: return Qt::ColorScheme::Light;
        default: return Qt::ColorScheme::Unknown;
        }
    }

    bool resolve() const {
        if (mode) return mode == 2;
        auto scheme = desktopScheme();
        if (scheme == Qt::ColorScheme::Unknown) scheme = qApp->styleHints()->colorScheme();
        if (scheme != Qt::ColorScheme::Unknown) return scheme == Qt::ColorScheme::Dark;
        auto palette = qApp->palette();
        return palette.window().color().lightness() < palette.windowText().color().lightness();
    }

    int preference() const { return qBound(0, settings.value("theme", 0).toInt(), 2); }

public:
    explicit Theme(QSettings& preferences) : settings(preferences), mode(preference()) {}
    bool dark() const { return night; }
    int selected() const { return mode; }

    void watch(auto apply) {
        refresh.setSingleShot(true);
        auto update = [this, apply] {
            bool next = resolve();
            if (next == night) return;
            night = next;
            apply();
        };
        connect(&refresh, &QTimer::timeout, this, update);
        auto bus = QDBusConnection::sessionBus();
        if (bus.isConnected()) {
            // Coalesce portal and Qt notifications from the same switch.
            bus.connect(service, path, interface, "SettingChanged", {group, key}, {},
                        &refresh, SLOT(start()));
            auto portal = new QDBusServiceWatcher(service, bus, QDBusServiceWatcher::WatchForOwnerChange, this);
            connect(portal, &QDBusServiceWatcher::serviceOwnerChanged, this, [this] { refresh.start(); });
        }
        connect(qApp->styleHints(), &QStyleHints::colorSchemeChanged, this, [this] { refresh.start(); });

        // QSettings replaces the file atomically. Watch its parent so even the
        // first save and subsequent replacements reach other Leaf processes.
        auto dir = QFileInfo(settings.fileName()).absolutePath();
        if (QDir().mkpath(dir)) config.addPath(dir);
        connect(&config, &QFileSystemWatcher::directoryChanged, this, [this, update] {
            settings.sync();
            int next = preference();
            if (mode == next) return;
            mode = next;
            update();
        });
        night = resolve();
    }

    void select(int value) {
        mode = value;
        settings.setValue("theme", mode);
        settings.sync();
        refresh.start();
    }
};

} // namespace leaf
