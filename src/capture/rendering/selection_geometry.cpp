#include "selection_geometry.h"
#include "ui/theme/metrics.h"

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

int selectionBorder(qreal scale)
{
    return qMax(1, qRound(SnapUi::Dim::SelectionBorder * scale));
}

std::array<FrameGrip, 8> frameGrips(QRect crop, QRect screen, qreal scale)
{
    // 正常贴在边线外侧。贴屏时向内收，窄选区按各轴独立缩短，留出拖动边框的空隙。
    const int t = qMin(qRound(5 * scale), qMax(1, qMin(crop.width(), crop.height()) / 3));
    const QRect outer = crop.adjusted(-t, -t, t, t).intersected(screen);
    const int w = qMin(qRound(24 * scale), qMax(t, outer.width() / 5));
    const int h = qMin(qRound(24 * scale), qMax(t, outer.height() / 5));
    const int l = outer.left(), r = outer.right() + 1;
    const int u = outer.top(), b = outer.bottom() + 1;
    const int x = crop.center().x() - (w - 1) / 2;
    const int y = crop.center().y() - (h - 1) / 2;
    return {{
        {Qt::LeftEdge  | Qt::TopEdge,    {l, u, w, t},         {l, u, t, h}},
        {Qt::TopEdge,                    {x, u, w, t},         {}},
        {Qt::RightEdge | Qt::TopEdge,    {r - w, u, w, t},     {r - t, u, t, h}},
        {Qt::RightEdge,                  {},                   {r - t, y, t, h}},
        {Qt::RightEdge | Qt::BottomEdge, {r - w, b - t, w, t}, {r - t, b - h, t, h}},
        {Qt::BottomEdge,                 {x, b - t, w, t},     {}},
        {Qt::LeftEdge  | Qt::BottomEdge, {l, b - t, w, t},     {l, b - h, t, h}},
        {Qt::LeftEdge,                   {},                   {l, y, t, h}}
    }};
}

FrameHit frameHit(QRect crop, QRect screen, qreal scale, QPoint point)
{
    const int depth = qRound(5 * scale);
    const auto core = crop.adjusted(depth, depth, -depth, -depth);
    if (crop.isEmpty() || !crop.adjusted(-depth, -depth, depth, depth).contains(point)
        || (!core.isEmpty() && core.contains(point))) return {};
    const int line = selectionBorder(scale);
    for (const auto& grip : frameGrips(crop, screen, scale)) {
        if ((!grip.horizontal.isEmpty() && grip.horizontal.adjusted(0, -line, 0, line).contains(point))
            || (!grip.vertical.isEmpty() && grip.vertical.adjusted(-line, 0, line, 0).contains(point)))
            return {grip.edges, false};
    }
    const auto inside = crop.adjusted(line, line, -line, -line);
    return {{}, inside.isEmpty() || !inside.contains(point)};
}

} // namespace Capture
