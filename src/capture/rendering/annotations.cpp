#include "annotations.h"
#include "selection_geometry.h"
#include "capture/editor.h"
#include "capture/screen_capture.h"
#include "ui/theme/theme.h"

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

namespace {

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
        p.setBrush(color);
        p.setPen(QPen(Qt::white, qMax(1., scale)));
        p.drawEllipse(QRectF(box));
        p.setPen(qGray(color.rgb()) > 163 ? Qt::black : Qt::white);
        p.setFont(mark.font(scale));
        p.drawText(box, Qt::AlignCenter, QString::number(mark.number));
        break;
    default: break;
    }
}

void drawMosaic(QPainter& p, const Editor& editor, const ScreenShot& shot, QRect box, int step)
{
    if (box.isEmpty()) return;
    const QSize cells(qMax(1, box.width() / step), qMax(1, box.height() / step));
    auto source = shot.pixmap.copy(box).toImage();
    source.setDevicePixelRatio(1);
    // 重叠的马赛克不能把实色遮挡下的原始像素混入相邻区块。
    for (const auto& cover : editor.marks()) {
        if (cover.tool != Tool::Cover) continue;
        const auto overlap = cover.bounds(shot.dpr()).intersected(box);
        if (overlap.isEmpty()) continue;
        QPainter mask(&source);
        mask.fillRect(overlap.translated(-box.topLeft()), QColor::fromRgb(cover.style.color.rgb()));
    }
    const auto blocks = source.scaled(cells, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    p.drawImage(box, blocks, blocks.rect());
}

enum class LayerUse { Preview, Output, Recognition };

void composite(QPainter& p, const Editor& editor, const ScreenShot& shot, const QRect& frame, LayerUse use)
{
    if (editor.marks().isEmpty()) return;
    p.save();
    if (use != LayerUse::Preview) p.setClipRect(frame, Qt::IntersectClip);
    if (use != LayerUse::Recognition) {
        for (const auto& mark : editor.marks()) {
            if (mark.privacy()) continue;
            // 先按落笔画布裁整条笔迹（含笔宽、圆头和抗锯齿），再由当前选区决定明暗和输出范围。
            p.save();
            p.setClipRect(mark.paintClip, Qt::IntersectClip);
            drawMark(p, mark, shot.dpr());
            p.restore();
        }
    }
    p.setRenderHint(QPainter::Antialiasing, false);
    p.setRenderHint(QPainter::SmoothPixmapTransform, false);
    for (const auto& mark : editor.marks()) {
        if (mark.tool != Tool::Mosaic) continue;
        const auto box = mark.bounds(shot.dpr()).intersected(shot.pixmap.rect());
        const int step = mark.width(shot.dpr());
        // 预览保留框外马赛克。框内按导出范围独立采样，避免框外颜色混入结果。
        if (use == LayerUse::Preview && !frame.contains(box))
            drawMosaic(p, editor, shot, box, step);
        drawMosaic(p, editor, shot, box.intersected(frame), step);
    }
    for (const auto& mark : editor.marks()) {
        if (mark.tool == Tool::Cover)
            p.fillRect(mark.bounds(shot.dpr()), QColor::fromRgb(mark.style.color.rgb()));
    }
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
    p.save();
    p.scale(1. / shot.dpr(), 1. / shot.dpr());
    const auto box = editor.crop();
    p.setRenderHint(QPainter::Antialiasing);
    if (const auto* mark = editor.selected(); mark && (selecting || mark->points.isEmpty())) {
        p.save();
        p.setClipRect(box, Qt::IntersectClip);
        if (mark->segment()) {
            const qreal radius = 4 * shot.dpr();
            p.setPen(QPen(SnapUi::OverlayColor::selection, 1.5 * shot.dpr()));
            p.setBrush(Qt::white);
            for (const auto point : {mark->start, mark->end})
                if (box.contains(point)) p.drawEllipse(QPointF(point), radius, radius);
        } else {
            const auto bounds = mark->bounds(shot.dpr());
            p.setPen(QPen(QColor(20, 20, 20, 190), shot.dpr()));
            p.setBrush(Qt::NoBrush);
            p.drawRect(bounds);
            p.setPen(QPen(Qt::white, shot.dpr(), Qt::DashLine));
            p.drawRect(bounds);
            if (mark->box())
                for (auto at : handles(bounds)) markGrip(p, at, shot.dpr());
        }
        p.restore();
    }
    drawFrameGrips(p, box, shot);
    p.restore();
}

static QPixmap renderCrop(const Editor& editor, const ScreenShot& shot, LayerUse use)
{
    const auto crop = editor.crop().intersected(shot.pixmap.rect());
    if (crop.isEmpty()) return {};
    QPixmap result = shot.pixmap.copy(crop);
    if (!editor.marks().isEmpty()) {
        result.setDevicePixelRatio(1);
        QPainter painter(&result);
        painter.translate(-crop.topLeft());
        composite(painter, editor, shot, crop, use);
    }
    result.setDevicePixelRatio(shot.dpr());
    return result;
}

Images renderImages(const Editor& editor, const ScreenShot& shot, Actions actions)
{
    Images images;
    images.redacted = editor.hasPrivacy();
    if (actions & (Action::Pick | Action::Ocr | Action::Translate))
        images.recognition = renderCrop(editor, shot, LayerUse::Recognition);
    if (actions & (Action::Copy | Action::Save | Action::SaveAs | Action::Pin)) {
        const bool same = !images.recognition.isNull()
            && std::all_of(editor.marks().cbegin(), editor.marks().cend(), [](const Mark& m) { return m.privacy(); });
        images.output = same ? images.recognition : renderCrop(editor, shot, LayerUse::Output);
    }
    return images;
}

} // namespace Capture
