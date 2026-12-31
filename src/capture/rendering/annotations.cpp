#include "annotations.h"
#include "selection_geometry.h"
#include "capture/editor.h"
#include "capture/screen_capture.h"
#include "ui/theme/theme.h"

#include <QFontMetrics>
#include <QImage>
#include <QPainter>
#include <QPainterPath>

namespace Capture {

void drawArrow(QPainter& p, const Mark& mark, qreal scale)
{
    const auto arrow = mark.arrowShape(scale);
    if (arrow.fill.isEmpty()) return;
    if (!arrow.shaft.isNull()) {
        p.setPen(QPen(mark.style.color, mark.width(scale), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawLine(arrow.shaft);
    }
    p.setBrush(mark.style.color);
    p.setPen(Qt::NoPen);
    p.drawPolygon(arrow.fill);
}

void drawNumber(QPainter& p, const Mark& mark, qreal scale)
{
    const auto box = mark.bounds(scale);
    const auto color = mark.style.color;
    const bool filled = mark.style.filled;
    const qreal stroke = filled ? qMax(1., scale) : qMax(1.5 * scale, mark.width(scale) / 11.);
    const qreal inset = stroke / 2.;
    p.setBrush(filled ? QBrush(color) : QBrush(Qt::NoBrush));
    p.setPen(QPen(filled ? QColor(Qt::white) : color, stroke));
    p.drawEllipse(QRectF(box).adjusted(inset, inset, -inset, -inset));
    const QColor contrast = qGray(color.rgb()) > 163 ? Qt::black : Qt::white;
    p.setPen(filled ? contrast : color);
    p.setFont(mark.font(scale));
    p.drawText(box, Qt::AlignCenter, QString::number(mark.number));
}

namespace {

void drawHighlight(QPainter& p, const Editor& editor, const QRect& frame)
{
    const int opacity = editor.highlightOpacity();
    if (frame.isEmpty() || opacity <= 0) return;

    // 先合并亮区，再给当前选区铺一次遮罩。全部移出选区时不压暗整张图。
    QPainterPath lights;
    lights.setFillRule(Qt::WindingFill);
    for (const auto& mark : editor.marks()) {
        if (mark.layer() != Layer::Highlight) continue;
        const auto light = mark.highlightPath();
        // 仅贴着选区外沿没有可导出的亮区像素，不能因此压暗整张截图。
        if (light.boundingRect().intersects(frame) && light.intersects(QRectF(frame))) lights.addPath(light);
    }
    if (lights.isEmpty()) return;
    QPainterPath area;
    area.addRect(QRectF(frame));
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.fillPath(area.subtracted(lights), QColor(0, 0, 0, qRound(opacity * 255. / 100)));
    p.restore();
}

void drawMark(QPainter& p, const Mark& mark, qreal scale)
{
    const auto box = mark.bounds(scale);
    const int width = mark.width(scale);
    auto color = mark.style.color;
    if (mark.tool == Tool::Marker) color.setAlpha(90);
    p.setRenderHint(QPainter::Antialiasing);
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(color, width, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    switch (mark.tool) {
    case Tool::Rectangle:
        p.drawRect(QRectF(box));
        break;
    case Tool::Ellipse:
        p.drawEllipse(QRectF(box));
        break;
    case Tool::Line:
        p.drawLine(mark.start, mark.end);
        break;
    case Tool::Arrow:
        drawArrow(p, mark, scale);
        break;
    case Tool::Pen:
    case Tool::Marker: {
        if (mark.points.size() < 2) {
            p.drawPoint(mark.start);
            break;
        }
        p.drawPath(mark.strokePath());
        break;
    }
    case Tool::Text:
        p.setPen(color);
        p.setFont(mark.font(scale));
        p.drawText(QRect(mark.start, QSize(100000, 100000)), Qt::AlignLeft | Qt::AlignTop, mark.text);
        break;
    case Tool::Number:
        drawNumber(p, mark, scale);
        break;
    default: break;
    }
}

void drawWatermark(QPainter& p, const Watermark& watermark, const QRect& frame, qreal scale)
{
    if (frame.isEmpty() || watermark.opacity <= 0 || watermark.text.isEmpty()) return;

    QFont font;
    font.setPixelSize(qMax(1, qRound(watermark.fontSize * scale)));
    const QFontMetrics metrics(font);
    const QRect ink = metrics.boundingRect(watermark.text);
    if (ink.isEmpty()) return;
    const int gap = qRound(watermark.spacing * scale);
    const QSize step(qMax(ink.width(), metrics.horizontalAdvance(watermark.text)) + gap, ink.height() + gap);

    // 文字只栅格化一次。长文本最多绘制选区逆旋转后可见的部分，边缘留出平滑采样余量。
    const auto visible = QTransform().rotate(-watermark.angle).mapRect(QRectF(frame)).size();
    QImage tile(step.boundedTo(visible.toSize() + QSize(4, 4)), QImage::Format_ARGB32_Premultiplied);
    if (tile.isNull()) return;
    tile.fill(Qt::transparent);
    const auto center = QRectF(tile.rect()).center();
    {
        QPainter text(&tile);
        text.setRenderHint(QPainter::TextAntialiasing);
        text.setFont(font);
        text.setPen(watermark.color);
        text.setOpacity(watermark.opacity / 100.);
        text.drawText(center - QRectF(ink).center(), watermark.text);
    }

    // 只旋转平铺纹理，填充范围始终是当前选区的物理像素矩形。
    const auto origin = QRectF(frame).center();
    QTransform transform;
    transform.translate(origin.x(), origin.y()).rotate(watermark.angle).translate(-center.x(), -center.y());
    QBrush pattern(tile);
    pattern.setTransform(transform);
    p.save();
    p.setRenderHint(QPainter::SmoothPixmapTransform, watermark.angle % 90 != 0);
    p.fillRect(frame, pattern);
    p.restore();
}

void drawFill(QPainter& p, const Mark& mark)
{
    // 预览、导出和马赛克采样共用同一批不透明像素，椭圆外接框的四角保留原图。
    const auto region = mark.fillRegion();
    p.save();
    p.setClipRegion(region, Qt::IntersectClip);
    p.fillRect(region.boundingRect(), QColor::fromRgb(mark.style.color.rgb()));
    p.restore();
}

void drawMosaic(QPainter& p, const Editor& editor, const ScreenShot& shot, QRect box, int step)
{
    if (box.isEmpty()) return;
    const QSize cells(qMax(1, box.width() / step), qMax(1, box.height() / step));
    auto source = shot.pixmap.copy(box).toImage();
    source.setDevicePixelRatio(1);
    // 采样前应用填充，避免覆盖区域的原始像素混入相邻区块。
    {
        QPainter mask(&source);
        mask.translate(-box.topLeft());
        for (const auto& mark : editor.marks())
            if (mark.layer() == Layer::Fill && mark.bounds(shot.dpr()).intersects(box)) drawFill(mask, mark);
    }
    const auto blocks = source.scaled(cells, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    p.drawImage(box, blocks, blocks.rect());
}

enum class LayerUse { Preview, Output };

void composite(QPainter& p, const Editor& editor, const ScreenShot& shot, const QRect& frame, LayerUse use)
{
    const auto* watermark = editor.watermark();
    if (editor.marks().isEmpty() && !watermark) return;
    p.save();
    // 预览绘制整个屏幕的标注，框外统一由选区蒙层压暗。只有成图按当前选区裁剪。
    if (use == LayerUse::Output) p.setClipRect(frame, Qt::IntersectClip);
    // 高亮只压暗截图底图，普通标注和隐私遮挡仍按原有顺序覆盖其上。
    drawHighlight(p, editor, frame);
    for (const auto& mark : editor.marks()) {
        if (mark.layer() != Layer::Annotation) continue;
        p.save();
        drawMark(p, mark, shot.dpr());
        p.restore();
    }
    if (watermark) drawWatermark(p, *watermark, frame, shot.dpr());
    p.setRenderHint(QPainter::Antialiasing, false);
    p.setRenderHint(QPainter::SmoothPixmapTransform, false);
    for (const auto& mark : editor.marks()) {
        if (mark.layer() != Layer::Mosaic) continue;
        const auto box = mark.bounds(shot.dpr()).intersected(shot.pixmap.rect());
        const int step = mark.width(shot.dpr());
        // 预览保留框外马赛克。框内按导出范围独立采样，避免框外颜色混入结果。
        if (use == LayerUse::Preview && !frame.contains(box)) {
            p.save();
            p.setClipRegion(QRegion(box).subtracted(frame), Qt::IntersectClip);
            drawMosaic(p, editor, shot, box, step);
            p.restore();
        }
        drawMosaic(p, editor, shot, box.intersected(frame), step);
    }
    for (const auto& mark : editor.marks())
        if (mark.layer() == Layer::Fill) drawFill(p, mark);
    p.restore();
}

void drawFrameGrips(QPainter& painter, const QRect& crop, const ScreenShot& shot)
{
    painter.setPen(Qt::NoPen);
    painter.setBrush(Qt::white);
    for (const auto& grip : frameGrips(crop, shot.pixmap.rect(), shot.dpr())) {
        for (const auto& bar : {grip.horizontal, grip.vertical}) {
            if (bar.isEmpty()) continue;
            const qreal radius = qMin(bar.width(), bar.height()) / 2.;
            painter.drawRoundedRect(QRectF(bar), radius, radius);
        }
    }
}

void markGrip(QPainter& painter, QPoint point, qreal scale)
{
    const int r = qMax(3, qRound(3 * scale));
    const QRect box(point - QPoint(r, r), point + QPoint(r, r));
    painter.setPen(QPen(QColor(0, 0, 0, 135), qMax(1., scale)));
    painter.setBrush(Qt::white);
    painter.drawRoundedRect(box, scale * 2, scale * 2);
}
} // namespace

void drawAnnotationLayer(QPainter& p, const Editor& editor, const ScreenShot& shot, const QRect& frame)
{
    composite(p, editor, shot, frame, LayerUse::Preview);
}

void drawEditorGrips(QPainter& p, const Editor& editor, const ScreenShot& shot, bool selecting)
{
    const auto* mark = editor.selected();
    const bool activeRegion = editor.busy() && mark && (mark->tool == Tool::Mosaic || mark->tool == Tool::Highlight);
    if (editor.busy() && !editor.adjustingCrop() && !editor.adjustingSegment() && !activeRegion) return;
    p.save();
    p.scale(1. / shot.dpr(), 1. / shot.dpr());
    const auto box = editor.crop();
    p.setRenderHint(QPainter::Antialiasing);
    if (mark && (selecting || mark->points.isEmpty())) {
        p.save();
        // 编辑控件可以跨框显示，只让出选区外侧的蓝线。白色选区手柄最后绘制。
        const int line = selectionBorder(shot.dpr());
        const auto outer = box.adjusted(-line, -line, line, line);
        p.setClipRegion(QRegion(shot.pixmap.rect()).subtracted(outer).united(box), Qt::IntersectClip);
        if (mark->segment()) {
            const qreal radius = 4 * shot.dpr();
            p.setPen(QPen(SnapUi::OverlayColor::selection, 1.5 * shot.dpr()));
            p.setBrush(Qt::white);
            for (const auto point : {mark->start, mark->end})
                p.drawEllipse(QPointF(point), radius, radius);
        } else {
            const auto bounds = mark->bounds(shot.dpr());
            p.setPen(QPen(QColor(20, 20, 20, 190), shot.dpr()));
            p.setBrush(Qt::NoBrush);
            p.drawRect(bounds);
            p.setPen(QPen(Qt::white, shot.dpr(), Qt::DashLine));
            p.drawRect(bounds);
            if (mark->box() && !activeRegion)
                for (auto at : handles(bounds)) markGrip(p, at, shot.dpr());
        }
        p.restore();
    }
    drawFrameGrips(p, box, shot);
    p.restore();
}

QPixmap renderImage(const Editor& editor, const ScreenShot& shot)
{
    const auto crop = editor.crop().intersected(shot.pixmap.rect());
    if (crop.isEmpty()) return {};
    QPixmap result = shot.pixmap.copy(crop);
    if (!editor.marks().isEmpty() || editor.watermark()) {
        result.setDevicePixelRatio(1);
        QPainter painter(&result);
        painter.translate(-crop.topLeft());
        composite(painter, editor, shot, crop, LayerUse::Output);
    }
    result.setDevicePixelRatio(shot.dpr());
    return result;
}

} // namespace Capture
