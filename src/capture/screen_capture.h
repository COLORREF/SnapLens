#ifndef SNAPLENS_CAPTURE_SCREEN_CAPTURE_H
#define SNAPLENS_CAPTURE_SCREEN_CAPTURE_H

#include <QScreen>
#include <QPixmap>
#include <QRect>
#include <QPointF>
#include <QVector>

struct ScreenShot {
    QScreen* screen = nullptr;
    QPixmap   pixmap;
    QRect     geometry;
    qreal     devicePixelRatio = 1.0;

    qreal dpr() const { return devicePixelRatio; }

    // Windows Qt 6 保留显示器的原生桌面原点，只有尺寸按 DPR 缩放。
    // 不累加其他屏幕的宽高，左侧和上方屏幕可有负坐标。
    QPointF physicalOrigin() const { return geometry.topLeft(); }
    QRect pixelRect(const QRect& localRect) const;
};

class CapturedDesktop {
public:
    CapturedDesktop();

    QVector<ScreenShot> shots;

    static QPixmap crop(const ScreenShot& shot, const QRect& localRect);
};

#endif // SNAPLENS_CAPTURE_SCREEN_CAPTURE_H