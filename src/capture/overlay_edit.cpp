#include "overlay.h"
#include "toolbar.h"
#include "edit_bar.h"
#include "editor_interaction.h"
#include "text_input.h"
#include "rendering/annotations.h"

#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QInputMethod>
#include <QGuiApplication>

using Capture::EditorInteraction;
using Capture::Tool;

namespace {
QCursor filterBrushCursor(int width, qreal scale)
{
    // 使用系统光标承载实际笔宽，悬停时无需重绘整张截图，成图也不会带出指示圈。
    const int diameter = qMax(1, qRound(width * scale));
    const int extent = diameter + 6;
    QPixmap image(extent, extent);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    const QRectF circle(3., 3., diameter, diameter);
    painter.setPen(QPen(QColor(0, 0, 0, 185), 3.));
    painter.drawEllipse(circle);
    painter.setPen(QPen(Qt::white, 1.));
    painter.drawEllipse(circle);
    painter.end();
    image.setDevicePixelRatio(scale);
    return QCursor(image);
}
} // namespace

void SnipOverlay::showToolbar()
{
    m_toolbar = new SnipToolbar(m_toolbarOpacity, this, m_plan);
    connect(m_toolbar, &SnipToolbar::actionChosen, this, &SnipOverlay::confirm);
    m_interaction = new EditorInteraction(m_editor, *m_toolbar);
    connect(m_interaction, &EditorInteraction::finishTextRequested, this, [this] { finishText(true); });
    connect(m_interaction, &EditorInteraction::changed, this, &SnipOverlay::syncEditor);
    connect(m_interaction, &EditorInteraction::previewChanged, this, [this] {
        syncText();
        update();
    });
}

void SnipOverlay::syncEditor()
{
    if (!m_toolbar) return;
    syncText();
    m_toolbar->editBar()->sync(m_editor);
    if (m_state == Selected) {
        const auto crop = selectionPixels();
        const QRectF area(QPointF(crop.topLeft()) / dpr(), QSizeF(crop.size()) / dpr());
        m_toolbar->showAtSelection(area.toAlignedRect());
    }
    updateEditCursor();
    update();
}

void SnipOverlay::updateEditCursor()
{
    const auto* tools = m_toolbar->editBar();
    const auto shape = m_editor.cursor(m_cursorPixel, tools->tool());
    if (shape == Qt::CrossCursor && Capture::isFilterTool(tools->tool()) && tools->style().brush) {
        const int width = tools->style().brushWidth;
        if (cursor().shape() != Qt::BitmapCursor || m_cursorBrushWidth != width) {
            m_cursorBrushWidth = width;
            setCursor(filterBrushCursor(width, dpr()));
        }
        return;
    }
    if (cursor().shape() != shape) setCursor(shape);
}

void SnipOverlay::restoreSelection(const QRect& pixels)
{
    if (pixels.isEmpty() || !m_shot.pixmap.rect().contains(pixels)) return;
    const QRectF logical(QPointF(pixels.topLeft()) / dpr(), QSizeF(pixels.size()) / dpr());
    enterSelected(logical.toAlignedRect().intersected(rect()), pixels);
}

QPixmap SnipOverlay::image() const
{
    return Capture::renderImage(m_editor, m_shot);
}

void SnipOverlay::confirm(Capture::Actions actions)
{
    if (m_state != Selected || m_editor.busy()) return;
    finishText(true);
    emit actionChosen(actions);
}

bool SnipOverlay::editPress(QMouseEvent* event)
{
    auto* tools = m_toolbar->editBar();
    m_anchor = event->position();
    m_cursorPixel = (m_anchor * dpr()).toPoint();
    updateEditCursor();
    if (!m_editor.press(m_cursorPixel, tools->tool(), tools->style())) {
        if (tools->tool() != Tool::Text || !m_shot.pixmap.rect().contains(m_cursorPixel)) return false;
        m_editor.deselect();
        beginText(m_cursorPixel, false);
        return true;
    }
    if (m_editor.busy()) {
        updateEditCursor();
        update();
    } else {
        syncEditor();
    }
    return true;
}

void SnipOverlay::beginText(QPoint point, bool replace)
{
    m_editor.beginText(point, m_toolbar->editBar()->style(), replace);
    if (!m_editor.editingText()) return;
    m_text = new Capture::TextInput(this, *m_editor.selected(), dpr());
    connect(m_text, &Capture::TextInput::draftChanged, this, [this](const QString& text) {
        m_editor.updateText(text);
        syncText();
        update();
    });
    m_text->installEventFilter(this);
    // 画布接收鼠标，输入框保留键盘和输入法焦点。
    setFocusPolicy(Qt::TabFocus);
    if (keyboardGrabber() == this) releaseKeyboard();
    m_text->show();
    m_text->setFocus();
    syncEditor();
}

void SnipOverlay::syncText()
{
    if (m_text && m_editor.editingText()) m_text->sync(*m_editor.selected());
}

void SnipOverlay::finishText(bool commit)
{
    if (!m_text) return;
    if (commit && m_text->hasFocus()) QGuiApplication::inputMethod()->commit();
    auto* edit = m_text;
    m_text = nullptr;
    m_selectingText = false;
    disconnect(edit, nullptr, this, nullptr);
    if (commit) m_editor.updateText(edit->toPlainText());
    m_editor.finishText(commit);
    edit->setObjectName({});
    edit->hide();
    edit->deleteLater();
    setFocusPolicy(Qt::StrongFocus);
    if (isVisible()) {
        setFocus();
        grabKeyboard();
    }
    syncEditor();
}

bool SnipOverlay::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == m_text && event->type() == QEvent::KeyPress) {
        auto* key = static_cast<QKeyEvent*>(event);
        if (key->key() == Qt::Key_Escape) {
            if (!key->isAutoRepeat()) emit cancelled();
            return true;
        }
        if (key->key() == Qt::Key_Return || key->key() == Qt::Key_Enter) {
            if (key->modifiers().testFlag(Qt::ShiftModifier)) m_text->insertPlainText("\n");
            else finishText(true);
            return true;
        }
    }
    return QWidget::eventFilter(watched, event);
}
