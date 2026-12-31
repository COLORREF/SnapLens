#include "annotations.h"
#include "capture/editor.h"
#include "capture/screen_capture.h"
#include "ui/theme/theme.h"

#include <QPainter>
#include <QPainterPath>
#include <algorithm>

namespace Capture {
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
    case Tool::Arrow: {
        const QLineF line(mark.start, mark.end);
        if (line.length() < 1) break;
        const QPointF unit = (line.p2() - line.p1()) / line.length();
        const qreal length = qMin(line.length(), qMax(12 * scale, width * 4.5));
        const QPointF base = line.p2() - length * unit;
        const QPointF wing = QPointF(-unit.y(), unit.x()) * length * .48;
        p.drawLine(line.p1(), base + unit * length * .28);
        p.setBrush(color);
        p.setPen(Qt::NoPen);
        p.drawPolygon(QPolygonF{line.p2(), base + wing, base + unit * length * .22, base - wing});
        break;
    }
    case Tool::Pen:
    case Tool::Marker: {
        if (mark.points.size() < 2) {
            p.drawPoint(mark.start);
            break;
        }
        QPainterPath path(mark.points.first());
        for (int i = 1; i + 1 < mark.points.size(); ++i)
            path.quadTo(mark.points[i], (QPointF(mark.points[i]) + mark.points[i + 1]) / 2.);
        path.lineTo(mark.points.last());
        p.drawPath(path);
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

// 预览、导出和识别使用同一套遮挡合成。实色最后覆盖，边缘不使用抗锯齿。
void composite(QPainter& p, const Editor& editor, const ScreenShot& shot, bool privacyOnly)
{
    p.save();
    p.setClipRect(editor.crop(), Qt::IntersectClip);
    if (!privacyOnly) {
        for (const auto& mark : editor.marks())
            if (!mark.privacy()) drawMark(p, mark, shot.dpr());
    }
    p.setRenderHint(QPainter::Antialiasing, false);
    p.setRenderHint(QPainter::SmoothPixmapTransform, false);
    for (const auto& mark : editor.marks()) {
        if (mark.tool != Tool::Mosaic) continue;
        const auto box = mark.bounds(shot.dpr()).intersected(editor.crop());
        if (box.isEmpty()) continue;
        const int step = mark.width(shot.dpr());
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
    for (const auto& mark : editor.marks()) {
        if (mark.tool == Tool::Cover)
            p.fillRect(mark.bounds(shot.dpr()), QColor::fromRgb(mark.style.color.rgb()));
    }
    p.restore();
}

void grip(QPainter& painter, QPoint point, qreal scale, bool object)
{
    const int r = qMax(3, qRound((object ? 3 : 4) * scale));
    const QRect box(point - QPoint(r, r), point + QPoint(r, r));
    painter.setPen(QPen(QColor(0, 0, 0, 135), qMax(1., scale)));
    painter.setBrush(Qt::white);
    painter.drawRoundedRect(box, scale * 2, scale * 2);
    if (!object) {
        const int inset = qMax(1, qRound(scale * 1.6));
        painter.fillRect(box.adjusted(inset, inset, -inset, -inset), SnapUi::OverlayColor::selection);
    }
}
} // namespace

void drawEditor(QPainter& p, const Editor& editor, const ScreenShot& shot, bool showGrips)
{
    p.save();
    p.scale(1. / shot.dpr(), 1. / shot.dpr());
    composite(p, editor, shot, false);
    if (showGrips) {
        const auto box = editor.crop();
        p.setRenderHint(QPainter::Antialiasing);
        if (box.width() >= 16 * shot.dpr() && box.height() >= 16 * shot.dpr())
            for (auto at : handles(box)) grip(p, at, shot.dpr(), false);
        if (const auto* mark = editor.selected()) {
            const auto bounds = mark->bounds(shot.dpr());
            p.setClipRect(box);
            p.setPen(QPen(QColor(20, 20, 20, 190), shot.dpr()));
            p.setBrush(Qt::NoBrush);
            p.drawRect(bounds);
            p.setPen(QPen(Qt::white, shot.dpr(), Qt::DashLine));
            p.drawRect(bounds);
            if (mark->box()) {
                for (auto at : handles(bounds)) grip(p, at, shot.dpr(), true);
            } else if (mark->segment()) {
                grip(p, mark->start, shot.dpr(), true);
                grip(p, mark->end, shot.dpr(), true);
            }
        }
    }
    p.restore();
}

static QPixmap renderCrop(const Editor& editor, const ScreenShot& shot, bool privacyOnly)
{
    const auto crop = editor.crop().intersected(shot.pixmap.rect());
    if (crop.isEmpty()) return {};
    QPixmap result = shot.pixmap.copy(crop);
    if (!editor.marks().isEmpty()) {
        result.setDevicePixelRatio(1);
        QPainter painter(&result);
        painter.translate(-crop.topLeft());
        composite(painter, editor, shot, privacyOnly);
    }
    result.setDevicePixelRatio(shot.dpr());
    return result;
}

Images renderImages(const Editor& editor, const ScreenShot& shot, Actions actions)
{
    Images images;
    images.redacted = editor.hasPrivacy();
    if (actions & (Action::Pick | Action::Ocr | Action::Translate))
        images.recognition = renderCrop(editor, shot, true);
    if (actions & (Action::Copy | Action::Save | Action::SaveAs | Action::Pin)) {
        const bool same = !images.recognition.isNull()
            && std::all_of(editor.marks().cbegin(), editor.marks().cend(), [](const Mark& m) { return m.privacy(); });
        images.output = same ? images.recognition : renderCrop(editor, shot, false);
    }
    return images;
}

} // namespace Capture
