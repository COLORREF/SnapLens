#pragma once

#include <QRect>

namespace Capture {

// 两端都计入实际选区，保留 Qt 逻辑坐标供裁剪、尺寸和工具栏使用。
QRect dragBounds(QPoint start, QPoint end);

// 以下均为本屏物理像素。十字线的交点矩形同时确定横、竖两条线的覆盖范围。
QRect crosshairCenter(QPoint pixel, int thickness);
QRect dragFrame(QRect crop, QPoint anchor, const QRect& cross);

} // namespace Capture
