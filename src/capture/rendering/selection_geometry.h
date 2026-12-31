#pragma once

#include <QRect>
#include <array>

namespace Capture {

// 两端都计入实际选区，保留 Qt 逻辑坐标供裁剪、尺寸和工具栏使用。
QRect dragBounds(QPoint start, QPoint end);

// 以下均为本屏物理像素。十字线的交点矩形同时确定横、竖两条线的覆盖范围。
QRect crosshairCenter(QPoint pixel, int thickness);
QRect dragFrame(QRect crop, QPoint anchor, const QRect& cross);

// 四角各由两条相接的圆角短条组成，边中点只有一条。绘制与鼠标命中共用物理像素位置。
struct FrameGrip {
    Qt::Edges edges;
    QRect horizontal, vertical;
};
struct FrameHit {
    Qt::Edges resize;
    bool move = false;
};
int selectionBorder(qreal scale);
std::array<FrameGrip, 8> frameGrips(QRect crop, QRect screen, qreal scale);
FrameHit frameHit(QRect crop, QRect screen, qreal scale, QPoint point);

} // namespace Capture
