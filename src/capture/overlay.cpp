#include "overlay.h"
#include "toolbar.h"
#include "edit_bar.h"
#include "text_input.h"
#include "rendering/annotations.h"
#include "rendering/selection_geometry.h"

#include <QPainter>
#include <QMouseEvent>
#include <QKeyEvent>
#include <QWheelEvent>
#include <QKeySequence>
#include <QColor>

#include "settings.h"
#include "platform/platform_base.h"
#include "log/log_manager.h"

// ============================================================================
// 构造 / 析构
// ============================================================================

SnipOverlay::SnipOverlay(const ScreenShot &shot,
                         const QVector<WindowInfo> &windows,
                         ICursorProvider *cursorProvider,
                         const Settings *settings,
                         QWidget *parent)
    : QWidget(parent,
              Qt::FramelessWindowHint
              | Qt::WindowStaysOnTopHint
              | Qt::Tool)
    , m_shot(shot)
    , m_windows(windows)
    , m_cursorProvider(cursorProvider)
    , m_editor(shot.pixmap.size(), shot.dpr())
{
    // ---- 快照所有设置 ----
    if (settings) {
        const auto &s = *settings;
        m_toolbarOpacity          = s.toolbar_opacity / 100.0;
        m_magnifierEnabled        = s.magnifier_enabled;
        m_magnifierZoom           = s.magnifier_wheel_zoom ? s.magnifier_zoom : s.magnifier_fixed_zoom;
        m_magnifierSize           = s.magnifier_size;
        m_magnifierCross = {s.magnifier_cross_invert ? QColor(Qt::white) : QColor(s.magnifier_cross_color),
                            s.magnifier_cross_invert, s.magnifier_cross_thickness};
        m_magnifierCross.color.setAlphaF(s.magnifier_cross_alpha / 100.0);
        m_crosshair.thickness = s.crosshair_enabled ? s.crosshair_thickness : 0;
        m_crosshair.invert = s.crosshair_invert;
        if (!m_crosshair.invert) {
            m_crosshair.color = QColor(s.crosshair_color);
            m_crosshair.color.setAlphaF(s.crosshair_alpha / 100.0);
        }
        m_cursorEnabled           = s.cursor_enabled;
        m_cursorKeyboardEnabled   = s.cursor_keyboard_enabled;
        m_cursorKeyboardMode      = s.cursor_keyboard_mode;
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
        m_coordLabelEnabled       = s.coord_label_enabled;
        m_coordLabelTextColorStr  = s.coord_label_text_color;
        m_coordLabelTextAlpha     = s.coord_label_text_alpha;
        m_coordLabelBgColorStr    = s.coord_label_bg_color;
        m_coordLabelBgAlpha       = s.coord_label_bg_alpha;
        m_colorLabelEnabled       = s.color_label_enabled;
        m_colorLabelTextColorStr  = s.color_label_text_color;
        m_colorLabelTextAlpha     = s.color_label_text_alpha;
        m_colorLabelBgColorStr    = s.color_label_bg_color;
        m_colorLabelBgAlpha       = s.color_label_bg_alpha;
        m_colorFormat             = s.color_format;
        m_copyColorKey            = s.copy_color_key;
        m_colorFormatKey          = s.color_format_key;
        m_colorSwatchEnabled      = s.color_swatch_enabled;
        m_copyHexPrefix           = s.copy_hex_prefix;
        m_copyRgbPrefix           = s.copy_rgb_prefix;
    }

    setAttribute(Qt::WA_DeleteOnClose);
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);

    if (m_cursorEnabled)
        setCursor(Qt::CrossCursor);
    else
        setCursor(Qt::BlankCursor);

    setGeometry(shot.geometry);
}

// ============================================================================
// 坐标换算
// ============================================================================

qreal SnipOverlay::dpr() const
{
    return m_shot.dpr();
}

QPoint SnipOverlay::samplePixel() const
{
    const QPixmap &pm = m_shot.pixmap;
    return {qBound(0, m_cursorPixel.x(), pm.width() - 1),
            qBound(0, m_cursorPixel.y(), pm.height() - 1)};
}

// ============================================================================
// 状态切换
// ============================================================================

