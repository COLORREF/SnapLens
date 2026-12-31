#include "overlay.h"
#include "toolbar.h"
#include "edit_bar.h"
#include "text_input.h"
#include "rendering/annotations.h"

#include <QKeyEvent>
#include <QLayout>
#include <QMouseEvent>
#include <QInputMethod>
#include <QGuiApplication>

using Capture::Command;
using Capture::Tool;

void SnipOverlay::showToolbar()
{
    m_toolbar = new SnipToolbar(m_toolbarOpacity, this, m_plan);
    auto* tools = m_toolbar->editBar();
    connect(m_toolbar, &SnipToolbar::actionChosen, this, &SnipOverlay::confirm);
    connect(tools, &Capture::EditBar::layoutChanged, this, &SnipOverlay::positionToolbar);
    connect(tools, &Capture::EditBar::toolChanged, this, [this, tools] {
        dismissMenu();
        finishText(true);
        const auto* mark = m_editor.selected();
        if (tools->tool() != Tool::Select || !tools->expanded() || !mark || (!mark->segment() && mark->tool != Tool::Text))
            m_editor.deselect();
        syncEditor();
    });
    connect(tools, &Capture::EditBar::sizePreview, this, [this, tools](int size) {
        m_editor.previewSize(size, tools->tool());
        syncText();
        update();
    });
    connect(tools, &Capture::EditBar::anglePreview, this, [this](int angle) {
        m_editor.previewAngle(angle);
        syncText();
        update();
    });
    connect(tools, &Capture::EditBar::styleChanged, this, [this, tools](Capture::Style style) {
        m_editor.setStyle(style, tools->tool());
        syncEditor();
    });
    connect(tools, &Capture::EditBar::watermarkPreviewed, this, [this](const Capture::Watermark& value) {
        m_editor.previewWatermark(value);
        update();
    });
    connect(tools, &Capture::EditBar::watermarkAccepted, this, [this](const Capture::Watermark& value) {
        m_editor.setWatermark(value);
        syncEditor();
    });
    connect(tools, &Capture::EditBar::watermarkRemoved, this, [this] {
        m_editor.removeWatermark();
        syncEditor();
    });
    connect(tools, &Capture::EditBar::watermarkCancelled, this, [this] {
        m_editor.cancelWatermarkPreview();
        syncEditor();
    });
    connect(tools, &Capture::EditBar::command, this, &SnipOverlay::editCommand);
}

void SnipOverlay::positionToolbar()
{
    if (!m_toolbar || m_state != Selected) return;
    auto* bar = m_toolbar;
    bar->show();
    bar->layout()->activate();
    bar->resize(bar->sizeHint());
    const auto crop = selectionPixels();
    const auto area = QRectF(QPointF(crop.topLeft()) / dpr(), QSizeF(crop.size()) / dpr()).toAlignedRect();
    const int right = qMax(4, width() - bar->width() - 4);
    const int bottom = qMax(4, height() - bar->height() - 4);
    QPoint pos = bar->pos();
    if (!bar->manuallyPlaced()) {
        pos = QPoint(area.right() - bar->width() + 1, area.bottom() + 10);
        if (pos.y() > bottom) pos.setY(area.top() - bar->height() - 10);
        if (pos.y() < 4) pos.setY(area.bottom() - bar->height() - 8);
    }
    bar->move(qBound(4, pos.x(), right), qBound(4, pos.y(), bottom));
    bar->raise();
    bar->editBar()->positionStyle(area);
}

void SnipOverlay::syncEditor()
{
    if (!m_toolbar) return;
    syncText();
    m_toolbar->editBar()->sync(m_editor);
    updateEditCursor();
    update();
}

void SnipOverlay::updateEditCursor()
{
    const auto shape = m_editor.cursor(m_cursorPixel, m_toolbar->editBar()->tool());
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

void SnipOverlay::editCommand(Command command)
{
    if (m_editor.busy()) return;
    dismissMenu();
    finishText(true);
    switch (command) {
    case Command::Undo: m_editor.undo(); break;
    case Command::Redo: m_editor.redo(); break;
    case Command::Delete: m_editor.remove(); break;
    case Command::Clear: m_editor.clearMarks(); break;
    }
    syncEditor();
}

bool SnipOverlay::editKey(QKeyEvent* event)
{
    if (event->matches(QKeySequence::Undo)) { editCommand(Command::Undo); return true; }
    if (event->matches(QKeySequence::Redo) || event->keyCombination() == QKeyCombination(Qt::ControlModifier, Qt::Key_Y)) {
        editCommand(Command::Redo);
        return true;
    }
    const bool shift = event->modifiers() == Qt::ShiftModifier;
    if (event->modifiers() != Qt::NoModifier && !shift) return false;
    QPoint delta;
    switch (event->key()) {
    case Qt::Key_Left: delta.setX(-1); break;
    case Qt::Key_Right: delta.setX(1); break;
    case Qt::Key_Up: delta.setY(-1); break;
    case Qt::Key_Down: delta.setY(1); break;
    }
    if (!delta.isNull()) {
        m_editor.nudge(shift ? delta * 10 : delta);
        syncEditor();
        return true;
    }
    if (shift) return false;
    auto* tools = m_toolbar->editBar();
    if (event->key() == Qt::Key_Delete) { editCommand(Command::Delete); return true; }
    if (event->key() == Qt::Key_E) {
        if (!event->isAutoRepeat()) tools->toggle();
        return true;
    }
    static constexpr struct { int key; Tool tool; } bindings[] = {
        {Qt::Key_V, Tool::Select}, {Qt::Key_R, Tool::Rectangle}, {Qt::Key_O, Tool::Ellipse},
        {Qt::Key_L, Tool::Line}, {Qt::Key_A, Tool::Arrow}, {Qt::Key_P, Tool::Pen},
        {Qt::Key_H, Tool::Marker}, {Qt::Key_T, Tool::Text}, {Qt::Key_N, Tool::Number},
        {Qt::Key_M, Tool::Mosaic}, {Qt::Key_G, Tool::Highlight}, {Qt::Key_W, Tool::Watermark}
    };
    for (const auto& binding : bindings) {
        if (binding.key == event->key()) {
            if (!event->isAutoRepeat()) tools->select(binding.tool);
            return true;
        }
    }
    return false;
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
