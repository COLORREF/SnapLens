#include "selection_geometry.h"

namespace Capture {

QRect dragBounds(QPoint start, QPoint end)
{
    return {QPoint(qMin(start.x(), end.x()), qMin(start.y(), end.y())),
            QPoint(qMax(start.x(), end.x()), qMax(start.y(), end.y()))};
}

QRect crosshairCenter(QPoint pixel, int thickness)
{
    const int half = thickness / 2;
    return {pixel - QPoint(half, half), QSize(thickness, thickness)};
}

QRect dragFrame(QRect crop, QPoint anchor, const QRect& cross)
{
    if (crop.isEmpty() || cross.isEmpty()) return crop;

    // QRect 包含末端像素。向起点一侧收边，让蓝框紧贴十字线且不共用像素。
    if (anchor.x() < cross.left()) crop.setRight(cross.left() - 1);
    else if (anchor.x() > cross.right()) crop.setLeft(cross.right() + 1);
    else return {};

    if (anchor.y() < cross.top()) crop.setBottom(cross.top() - 1);
    else if (anchor.y() > cross.bottom()) crop.setTop(cross.bottom() + 1);
    else return {};

    return crop;
}

} // namespace Capture