void SnipOverlay::clearSelection()
{
    finishText(false);
    m_state = Idle;
    removeToolbar();
    m_editor.clear();
    setCursor(m_cursorEnabled ? Qt::CrossCursor : Qt::BlankCursor);
    update();
}

void SnipOverlay::enterSelected(const QRect& logical, const QRect& pixels)
{
    m_editor.setCrop(pixels);
    m_state = Selected;
    if (m_toolbar) m_toolbar->editBar()->select(Capture::Tool::Select);
    else showToolbar();
    syncEditor();
    emit regionSelected(this, logical);
    update();
}

void SnipOverlay::removeToolbar()
{
    if (m_toolbar) {
        m_toolbar->dismissMenu();
        m_toolbar->hide();
        m_toolbar->deleteLater();
        m_toolbar = nullptr;
    }
}

bool SnipOverlay::dismissMenu()
{
    return m_toolbar && m_toolbar->dismissMenu();
}


// ============================================================================
// 鼠标事件
// ============================================================================

void SnipOverlay::closeEvent(QCloseEvent* event)
{
    emit cancelled();
    QWidget::closeEvent(event);
}

void SnipOverlay::mousePressEvent(QMouseEvent *event)
{
    m_colorShiftPending = false;
    // 选好样式后直接落笔，无需先点一次画布关闭样式面板。
    if (m_toolbar && event->button() == Qt::LeftButton) {
        auto* tools = m_toolbar->editBar();
        if (tools->cancelCustom()) return;
        tools->dismissStyle();
    }
    if (dismissMenu()) return;
    if (m_text) {
        const auto point = (event->position() * dpr()).toPoint();
        if (event->button() == Qt::LeftButton && m_editor.textControlHit(point)) {
            m_text->setFocus();
            editPress(event);
        } else if (event->button() == Qt::LeftButton && m_editor.selected()->hit(point, dpr())) {
            m_selectingText = true;
            m_text->placeCursor(point, event->modifiers().testFlag(Qt::ShiftModifier));
        } else {
            finishText(true);
        }
        return;
    }
    if (event->button() == Qt::RightButton) {
        emit cancelled();
        return;
    }
    if (event->button() != Qt::LeftButton) return;
    if (m_state == Selected && editPress(event)) return;
    emit selectionStarted(this);
    if (m_toolbar) m_toolbar->hide();
    m_state = Dragging;
    m_anchor = event->position();
    m_cursorPixel = (m_anchor * dpr()).toPoint();
    updateHover();
    update();
}

QRect SnipOverlay::dragPixels() const
{
    return Capture::dragBounds((m_anchor * dpr()).toPoint(), m_cursorPixel).intersected(m_shot.pixmap.rect());
}

void SnipOverlay::mouseMoveEvent(QMouseEvent *event)
{
    if (m_state == Selected) {
        m_cursorPixel = (event->position() * dpr()).toPoint();
        if (m_selectingText) {
            m_text->placeCursor(m_cursorPixel, true);
        } else if (m_editor.busy()) {
            m_editor.drag(m_cursorPixel, event->modifiers().testFlag(Qt::ShiftModifier));
            syncText();
            if (m_editor.adjustingSegment()) updateEditCursor();
            if ((event->position() - m_anchor).manhattanLength() >= 2) m_toolbar->hide();
            update();
        } else {
            updateEditCursor();
        }
        return;
    }
    if (!m_cursorProvider) m_cursorPixel = (event->position() * dpr()).toPoint();
    if (m_state == Idle && isVisible() && keyboardGrabber() != this) grabKeyboard();
    syncCursorPosition();
}

void SnipOverlay::syncCursorPosition()
{
    if (m_cursorProvider) {
        int x, y;
        m_cursorProvider->getPos(x, y);
        m_cursorPixel = QPoint(x, y) - m_shot.physicalOrigin().toPoint();
    }
    if (m_state == Idle) updateHover();
    update();
}

