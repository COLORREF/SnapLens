#include "screen_capture.h"
#include <QGuiApplication>
#include <QPoint>

CapturedDesktop::CapturedDesktop()
{
    const auto screens = QGuiApplication::screens();
    for (QScreen* screen : screens) {
        QPixmap pixmap = screen->grabWindow(0);
        if (pixmap.isNull())
            continue;
        ScreenShot shot;
        shot.screen = screen;
        shot.pixmap = pixmap;
        shot.geometry = screen->geometry();
        shot.devicePixelRatio = screen->devicePixelRatio();
        shots.append(shot);
    }
}

QRect ScreenShot::pixelRect(const QRect& localRect) const
{
    return QRectF(localRect.x() * dpr(), localRect.y() * dpr(),
                  localRect.width() * dpr(), localRect.height() * dpr())
        .toAlignedRect().intersected(pixmap.rect());
}

QPixmap CapturedDesktop::crop(const ScreenShot& shot, const QRect& localRect)
{
    const auto phys = shot.pixelRect(localRect);
    if (phys.isEmpty()) return {}; // Qt copy(empty) otherwise copies the whole screen.
    QPixmap out = shot.pixmap.copy(phys);
    out.setDevicePixelRatio(shot.dpr());
    return out;
}