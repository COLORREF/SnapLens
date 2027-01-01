#include "magnifier.h"
#include "capture/screen_capture.h"
#include "settings.h"
#include <QPainter>
#include <QVariantAnimation>

namespace Capture {

Magnifier::Magnifier(const ScreenShot& shot, PixelInfo& info, const Settings* settings)
    : m_shot(shot), m_info(info)
{
    if (!settings) return;
    const auto& s = *settings;
    m_magnifierEnabled        = s.magnifier_enabled;
    m_magnifierZoom           = s.magnifier_wheel_zoom ? s.magnifier_zoom : s.magnifier_fixed_zoom;
    m_magnifierSize           = s.magnifier_size;
    m_magnifierCross = {s.magnifier_cross_invert ? QColor(Qt::white) : QColor(s.magnifier_cross_color),
                        s.magnifier_cross_invert, s.magnifier_cross_thickness};
    m_magnifierCross.color.setAlphaF(s.magnifier_cross_alpha / 100.0);
    m_gridEnabled             = s.grid_enabled;
    m_gridColorStr            = s.grid_color;
    m_gridAlpha               = s.grid_alpha;
    m_magnifierWheelZoom      = s.magnifier_wheel_zoom;
    m_edgeMode                = s.edge_mode;
    m_edgeColorStr            = s.edge_color;
    m_zoomLabelEnabled        = s.zoom_label_enabled;
    m_zoomLabelTextColorStr   = s.zoom_label_text_color;
    m_zoomLabelTextAlpha      = s.zoom_label_text_alpha;
    m_zoomLabelBgColorStr     = s.zoom_label_bg_color;
    m_zoomLabelBgAlpha        = s.zoom_label_bg_alpha;
}

void Magnifier::zoom(int delta)
{
    if (!m_magnifierWheelZoom || !m_magnifierEnabled || !delta) return;
    m_magnifierZoom = qBound(4., m_magnifierZoom + (delta > 0 ? .5 : -.5), 20.);
    m_labelNeedsAnim = true;
    emit repaintRequested();
}

Magnifier::MgFrame Magnifier::prepareMgFrame(qreal cx, qreal cy)
{
    MgFrame f;
    f.zoom = m_magnifierZoom;
    f.half = m_magnifierSize;

    const auto pixel = m_info.samplePixel();
    f.physCx = pixel.x();
    f.physCy = pixel.y();
    const auto& pm = m_shot.pixmap;
    const int pmW = pm.width(), pmH = pm.height();

    f.isPad = (m_edgeMode == QStringLiteral("pad"));
    double zoom = f.zoom;
    int half = f.half;

    f.fullLeft = f.physCx - half;
    f.fullTop = f.physCy - half;
    f.fullW = f.fullH = 2 * half;
    f.srcLeft = qMax(0, f.fullLeft);
    f.srcTop = qMax(0, f.fullTop);
    f.srcW = qMin(pmW, f.physCx + half) - f.srcLeft;
    f.srcH = qMin(pmH, f.physCy + half) - f.srcTop;
    if (!f.isPad && (f.srcW <= 0 || f.srcH <= 0)) return f;
    f.dispW = (f.isPad ? f.fullW : f.srcW) * zoom;
    f.dispH = (f.isPad ? f.fullH : f.srcH) * zoom;

    // Position: default to top-right of cursor, flip if out of bounds
    int gap = 40;
    double mgX = cx + gap;
    double mgY = cy - f.dispH - gap;
    if (mgX + f.dispW > m_viewport.width())
        mgX = cx - f.dispW - gap;
    if (mgY < 0)
        mgY = cy + gap;
    f.mgX = qBound(0.0, mgX, m_viewport.width() - f.dispW);
    f.mgY = qBound(0.0, mgY, m_viewport.height() - f.dispH);

    // Flip detection: magnifier crossed from one side of cursor to the other
    int newSideX = (f.mgX >= cx) ? 1 : -1;
    int newSideY = (f.mgY >= cy) ? 1 : -1;
    if (m_mgSideX != 0 && (m_mgSideX != newSideX || m_mgSideY != newSideY)) {
        m_flipAnim = true;
    }
    m_mgSideX = newSideX;
    m_mgSideY = newSideY;

    return f;
}

void Magnifier::draw(QPainter& painter, QSize viewport, QPoint pixel)
{
    m_viewport = viewport;
    m_info.setPixel(pixel);
    const auto local = QPointF(pixel) / m_shot.dpr();
    const qreal cx = local.x(), cy = local.y();
    if (!m_magnifierEnabled) {
        m_info.drawInfoLabel(painter, viewport, cx, cy);
        return;
    }
    MgFrame f = prepareMgFrame(cx, cy);
    if (f.dispW <= 0 || f.dispH <= 0)
        return;

    // Prepare label info
    QString coord = m_info.coordText();
    QString color = m_info.colorText();
    f.coordText = coord;
    f.colorText = color;
    f.hasLabels = !coord.isEmpty() || !color.isEmpty();

    QFontMetrics metrics = painter.fontMetrics();
    f.zoomLabelH = m_zoomLabelEnabled ? (metrics.height() + 6) : 0;

    // Phase: compute label targets → animate → apply display pos
    computeLabelTargets(f, painter);
    animateLabels(f);
    applyMgDisplayPos(f);

    // Render magnifier layers
    drawMgPixels(painter, f);
    drawMgOverlays(painter, f);
    drawMgLabels(painter, f);
}

void Magnifier::drawMgPixels(QPainter &painter, const MgFrame &f)
{
    const QPixmap &pixmap = m_shot.pixmap;
    double zoom = f.zoom;

    // Dark background
    painter.fillRect(QRectF(f.mgX, f.mgY, f.dispW, f.dispH), QColor(0, 0, 0, 220));

    if (f.isPad) {
        if (f.srcW > 0 && f.srcH > 0) {
            double offsetX = (f.srcLeft - f.fullLeft) * zoom;
            double offsetY = (f.srcTop - f.fullTop) * zoom;
            QColor edgeC(m_edgeColorStr);

            if (f.srcLeft > f.fullLeft)
                painter.fillRect(QRectF(f.mgX, f.mgY, offsetX, f.dispH), edgeC);
            if (f.srcLeft + f.srcW < f.fullLeft + f.fullW) {
                double rightGap = (f.fullLeft + f.fullW - f.srcLeft - f.srcW) * zoom;
                painter.fillRect(QRectF(f.mgX + f.dispW - rightGap, f.mgY, rightGap, f.dispH), edgeC);
            }
            if (f.srcTop > f.fullTop)
                painter.fillRect(QRectF(f.mgX, f.mgY, f.dispW, offsetY), edgeC);
            if (f.srcTop + f.srcH < f.fullTop + f.fullH) {
                double bottomGap = (f.fullTop + f.fullH - f.srcTop - f.srcH) * zoom;
                painter.fillRect(QRectF(f.mgX, f.mgY + f.dispH - bottomGap, f.dispW, bottomGap), edgeC);
            }

            QRectF srcRect(f.srcLeft, f.srcTop, f.srcW, f.srcH);
            QRectF dstRect(f.mgX + offsetX, f.mgY + offsetY, f.srcW * zoom, f.srcH * zoom);
            painter.setRenderHint(QPainter::SmoothPixmapTransform, false);
            painter.drawPixmap(dstRect, pixmap, srcRect);
            painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
        } else {
            painter.fillRect(QRectF(f.mgX, f.mgY, f.dispW, f.dispH), QColor(m_edgeColorStr));
        }
    } else {
        QRectF srcRect(f.srcLeft, f.srcTop, f.srcW, f.srcH);
        QRectF dstRect(f.mgX, f.mgY, f.dispW, f.dispH);
        painter.setRenderHint(QPainter::SmoothPixmapTransform, false);
        painter.drawPixmap(dstRect, pixmap, srcRect);
        painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
    }
}

void Magnifier::drawMgOverlays(QPainter &painter, const MgFrame &f)
{
    double zoom = f.zoom;
    qreal d = m_shot.dpr();

    // Pixel grid
    if (m_gridEnabled) {
        painter.setRenderHint(QPainter::Antialiasing, false);
        double gridWidth = 1.0 / d;
        QColor gridC(m_gridColorStr);
        gridC.setAlphaF(m_gridAlpha / 100.0);

        int totalCols = static_cast<int>(f.dispW / zoom);
        int totalRows = static_cast<int>(f.dispH / zoom);
        for (int col = 1; col < totalCols; ++col) {
            double x = f.mgX + col * zoom;
            painter.fillRect(QRectF(x, f.mgY, gridWidth, f.dispH), gridC);
        }
        for (int row = 1; row < totalRows; ++row) {
            double y = f.mgY + row * zoom;
            painter.fillRect(QRectF(f.mgX, y, f.dispW, gridWidth), gridC);
        }
    }

    // 放大镜和全屏准星共用整数像素绘制。每个像素格的中心由实际取样位置确定。
    const int left = f.isPad ? f.fullLeft : f.srcLeft;
    const int top = f.isPad ? f.fullTop : f.srcTop;
    const QPointF center(f.mgX + (f.physCx - left + 0.5) * zoom,
                         f.mgY + (f.physCy - top + 0.5) * zoom);
    const QRect bounds = QRectF(f.mgX * d, f.mgY * d, f.dispW * d, f.dispH * d).toRect();
    Capture::drawMagnifierGuides(painter, d, bounds, (center * d).toPoint(), m_magnifierCross);
}

// ============================================================================
// 放大镜动画系统
// ============================================================================

void Magnifier::computeLabelTargets(const MgFrame &f, QPainter &painter)
{
    if (!f.hasLabels) return;

    QFontMetrics metrics = painter.fontMetrics();
    double textH = metrics.height() + 8;
    double coordW = f.coordText.isEmpty() ? 0 : metrics.horizontalAdvance(f.coordText) + 12;
    const QSizeF colorSize = m_info.colorLabelSize(metrics, f.colorText);
    double colorW = colorSize.width();
    m_hintSize = f.colorText.isEmpty() ? QSizeF() : QSizeF(metrics.horizontalAdvance(m_info.colorShortcutText()) + 12, textH);
    const bool horizontal = f.zoom >= 7 && f.zoom < 10;
    if (!horizontal) colorW = qMax(colorW, m_hintSize.width());

    if (f.zoom >= 10) {
        double labelW = qMax(coordW, colorW);
        m_coordTarget = QPointF(f.mgX + 3, f.mgY + 3 + f.zoomLabelH + 2);
        m_coordSize = QSizeF(labelW, textH);
        m_colorTarget = QPointF(f.mgX + 3,
            f.mgY + 3 + f.zoomLabelH + 2 + (f.coordText.isEmpty() ? 0 : textH));
        m_colorSize = QSizeF(labelW, colorSize.height());
    } else if (f.zoom >= 7) {
        double totalW = coordW + colorW;
        double baseX = f.mgX + (f.dispW - totalW) / 2;
        double baseY = f.mgY + f.dispH + 4;
        m_coordTarget = QPointF(baseX, baseY);
        m_coordSize = QSizeF(coordW, textH);
        m_colorTarget = QPointF(baseX + coordW, baseY);
        m_colorSize = colorSize;
    } else {
        double labelW = qMax(coordW, colorW);
        double baseX = f.mgX + (f.dispW - labelW) / 2;
        double baseY = f.mgY + f.dispH + 4;
        m_coordTarget = QPointF(baseX, baseY);
        m_coordSize = QSizeF(labelW, textH);
        m_colorTarget = QPointF(baseX, baseY + (f.coordText.isEmpty() ? 0 : textH));
        m_colorSize = QSizeF(labelW, colorSize.height());
    }
    if (horizontal) {
        const qreal center = m_coordTarget.x() + (coordW + colorW) / 2;
        m_hintTarget = QPointF(center - m_hintSize.width() / 2, m_colorTarget.y() + textH);
    } else {
        m_hintSize.setWidth(m_colorSize.width());
        m_hintTarget = m_colorTarget + QPointF(0, colorSize.height());
    }
}

void Magnifier::animateLabels(const MgFrame &f)
{
    // Zoom-change: magnifier snaps immediately, labels animate
    if (m_labelNeedsAnim) {
        m_mgPos = QPointF(f.mgX, f.mgY);
    }

    // If animation is running: on zoom-change restart label anim; on flip keep running
    if (m_animation.state() == QAbstractAnimation::Running) {
        if (!m_labelNeedsAnim || !f.hasLabels) return;
        m_animation.stop();
    }

    bool needsLabelsZoom = m_labelNeedsAnim && f.hasLabels;
    bool needsMgFlip = m_flipAnim && !m_labelNeedsAnim;
    bool needsLabelsFlip = m_flipAnim && f.hasLabels;
    m_flipAnim = false;
    m_labelNeedsAnim = false;

    if (!needsMgFlip && !needsLabelsZoom && !needsLabelsFlip) {
        // No animation needed: snap all to targets
        m_mgPos = QPointF(f.mgX, f.mgY);
        m_coordPos = QPointF(m_coordTarget);
        m_colorPos = QPointF(m_colorTarget);
        m_hintPos = m_hintTarget;
        return;
    }

    // First draw: initialize positions directly
    if (m_mgPos.x() < 0) m_mgPos = QPointF(f.mgX, f.mgY);
    if (m_coordPos.x() < 0) m_coordPos = QPointF(m_coordTarget);
    if (m_colorPos.x() < 0) m_colorPos = QPointF(m_colorTarget);
    if (m_hintPos.x() < 0) m_hintPos = m_hintTarget;

    m_animation.clear();
    const auto animate = [this](QPointF& position, QPointF end) {
        auto* animation = new QVariantAnimation();
        animation->setDuration(120);
        animation->setStartValue(position);
        animation->setEndValue(end);
        connect(animation, &QVariantAnimation::valueChanged, this, [this, &position](const QVariant& value) {
            position = value.toPointF();
            emit repaintRequested();
        });
        m_animation.addAnimation(animation);
    };
    if (needsMgFlip) animate(m_mgPos, {f.mgX, f.mgY});
    else m_mgPos = QPointF(f.mgX, f.mgY);
    if (needsLabelsZoom || needsLabelsFlip) {
        animate(m_coordPos, m_coordTarget);
        animate(m_colorPos, m_colorTarget);
        animate(m_hintPos, m_hintTarget);
    }
    m_animation.start();
}

void Magnifier::applyMgDisplayPos(MgFrame &f)
{
    if (m_mgPos.x() >= 0) {
        f.mgX = m_mgPos.x();
        f.mgY = m_mgPos.y();
    }
}

void Magnifier::drawMgLabels(QPainter &painter, const MgFrame &f)
{
    // Zoom label (top-left inside magnifier)
    if (m_zoomLabelEnabled)
        drawZoomLabel(painter, f.mgX, f.mgY, f.zoom);

    // Coord/color labels — use animated positions
    if (!f.hasLabels)
        return;

    QPointF coordPos = (m_coordPos.x() >= 0) ? m_coordPos : m_coordTarget;
    QPointF colorPos = (m_colorPos.x() >= 0) ? m_colorPos : m_colorTarget;
    QPointF hintPos = (m_hintPos.x() >= 0) ? m_hintPos : m_hintTarget;

    // Move the labels together at screen edges so the taller color block cannot
    // overlap the coordinate label when clamped against the bottom edge.
    QRectF bounds;
    if (!f.coordText.isEmpty()) bounds = QRectF(coordPos, m_coordSize);
    if (!f.colorText.isEmpty()) bounds = bounds.united(QRectF(colorPos, m_colorSize));
    if (!f.colorText.isEmpty()) bounds = bounds.united(QRectF(hintPos, m_hintSize));
    const QPointF offset(
        qBound(0.0, bounds.x(), qMax(0.0, m_viewport.width() - bounds.width())) - bounds.x(),
        qBound(0.0, bounds.y(), qMax(0.0, m_viewport.height() - bounds.height())) - bounds.y());
    coordPos += offset;
    colorPos += offset;
    hintPos += offset;

    m_info.drawInfoLabelRects(painter, f.coordText, f.colorText,
                       coordPos, colorPos, m_coordSize, m_colorSize, hintPos, m_hintSize);
}

void Magnifier::drawZoomLabel(QPainter &painter, double mgX, double mgY, double zoom)
{
    QString text = QStringLiteral("%1×").arg(zoom, 0, 'f', 1);
    QFontMetrics metrics = painter.fontMetrics();
    double textW = metrics.horizontalAdvance(text) + 8;
    double textH = metrics.height() + 6;
    double pad = 3;

    QColor textC(m_zoomLabelTextColorStr);
    textC.setAlphaF(m_zoomLabelTextAlpha / 100.0);

    QColor bgC(m_zoomLabelBgColorStr);
    bgC.setAlphaF(m_zoomLabelBgAlpha / 100.0);
    painter.fillRect(QRectF(mgX + pad, mgY + pad, textW, textH), bgC);
    painter.setPen(textC);
    painter.drawText(QRectF(mgX + pad, mgY + pad, textW, textH), Qt::AlignCenter, text);
}

} // namespace Capture