void SnipOverlay::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton && m_selectingText) {
        // 系统可能合并最后一次移动，正文拖选也应以释放点为准。
        m_cursorPixel = (event->position() * dpr()).toPoint();
        m_text->placeCursor(m_cursorPixel, true);
        m_selectingText = false;
        return;
    }
    if (event->button() == Qt::LeftButton && m_editor.busy()) {
        m_cursorPixel = (event->position() * dpr()).toPoint();
        m_editor.release(m_cursorPixel, event->modifiers().testFlag(Qt::ShiftModifier));
        syncEditor();
        return;
    }
    if (event->button() != Qt::LeftButton || m_state != Dragging)
        return;

    m_cursorPixel = (event->position() * dpr()).toPoint();
    QPoint pt = event->pos();
    if ((pt - m_anchor.toPoint()).manhattanLength() < MIN_DRAG) {
        // 单击：优先取悬停窗口，否则整屏
        restoreSelection(m_hoverPixels.isEmpty() ? m_shot.pixmap.rect() : m_hoverPixels);
    } else {
        // 快速拖拽时，松开前的最后一次 move 可能被系统合并。
        const auto pixels = dragPixels();
        if (pixels.isEmpty()) {
            m_state = Idle;
            update();
            return;
        }
        enterSelected(Capture::dragBounds(m_anchor.toPoint(), pt).intersected(rect()), pixels);
    }
}

void SnipOverlay::mouseDoubleClickEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton || m_state != Selected || m_editor.busy()) return;
    const auto point = (event->position() * dpr()).toPoint();
    const auto* item = m_editor.selected();
    if (m_text) {
        if (item->hit(point, dpr())) m_text->placeCursor(point, false, true);
        return;
    }
    if (item && item->tool == Capture::Tool::Text && item->hit(point, dpr())) {
        beginText(item->start, true);
        m_text->placeCursor(point, false);
    } else if (m_toolbar->editBar()->tool() == Capture::Tool::Select) {
        if (m_editor.emptyCropHit(point)) confirm(m_plan.confirm);
    } else {
        editPress(event);
    }
}

void SnipOverlay::wheelEvent(QWheelEvent *event)
{
    if (!m_magnifierWheelZoom || !m_magnifierEnabled || m_state == Selected)
        return;
    int delta = event->angleDelta().y();
    if (delta > 0)
        m_magnifierZoom = qMin(20.0, m_magnifierZoom + 0.5);
    else if (delta < 0)
        m_magnifierZoom = qMax(4.0, m_magnifierZoom - 0.5);
    if (delta != 0) {
        m_labelNeedsAnim = true;
        update();
    }
}

void SnipOverlay::updateHover()
{
    const auto origin = m_shot.physicalOrigin().toPoint();
    m_hoverPixels = {};
    for (const auto &win : m_windows) {
        if (!win.rect.contains(origin + m_cursorPixel)) continue;
        m_hoverPixels = win.rect.translated(-origin).intersected(m_shot.pixmap.rect());
        break;
    }
}

// ============================================================================
// 键盘事件
// ============================================================================

bool SnipOverlay::matchCopyColorKey(QKeyEvent *event) const
{
    QKeySequence seq(m_copyColorKey);
    if (seq.count() != 1)
        return false;
    QKeyCombination combo = seq[0];
    return (event->key() == combo.key()
            && event->modifiers() == combo.keyboardModifiers());
}

bool SnipOverlay::moveCursorWithKey(QKeyEvent* event)
{
    if (!m_cursorKeyboardEnabled || m_state == Selected || !m_cursorProvider
        || event->modifiers() != Qt::NoModifier) return false;
    QPoint delta;
    const bool arrows = m_cursorKeyboardMode != "wasd";
    const bool wasd = m_cursorKeyboardMode != "arrows";
    switch (event->key()) {
    case Qt::Key_Left: if (arrows) delta.setX(-1); break;
    case Qt::Key_Right: if (arrows) delta.setX(1); break;
    case Qt::Key_Up: if (arrows) delta.setY(-1); break;
    case Qt::Key_Down: if (arrows) delta.setY(1); break;
    case Qt::Key_A: if (wasd) delta.setX(-1); break;
    case Qt::Key_D: if (wasd) delta.setX(1); break;
    case Qt::Key_W: if (wasd) delta.setY(-1); break;
    case Qt::Key_S: if (wasd) delta.setY(1); break;
    default: break;
    }
    if (delta.isNull()) return false;
    if (!event->isAutoRepeat()) {
        int x, y;
        m_cursorProvider->getPos(x, y);
        if (m_cursorProvider->setPos(x + delta.x(), y + delta.y())) {
            syncCursorPosition();
            emit cursorNudged();
        }
    }
    return true;
}

