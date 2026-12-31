#ifndef SNAPLENS_CAPTURE_SCREEN_CAPTURE_H
#define SNAPLENS_CAPTURE_SCREEN_CAPTURE_H

#include <QScreen>
#include <QPixmap>
#include <QRect>
#include <QPointF>
#include <QPointer>
#include <QVector>

struct ScreenShot {
    QPointer<QScreen> screen;
    QPixmap   pixmap;
    QRect     geometry;
    qreal     devicePixelRatio = 1.0;

    qreal dpr() const { return devicePixelRatio; }

    // Windows Qt 6 保留显示器的原生桌面原点，只有尺寸按 DPR 缩放。
    // 不累加其他屏幕的宽高，左侧和上方屏幕可有负坐标。
    QPointF physicalOrigin() const { return geometry.topLeft(); }
    QRect pixelRect(const QRect& localRect) const;
};

// 只记住本次运行中确认过的区域，不保留桌面图像或标注。换屏后不可误用旧坐标。
struct CaptureArea {
    QPointer<QScreen> screen;
    QSize size;
    qreal scale = 1;
    QRect pixels;

    bool matches(const ScreenShot& shot) const {
        return screen && screen == shot.screen && size == shot.pixmap.size()
            && qFuzzyCompare(scale, shot.dpr()) && !pixels.isEmpty() && shot.pixmap.rect().contains(pixels);
    }
};

class CapturedDesktop {
public:
    CapturedDesktop();

    QVector<ScreenShot> shots;

    static QPixmap crop(const ScreenShot& shot, const QRect& localRect);
};

#endif // SNAPLENS_CAPTURE_SCREEN_CAPTURE_H
