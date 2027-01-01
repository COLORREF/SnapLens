#include "overlay.h"
#include "toolbar.h"
#include "editor_interaction.h"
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
    , m_info(m_shot, settings)
    , m_magnifier(m_shot, m_info, settings)
    , m_windows(windows)
    , m_cursorProvider(cursorProvider)
    , m_editor(shot.pixmap.size(), shot.dpr())
{
    connect(&m_magnifier, &Capture::Magnifier::repaintRequested, this, [this] { update(); });
    if (settings) {
        const auto &s = *settings;
        m_toolbarOpacity          = s.toolbar_opacity / 100.0;
        m_crosshair.thickness = s.crosshair_enabled ? s.crosshair_thickness : 0;
        m_crosshair.invert = s.crosshair_invert;
        if (!m_crosshair.invert) {
            m_crosshair.color = QColor(s.crosshair_color);
            m_crosshair.color.setAlphaF(s.crosshair_alpha / 100.0);
        }
        m_cursorEnabled           = s.cursor_enabled;
        m_cursorKeyboardEnabled   = s.cursor_keyboard_enabled;
        m_cursorKeyboardMode      = s.cursor_keyboard_mode;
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
        disconnect(m_toolbar, nullptr, this, nullptr);
        delete m_interaction;
        m_interaction = nullptr;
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
    if (m_state != Selected) m_magnifier.zoom(event->angleDelta().y());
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
    QKeySequence seq(m_info.copyKey());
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
    if (m_state == Selected && (m_text || m_interaction->handleKey(event))) return;
    if (event->key() == Qt::Key_Shift && !event->isAutoRepeat()) {
        m_colorShiftPending = m_info.formatKey() == QStringLiteral("Shift")
            && m_state != Selected && m_info.colorEnabled()
            && !(event->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier));
    } else if (event->key() != Qt::Key_Shift) {
        m_colorShiftPending = false;
    }
    if (moveCursorWithKey(event)) {
        event->accept();
    } else if (m_state != Selected && m_info.colorEnabled()
               && m_info.formatKey() != QStringLiteral("Shift")
               && !m_info.formatKey().isEmpty()
               && QKeySequence(event->keyCombination()) == QKeySequence(m_info.formatKey())) {
        if (!event->isAutoRepeat()) {
            m_info.toggleFormat();
            update();
        }
    } else if (m_state != Selected
               && m_info.colorEnabled()
               && matchCopyColorKey(event)) {
        // 复制像素颜色到剪贴板
        emit copyColorRequested(m_info.copyText(m_cursorPixel));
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
        if (m_colorShiftPending && m_state != Selected && m_info.colorEnabled()) {
            m_info.toggleFormat();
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

    Capture::drawSelection(painter, m_shot, m_editor, crop, cross, m_crosshair, &m_sceneCache);
    if (m_text) m_text->drawGuides(painter);
    if (m_state == Selected)
        Capture::drawEditorGrips(painter, m_editor, m_shot, m_toolbar->editBar()->tool() == Capture::Tool::Select);
    if (m_state != Idle && !crop.isEmpty())
        drawSizeLabel(painter, crop, cross);
    if (showGuides)
        m_magnifier.draw(painter, size(), m_cursorPixel);
    drawHint(painter);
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