void SnipOverlay::keyPressEvent(QKeyEvent *event)
{
    if (m_state == Idle && m_canRepeat && event->keyCombination() == QKeyCombination(Qt::ControlModifier, Qt::Key_R)) {
        if (!event->isAutoRepeat()) emit repeatRequested();
        return;
    }
    if (event->key() == Qt::Key_Escape) {
        if (!event->isAutoRepeat()) emit cancelled();
        return;
    }
    if (m_state == Selected && m_editor.busy()) {
        if (event->key() == Qt::Key_Space && !event->isAutoRepeat() && m_editor.setDrawingMove(true, m_cursorPixel))
            updateEditCursor();
        return;
    }
    if (m_state == Selected && (m_text || m_toolbar->handleMenuKey(event) || editKey(event))) return;
    if (event->key() == Qt::Key_Shift && !event->isAutoRepeat()) {
        m_colorShiftPending = m_colorFormatKey == QStringLiteral("Shift")
            && m_state != Selected && m_colorLabelEnabled
            && !(event->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier));
    } else if (event->key() != Qt::Key_Shift) {
        m_colorShiftPending = false;
    }
    if (moveCursorWithKey(event)) {
        event->accept();
    } else if (m_state != Selected && m_colorLabelEnabled
               && m_colorFormatKey != QStringLiteral("Shift")
               && !m_colorFormatKey.isEmpty()
               && QKeySequence(event->keyCombination()) == QKeySequence(m_colorFormatKey)) {
        if (!event->isAutoRepeat()) {
            m_colorFormat = m_colorFormat == QStringLiteral("rgb") ? QStringLiteral("hex") : QStringLiteral("rgb");
            update();
        }
    } else if (m_state != Selected
               && m_colorLabelEnabled
               && matchCopyColorKey(event)) {
        // 复制像素颜色到剪贴板
        const QColor c = cursorColor();
        emit copyColorRequested(formatColorCopy(c.red(), c.green(), c.blue()));
    } else if (m_state == Selected) {
        if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) {
            confirm(m_plan.confirm);
        } else if (event->matches(QKeySequence::Copy)) {
            confirm(Capture::Action::Copy);
        } else if (event->matches(QKeySequence::SaveAs)) {
            confirm(Capture::Action::SaveAs);
        } else if (event->matches(QKeySequence::Save)) {
            confirm(Capture::Action::Save);
        }
    }
}

void SnipOverlay::keyReleaseEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Space && !event->isAutoRepeat() && m_editor.setDrawingMove(false, m_cursorPixel)) {
        updateEditCursor();
        return;
    }
    if (event->key() == Qt::Key_Shift && !event->isAutoRepeat()) {
        if (m_colorShiftPending && m_state != Selected && m_colorLabelEnabled) {
            m_colorFormat = m_colorFormat == QStringLiteral("rgb")
                ? QStringLiteral("hex") : QStringLiteral("rgb");
            update();
        }
        m_colorShiftPending = false;
    }
    QWidget::keyReleaseEvent(event);
}

// ============================================================================
// paintEvent 主入口
// ============================================================================

void SnipOverlay::paintEvent(QPaintEvent * /*event*/)
{
    QPainter painter(this);
    const bool showGuides = m_state == Dragging || (m_state == Idle && underMouse());
    const QRect cross = showGuides ? Capture::crosshairCenter(m_cursorPixel, m_crosshair.thickness) : QRect();
    const QRect crop = m_state == Idle ? m_hoverPixels :
                       m_state == Selected ? selectionPixels() : dragPixels();

    Capture::drawSelection(painter, m_shot, m_editor, crop, cross, m_crosshair);
    if (m_text) m_text->drawGuides(painter);
    if (m_state == Selected)
        Capture::drawEditorGrips(painter, m_editor, m_shot, m_toolbar->editBar()->tool() == Capture::Tool::Select);
    if (m_state != Idle && !crop.isEmpty())
        drawSizeLabel(painter, crop, cross);
    if (showGuides)
        drawIdleOverlays(painter);
    drawHint(painter);
}

