#include "selection_renderer.h"
#include "annotations.h"
#include "selection_geometry.h"
#include "capture/editor.h"
#include "capture/screen_capture.h"
#include "ui/theme/theme.h"

#include <QPainter>

namespace Capture {
namespace {

// 遮罩和描边都用不重叠的整数矩形，避免分数缩放下画笔跨越半个像素。
void fillAround(QPainter& p, const QRect& outer, const QRect& inner, const QColor& color)
{
    if (inner.isEmpty()) {
        p.fillRect(outer, color);
        return;
    }
    p.fillRect(outer.x(), outer.y(), outer.width(), inner.top() - outer.top(), color);
    p.fillRect(outer.x(), inner.bottom() + 1, outer.width(), outer.bottom() - inner.bottom(), color);
    p.fillRect(outer.x(), inner.y(), inner.left() - outer.left(), inner.height(), color);
    p.fillRect(inner.right() + 1, inner.y(), outer.right() - inner.right(), inner.height(), color);
}

void drawOutsideMask(QPainter& p, const Editor& editor, const QRect& screen, const QRect& frame)
{
    const auto mask = SnapUi::OverlayColor::mask;
    const int opacity = editor.highlightOpacity();
    QPainterPath lights;
    lights.setFillRule(Qt::WindingFill);
    if (opacity > 0) {
        for (const auto& mark : editor.marks()) {
            if (mark.layer() == Layer::Highlight && !frame.contains(dragBounds(mark.start, mark.end)))
                lights.addPath(mark.highlightPath());
        }
    }
    if (lights.isEmpty()) {
        fillAround(p, screen, frame, mask);
        return;
    }

    // 亮区靠与周围的明暗差显形。只减弱框外亮区的蒙层，始终保留一部分暗色提示。
    // 在已合成的画面上处理，不重画底图，以免覆盖笔迹或露出已遮挡的内容。
    auto dimmed = mask;
    dimmed.setAlphaF(mask.alphaF() * (1. - .75 * opacity / 100.));
    QPainterPath area;
    area.addRect(QRectF(screen));
    p.save();
    p.setClipRegion(QRegion(screen).subtracted(frame), Qt::IntersectClip);
    p.setRenderHint(QPainter::Antialiasing);
    p.fillPath(area.subtracted(lights), mask);
    p.fillPath(lights, dimmed);
    p.restore();
}

void drawBorder(QPainter& p, const QRect& frame, qreal scale, const QColor& color)
{
    const int width = qMax(1, qRound(scale));
    if (!frame.isEmpty())
        fillAround(p, frame, frame.adjusted(width, width, -width, -width), color);
}

void drawCrosshair(QPainter& p, const QRect& bounds, const QRect& cross, const CrosshairStyle& style)
{
    if (cross.isEmpty()) return;
    p.save();
    p.setClipRect(bounds, Qt::IntersectClip);
    if (style.invert) p.setCompositionMode(QPainter::CompositionMode_Difference);
    // 横线包含交点，竖线只画上下两段。反色和半透明模式都只合成一次。
    p.fillRect(bounds.x(), cross.y(), bounds.width(), cross.height(), style.color);
    if (cross.top() > bounds.top())
        p.fillRect(cross.x(), bounds.y(), cross.width(), cross.top() - bounds.top(), style.color);
    if (cross.bottom() < bounds.bottom())
        p.fillRect(cross.x(), cross.bottom() + 1, cross.width(), bounds.bottom() - cross.bottom(), style.color);
    p.restore();
}

} // namespace

void drawSelection(QPainter& painter, const ScreenShot& shot, const Editor& editor, const QRect& frame,
                   const QRect& cross, const CrosshairStyle& style)
{
    painter.save();
    painter.scale(1.0 / shot.dpr(), 1.0 / shot.dpr());
    const QRect screen = shot.pixmap.rect();
    painter.drawPixmap(screen, shot.pixmap, screen);
    drawAnnotationLayer(painter, editor, shot, frame);
    drawOutsideMask(painter, editor, screen, frame);
    drawCrosshair(painter, screen, cross, style);
    // frame 就是输出的像素矩形。描边只画在它外面，贴屏部分由绘图设备裁掉。
    const int line = selectionBorder(shot.dpr());
    if (!frame.isEmpty())
        fillAround(painter, frame.adjusted(-line, -line, line, line), frame, SnapUi::OverlayColor::selection);
    painter.restore();
}

void drawMagnifierGuides(QPainter& painter, qreal scale, const QRect& bounds,
                         QPoint center, const CrosshairStyle& style)
{
    painter.save();
    painter.scale(1.0 / scale, 1.0 / scale);
    drawCrosshair(painter, bounds, crosshairCenter(center, style.thickness), style);
    drawBorder(painter, bounds, scale, SnapUi::OverlayColor::selection);
    painter.restore();
}

void drawColorSwatch(QPainter& painter, qreal scale, QPointF origin, qreal side,
                     const QColor& sample, const QColor& border)
{
    // 标签动画会经过小数坐标。位置与边长分别取整，避免移动时方块宽高相差一个像素。
    const int pixels = qMax(1, qRound(side * scale));
    const QRect square((origin * scale).toPoint(), QSize(pixels, pixels));
    painter.save();
    painter.scale(1.0 / scale, 1.0 / scale);
    painter.setRenderHint(QPainter::Antialiasing, false);
    painter.fillRect(square, QColor::fromRgb(sample.rgb()));
    drawBorder(painter, square, scale, border);
    painter.restore();
}

} // namespace Capture
