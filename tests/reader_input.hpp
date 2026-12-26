#pragma once
#include <QApplication>
#include <QMouseEvent>
#include <QWidget>

inline void click(QWidget* view, QPoint point) {
    for (auto type : {QEvent::MouseButtonPress, QEvent::MouseButtonRelease}) {
        QMouseEvent event(type, point, view->mapToGlobal(point), Qt::LeftButton,
                          type == QEvent::MouseButtonPress ? Qt::LeftButton : Qt::NoButton, {});
        QApplication::sendEvent(view, &event);
    }
}