void SnipOverlay::drawIdleOverlays(QPainter &painter)
{
    const auto local = QPointF(m_cursorPixel) / dpr();
    const qreal cx = local.x();
    const qreal cy = local.y();

    if (m_magnifierEnabled)
        drawMagnifierInline(painter, cx, cy);
    else
        drawInfoLabel(painter, cx, cy);
}

// ============================================================================
// 放大镜 — inline drawing (matching Python's approach to avoid widget lag)
// ============================================================================

SnipOverlay::MgFrame SnipOverlay::prepareMgFrame(qreal cx, qreal cy)
{
    MgFrame f;
    f.zoom = m_magnifierZoom;
    f.half = m_magnifierSize;

    const auto pixel = samplePixel();
    f.physCx = pixel.x();
    f.physCy = pixel.y();
    const auto& pm = m_shot.pixmap;
    const int pmW = pm.width(), pmH = pm.height();

    f.isPad = (m_edgeMode == QStringLiteral("pad"));
    double zoom = f.zoom;
    int half = f.half;

    if (f.isPad) {
        f.fullLeft = f.physCx - half;
        f.fullTop  = f.physCy - half;
        f.fullW = 2 * half;
        f.fullH = 2 * half;
        f.srcLeft = qMax(0, f.fullLeft);
        f.srcTop  = qMax(0, f.fullTop);
        int srcRight  = qMin(pmW, f.physCx + half);
        int srcBottom = qMin(pmH, f.physCy + half);
        f.srcW = srcRight - f.srcLeft;
        f.srcH = srcBottom - f.srcTop;
        f.dispW = f.fullW * zoom;
        f.dispH = f.fullH * zoom;
    } else {
        f.srcLeft = qMax(0, f.physCx - half);
        f.srcTop  = qMax(0, f.physCy - half);
        int srcRight  = qMin(pmW, f.physCx + half);
        int srcBottom = qMin(pmH, f.physCy + half);
        f.srcW = srcRight - f.srcLeft;
        f.srcH = srcBottom - f.srcTop;
        if (f.srcW <= 0 || f.srcH <= 0)
            return f; // invalid frame
        f.dispW = f.srcW * zoom;
        f.dispH = f.srcH * zoom;
    }

    // Position: default to top-right of cursor, flip if out of bounds
    int gap = 40;
    double mgX = cx + gap;
    double mgY = cy - f.dispH - gap;
    if (mgX + f.dispW > width())
        mgX = cx - f.dispW - gap;
    if (mgY < 0)
        mgY = cy + gap;
    f.mgX = qBound(0.0, mgX, width() - f.dispW);
    f.mgY = qBound(0.0, mgY, height() - f.dispH);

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

void SnipOverlay::drawMagnifierInline(QPainter &painter, qreal cx, qreal cy)
{
    MgFrame f = prepareMgFrame(cx, cy);
    if (f.dispW <= 0 || f.dispH <= 0)
        return;

    // Prepare label info
    QString coord = coordText();
    QString color = colorText();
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

void SnipOverlay::drawMgPixels(QPainter &painter, const MgFrame &f)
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

void SnipOverlay::drawMgOverlays(QPainter &painter, const MgFrame &f)
{
    double zoom = f.zoom;
    qreal d = dpr();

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
// 放大镜动画系统 (matching Python's _animate_labels / _compute_label_targets)
// ============================================================================

void SnipOverlay::computeLabelTargets(const MgFrame &f, QPainter &painter)
{
    Q_UNUSED(painter)
    if (!f.hasLabels) return;

    QFontMetrics metrics = painter.fontMetrics();
    double textH = metrics.height() + 8;
    double coordW = f.coordText.isEmpty() ? 0 : metrics.horizontalAdvance(f.coordText) + 12;
    const QSizeF colorSize = colorLabelSize(metrics, f.colorText);
    double colorW = colorSize.width();
    m_hintSize = f.colorText.isEmpty() ? QSizeF() : QSizeF(metrics.horizontalAdvance(colorShortcutText()) + 12, textH);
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

void SnipOverlay::animateLabels(const MgFrame &f)
{
    // Zoom-change: magnifier snaps immediately, labels animate
    if (m_labelNeedsAnim) {
        m_mgPos = QPointF(f.mgX, f.mgY);
    }

    // If animation is running: on zoom-change restart label anim; on flip keep running
    if (m_labelAnimGroup && m_labelAnimGroup->state() == QParallelAnimationGroup::Running) {
        if (m_labelNeedsAnim && f.hasLabels) {
            m_labelAnimGroup->stop();
            m_labelAnimGroup->deleteLater();
            m_labelAnimGroup = nullptr;
        } else {
            return;
        }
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

    if (m_labelAnimGroup) {
        m_labelAnimGroup->stop();
        m_labelAnimGroup->deleteLater();
    }

    auto makeAnim = [this](QPointF start, QPointF end) -> QVariantAnimation* {
        auto* a = new QVariantAnimation(this);
        a->setDuration(120);
        a->setStartValue(start);
        a->setEndValue(end);
        a->setEasingCurve(QEasingCurve::Linear);
        return a;
    };

    auto* group = new QParallelAnimationGroup(this);

    if (needsMgFlip) {
        auto* mgAnim = makeAnim(m_mgPos, QPointF(f.mgX, f.mgY));
        connect(mgAnim, &QVariantAnimation::valueChanged, this, [this](const QVariant &v) {
            m_mgPos = v.toPointF();
            update();
        });
        group->addAnimation(mgAnim);
    } else {
        m_mgPos = QPointF(f.mgX, f.mgY);
    }

    if (needsLabelsZoom || needsLabelsFlip) {
        auto* coordAnim = makeAnim(m_coordPos, m_coordTarget);
        connect(coordAnim, &QVariantAnimation::valueChanged, this, [this](const QVariant &v) {
            m_coordPos = v.toPointF();
            update();
        });
        group->addAnimation(coordAnim);

        auto* colorAnim = makeAnim(m_colorPos, m_colorTarget);
        connect(colorAnim, &QVariantAnimation::valueChanged, this, [this](const QVariant &v) {
            m_colorPos = v.toPointF();
            update();
        });
        group->addAnimation(colorAnim);
        auto* hintAnim = makeAnim(m_hintPos, m_hintTarget);
        connect(hintAnim, &QVariantAnimation::valueChanged, this, [this](const QVariant& v) {
            m_hintPos = v.toPointF();
            update();
        });
        group->addAnimation(hintAnim);
    }

    connect(group, &QParallelAnimationGroup::finished, this, &SnipOverlay::onLabelAnimDone);
    group->start();
    m_labelAnimGroup = group;
}

void SnipOverlay::applyMgDisplayPos(MgFrame &f)
{
    if (m_mgPos.x() >= 0) {
        f.mgX = m_mgPos.x();
        f.mgY = m_mgPos.y();
    }
}

void SnipOverlay::onLabelAnimDone()
{
    // 动画自然结束：释放动画组对象（deleteLater 排队删除），
    // 避免每次放大镜翻转/变倍动画泄漏一个 QParallelAnimationGroup。
    // 与 animateLabels 中 stop+deleteLater 的清理方式保持一致（双重 deleteLater 幂等）。
    if (m_labelAnimGroup) {
        m_labelAnimGroup->deleteLater();
        m_labelAnimGroup = nullptr;
    }
}

// ============================================================================
// 放大镜标签 (使用动画后的位置)
// ============================================================================

void SnipOverlay::drawMgLabels(QPainter &painter, const MgFrame &f)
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
        qBound(0.0, bounds.x(), qMax(0.0, width() - bounds.width())) - bounds.x(),
        qBound(0.0, bounds.y(), qMax(0.0, height() - bounds.height())) - bounds.y());
    coordPos += offset;
    colorPos += offset;
    hintPos += offset;

    drawInfoLabelRects(painter, f.coordText, f.colorText,
                       coordPos, colorPos, m_coordSize, m_colorSize, hintPos, m_hintSize);
}

void SnipOverlay::drawZoomLabel(QPainter &painter, double mgX, double mgY, double zoom)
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

void SnipOverlay::drawHint(QPainter &painter)
{
    if (m_state != Idle)
        return;

    QString text = QStringLiteral("拖动框选 · 单击选窗 · 双击/回车%1 · Esc 取消").arg(m_plan.description());
    if (m_canRepeat) text += QStringLiteral(" · Ctrl+R 上次区域");
    QFontMetrics metrics = painter.fontMetrics();
    double w = metrics.horizontalAdvance(text) + 24;
    double h = metrics.height() + 12;
    double x = (width() - w) / 2.0;

    painter.fillRect(QRectF(x, 24, w, h), QColor(0, 0, 0, 150));
    painter.setPen(QColor(255, 255, 255));
    painter.drawText(QRectF(x, 24, w, h), Qt::AlignCenter, text);
}

// ============================================================================
// 选区尺寸标签
// ============================================================================

void SnipOverlay::drawSizeLabel(QPainter &painter, const QRect &crop, const QRect &cross)
{
    const QRectF sel(QPointF(crop.topLeft()) / dpr(), QSizeF(crop.size()) / dpr());
    const auto text = QStringLiteral("%1 × %2").arg(crop.width()).arg(crop.height());
    QFontMetrics metrics = painter.fontMetrics();
    double w = metrics.horizontalAdvance(text) + 12;
    double h = metrics.height() + 8;
    const qreal gap = m_state == Selected ? 11 : 4;
    const qreal maxX = qMax(0.0, width() - w);
    qreal x = qMin(sel.left(), maxX);
    qreal y = sel.top() - h - gap;
    if (!cross.isEmpty()) {
        // 从十字线的实际外沿留白，贴近屏幕边缘时切换到另一侧。
        const qreal left = cross.left() / dpr() - w - gap;
        const qreal right = (cross.right() + 1) / dpr() + gap;
        if (x > left && x < right)
            x = left >= 0 && (right > maxX || x - left < right - x) ? left : right;
        y = qMin(y, cross.top() / dpr() - h - gap);
        if (y < 0)
            y = (cross.bottom() + 1) / dpr() + gap;
    }
    x = qBound(0.0, x, maxX);
    if (y < 0 || y + h > height()) y = sel.top() + gap;

    painter.fillRect(QRectF(x, y, w, h), QColor(0, 0, 0, 170));
    painter.setPen(QColor(255, 255, 255));
    painter.drawText(QRectF(x, y, w, h), Qt::AlignCenter, text);
}

// ============================================================================
// 信息标签（坐标 + 颜色）
// ============================================================================

QString SnipOverlay::coordText() const
{
    if (!m_coordLabelEnabled)
        return {};
    const auto pos = m_shot.physicalOrigin().toPoint() + m_cursorPixel;
    return QStringLiteral("坐标：%1, %2").arg(pos.x()).arg(pos.y());
}

QString SnipOverlay::colorText() const
{
    if (!m_colorLabelEnabled)
        return {};
    const QColor c = cursorColor();
    return QStringLiteral("色值：%1").arg(formatColorText(c.red(), c.green(), c.blue()));
}

QString SnipOverlay::colorShortcutText() const
{
    const QString key = QKeySequence(m_copyColorKey).toString(QKeySequence::NativeText);
    const QString formatKey = m_colorFormatKey == QStringLiteral("Shift") ? m_colorFormatKey
        : QKeySequence(m_colorFormatKey).toString(QKeySequence::NativeText);
    QStringList hints;
    if (!key.isEmpty()) hints << QStringLiteral("按 %1 复制色值").arg(key);
    if (!formatKey.isEmpty()) hints << QStringLiteral("%1 切换格式").arg(formatKey);
    return hints.join(QStringLiteral(" · "));
}

QSizeF SnipOverlay::colorLabelSize(const QFontMetrics& metrics, const QString& color) const
{
    if (color.isEmpty()) return {};
    const int rowHeight = metrics.height() + 8;
    return QSizeF(metrics.horizontalAdvance(color) + 12
                      + (m_colorSwatchEnabled ? metrics.height() + 6 : 0), rowHeight);
}

QColor SnipOverlay::cursorColor() const
{
    return m_shot.pixmap.toImage().pixelColor(samplePixel());
}

QString SnipOverlay::formatColorText(int r, int g, int b) const
{
    if (m_colorFormat == QStringLiteral("rgb"))
        return QStringLiteral("%1, %2, %3").arg(r).arg(g).arg(b);
    else
        return QStringLiteral("#%1%2%3")
            .arg(r, 2, 16, QLatin1Char('0'))
            .arg(g, 2, 16, QLatin1Char('0'))
            .arg(b, 2, 16, QLatin1Char('0'));
}

QString SnipOverlay::formatColorCopy(int r, int g, int b) const
{
    if (m_colorFormat == QStringLiteral("rgb")) {
        QString vals = QStringLiteral("%1, %2, %3").arg(r).arg(g).arg(b);
        return m_copyRgbPrefix ? QStringLiteral("rgb(%1)").arg(vals) : vals;
    } else {
        QString h = QStringLiteral("%1%2%3")
            .arg(r, 2, 16, QLatin1Char('0'))
            .arg(g, 2, 16, QLatin1Char('0'))
            .arg(b, 2, 16, QLatin1Char('0'));
        return m_copyHexPrefix ? QStringLiteral("#%1").arg(h) : h;
    }
}

void SnipOverlay::drawInfoLabel(QPainter &painter, qreal cx, qreal cy, int gap)
{
    QString coord = coordText();
    QString color = colorText();
    if (coord.isEmpty() && color.isEmpty())
        return;

    QFontMetrics metrics = painter.fontMetrics();
    double textH = metrics.height() + 8;
    double coordW = coord.isEmpty() ? 0 : metrics.horizontalAdvance(coord) + 12;
    const QSizeF colorSize = colorLabelSize(metrics, color);
    double colorW = color.isEmpty() ? 0 : qMax(colorSize.width(), qreal(metrics.horizontalAdvance(colorShortcutText()) + 12));
    double labelW = qMax(coordW, colorW);
    double totalH = (coord.isEmpty() ? 0 : textH) + colorSize.height() + (color.isEmpty() ? 0 : textH);

    double x = cx + gap;
    double y = cy + gap;
    if (x + labelW > width())
        x = cx - labelW - gap;
    if (y + totalH > height())
        y = cy - totalH - gap;
    x = qBound(0.0, x, width() - labelW);
    y = qBound(0.0, y, height() - totalH);

    QPointF coordPos(x, y);
    QPointF colorPos(x, y + (coord.isEmpty() ? 0 : textH));
    drawInfoLabelRects(painter, coord, color,
                       coordPos, colorPos,
                       QSizeF(labelW, textH), QSizeF(labelW, colorSize.height()),
                       colorPos + QPointF(0, colorSize.height()), QSizeF(labelW, textH));
}

void SnipOverlay::drawInfoLabelRects(QPainter &painter,
                                     const QString &coord, const QString &color,
                                     QPointF coordPos, QPointF colorPos,
                                     QSizeF coordSize, QSizeF colorSize,
                                     QPointF hintPos, QSizeF hintSize)
{
    if (!coord.isEmpty()) {
        QColor bg(m_coordLabelBgColorStr);
        bg.setAlphaF(m_coordLabelBgAlpha / 100.0);
        painter.fillRect(QRectF(coordPos, coordSize), bg);
        QColor textC(m_coordLabelTextColorStr);
        textC.setAlphaF(m_coordLabelTextAlpha / 100.0);
        painter.setPen(textC);
        painter.drawText(QRectF(coordPos, coordSize),
                         Qt::AlignLeft | Qt::AlignVCenter, coord);
    }
    if (!color.isEmpty()) {
        QColor bg(m_colorLabelBgColorStr);
        bg.setAlphaF(m_colorLabelBgAlpha / 100.0);
        painter.fillRect(QRectF(colorPos, colorSize), bg);
        QColor textC(m_colorLabelTextColorStr);
        textC.setAlphaF(m_colorLabelTextAlpha / 100.0);
        painter.setPen(textC);
        const qreal rowHeight = painter.fontMetrics().height() + 8;
        const qreal swatchSize = painter.fontMetrics().height();
        if (m_colorSwatchEnabled)
            Capture::drawColorSwatch(painter, dpr(), colorPos + QPointF(6, 4), swatchSize, cursorColor(), textC);
        const qreal textOffset = m_colorSwatchEnabled ? swatchSize + 12 : 6;
        painter.drawText(QRectF(colorPos.x() + textOffset, colorPos.y(),
                               colorSize.width() - textOffset - 6, rowHeight),
                         Qt::AlignLeft | Qt::AlignVCenter, color);
        painter.fillRect(QRectF(hintPos, hintSize), bg);
        painter.drawText(QRectF(hintPos, hintSize), Qt::AlignCenter, colorShortcutText());
    }
}
