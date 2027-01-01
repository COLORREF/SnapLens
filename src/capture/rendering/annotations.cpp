#include "annotations.h"
#include "selection_geometry.h"
#include "capture/editor.h"
#include "capture/screen_capture.h"
#include "capture/text_frame.h"
#include "capture/rotation_frame.h"
#include "ui/theme/theme.h"

#include <QFontMetrics>
#include <QImage>
#include <QPainter>
#include <QPainterPath>
#include <algorithm>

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

void drawHighlight(QPainter& p, const HighlightMask& mask, const QRect& frame)
{
    QPainterPath area;
    area.addRect(QRectF(frame));
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.fillPath(area.subtracted(mask.lights), QColor(0, 0, 0, qRound(mask.opacity * 255. / 100)));
    p.restore();
}

void drawMark(QPainter& p, const Mark& mark, qreal scale)
{
    const int width = mark.width(scale);
    auto color = mark.style.color;
    if (mark.tool == Tool::Marker) color.setAlpha(90);
    p.setRenderHint(QPainter::Antialiasing);
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(color, width, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    switch (mark.tool) {
    case Tool::Rectangle:
    case Tool::Ellipse:
        if (mark.style.angle) p.drawPath(mark.boxPath());
        else if (mark.tool == Tool::Rectangle) p.drawRect(QRectF(mark.bounds(scale)));
        else p.drawEllipse(QRectF(mark.bounds(scale)));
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
        TextFrame(mark, scale).drawText(p, color);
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

void drawMosaic(QPainter& p, const QImage& canvas, QPoint origin, const QRect& box, int step,
                const QRegion& covered)
{
    if (box.isEmpty()) return;
    // 复制当前图层下方已经合成的像素。连续打码时不能从原始截图重新取样。
    auto source = canvas.copy(box.translated(-origin));
    const bool masked = covered.intersects(box);
    if (masked) {
        // 让上层实心遮挡下的像素在缩小时权重为零，既不泄露底图，也不引入后画的填充色。
        source.convertTo(QImage::Format_ARGB32_Premultiplied);
        QPainter mask(&source);
        mask.setCompositionMode(QPainter::CompositionMode_Clear);
        mask.setClipRegion(covered.translated(-box.topLeft()));
        mask.fillRect(source.rect(), Qt::transparent);
    }
    const QSize cells(qMax(1, box.width() / step), qMax(1, box.height() / step));
    auto blocks = source.scaled(cells, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    // 将剩余样本的平均色恢复为不透明色块，不能透出未打码的内容。
    if (masked) blocks.convertTo(QImage::Format_RGB32);
    p.drawImage(box, blocks, blocks.rect());
}

void composite(QPainter& p, const LayerStack& layers, const QRect& frame, qreal scale,
               const QImage& canvas = {}, QPoint origin = {})
{
    const auto mask = layers.highlightMask(frame);
    for (int depth = 0; depth < layers.count(); ++depth) {
        const auto layer = layers.at(depth);
        switch (layer.kind) {
        case LayerKind::Annotation:
            p.save();
            drawMark(p, layers.marks().at(layer.markIndex), scale);
            p.restore();
            break;
        case LayerKind::Fill:
            drawFill(p, layers.marks().at(layer.markIndex));
            break;
        case LayerKind::Highlight:
            if (depth == mask.depth) drawHighlight(p, mask, frame);
            break;
        case LayerKind::Watermark:
            drawWatermark(p, *layers.watermark(), frame, scale);
            break;
        case LayerKind::Mosaic: {
            Q_ASSERT(!canvas.isNull());
            const auto& mark = layers.marks().at(layer.markIndex);
            const auto region = mark.fillRegion();
            // 先取完整图形的外接框再裁剪，确保跨选区的预览和成图使用相同的色块网格。
            const auto box = region.boundingRect().intersected(QRect(origin, canvas.size()));
            if (!region.intersects(box)) break;
            // 旋转打码范围，底图仍按原位置取样。外接矩形四角既不能被覆盖，也不能参与平均。
            const auto covered = layers.fillsAbove(depth, box).united(QRegion(box).subtracted(region));
            const int step = mark.width(scale);
            p.save();
            p.setClipRegion(region, Qt::IntersectClip);
            // 框外预览只回写框外。框内区域再独立采样，和导出时的边界一致。
            if (!frame.contains(box)) {
                p.save();
                p.setClipRegion(QRegion(box).subtracted(frame), Qt::IntersectClip);
                drawMosaic(p, canvas, origin, box, step, covered);
                p.restore();
            }
            drawMosaic(p, canvas, origin, box.intersected(frame), step, covered);
            p.restore();
            break;
        }
        }
    }
}

QImage renderLayers(const LayerStack& layers, const ScreenShot& shot, const QRect& frame, const QRect& bounds)
{
    auto canvas = shot.pixmap.toImage();
    if (bounds != canvas.rect()) canvas = canvas.copy(bounds);
    if (canvas.isNull()) return {};
    canvas.setDevicePixelRatio(1);
    QPainter painter(&canvas);
    painter.translate(-bounds.topLeft());

    composite(painter, layers, frame, shot.dpr(), canvas, bounds.topLeft());
    painter.end();
    return canvas;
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

} // namespace

bool SceneCache::prepareMosaic(const LayerStack& layers, const ScreenShot& shot, const QRect& frame)
{
    if (!m_image.isNull()) {
        if (m_sourceKey == shot.pixmap.cacheKey() && m_scale == shot.dpr() && m_frame == frame
            && m_layers.sharesContentWith(layers)) return true;
        // 先释放旧画布，避免拖动时同时持有两张整屏合成图。
        *this = {};
    }
    const auto& marks = layers.marks();
    if (std::none_of(marks.cbegin(), marks.cend(), [](const Mark& m) { return m.kind() == LayerKind::Mosaic; }))
        return false;

    m_sourceKey = shot.pixmap.cacheKey();
    m_scale = shot.dpr();
    m_frame = frame;
    m_layers = layers;
    m_image = renderLayers(layers, shot, frame, shot.pixmap.rect());
    return true;
}

void drawEditorScene(QPainter& p, const LayerStack& layers, const ScreenShot& shot, const QRect& frame,
                     SceneCache* cache)
{
    const auto screen = shot.pixmap.rect();
    SceneCache temporary;
    auto& preview = cache ? *cache : temporary;
    if (preview.prepareMosaic(layers, shot, frame)) {
        p.drawImage(screen, preview.image(), preview.image().rect());
        return;
    }
    // 普通绘制直接写入窗口，不保留整屏工作画布。
    p.drawPixmap(screen, shot.pixmap, screen);
    composite(p, layers, frame, shot.dpr());
}

void drawEditorGrips(QPainter& p, const Editor& editor, const ScreenShot& shot, bool selecting)
{
    const auto* mark = editor.selected();
    const bool drawingRegion = editor.busy() && !editor.adjustingBox() && mark
        && (mark->tool == Tool::Mosaic || mark->tool == Tool::Highlight);
    const bool text = mark && mark->tool == Tool::Text;
    if (editor.busy() && !editor.adjustingCrop() && !editor.adjustingSegment()
        && !editor.adjustingBox() && !drawingRegion && !text) return;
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
        if (text) {
            TextFrame(*mark, shot.dpr(), shot.pixmap.rect()).drawGrips(p);
        } else if (mark->box()) {
            RotationFrame(*mark, shot.dpr(), shot.pixmap.rect()).drawGrips(p, !drawingRegion, 2 * shot.dpr());
        } else if (mark->segment()) {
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
    auto result = editor.layers().count() == 0 ? shot.pixmap.copy(crop)
        : QPixmap::fromImage(renderLayers(editor.layers(), shot, crop, crop));
    result.setDevicePixelRatio(shot.dpr());
    return result;
}

} // namespace Capture
