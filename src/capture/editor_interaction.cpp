#include "editor_interaction.h"
#include "edit_bar.h"
#include "editor.h"
#include "toolbar.h"

#include <QKeyEvent>

namespace Capture {

EditorInteraction::EditorInteraction(Editor& editor, SnipToolbar& toolbar)
    : QObject(&toolbar), m_editor(editor), m_toolbar(toolbar), m_tools(*toolbar.editBar())
{
    connect(&m_tools, &EditBar::command, this, &EditorInteraction::execute);
    connect(&m_tools, &EditBar::toolChanged, this, &EditorInteraction::changeTool);
    connect(&m_tools, &EditBar::sizePreview, this, [this](int size) {
        m_editor.previewSize(size, m_tools.tool());
        emit previewChanged();
    });
    connect(&m_tools, &EditBar::anglePreview, this, [this](int angle) {
        m_editor.previewAngle(angle);
        emit previewChanged();
    });
    connect(&m_tools, &EditBar::brushWidthPreview, this, [this](int width) {
        m_editor.previewBrushWidth(width, m_tools.tool());
        emit previewChanged();
    });
    connect(&m_tools, &EditBar::filterModeChanged, this, [this] {
        m_editor.deselect();
        emit changed();
    });
    connect(&m_tools, &EditBar::styleChanged, this, [this](Style style) {
        m_editor.setStyle(style, m_tools.tool());
        emit changed();
    });
    connect(&m_tools, &EditBar::watermarkPreviewed, this, [this](const Watermark& value) {
        m_editor.previewWatermark(value);
        emit previewChanged();
    });
    connect(&m_tools, &EditBar::watermarkAccepted, this, [this](const Watermark& value) {
        m_editor.setWatermark(value);
        emit changed();
    });
    connect(&m_tools, &EditBar::watermarkRemoved, this, [this] {
        m_editor.removeWatermark();
        emit changed();
    });
    connect(&m_tools, &EditBar::watermarkCancelled, this, [this] {
        m_editor.cancelPreview();
        emit changed();
    });
}

void EditorInteraction::finishInput()
{
    m_toolbar.dismissMenu();
    if (m_editor.editingText()) emit finishTextRequested();
}

void EditorInteraction::changeTool()
{
    finishInput();
    // 切回选择工具时保留线段端点和文字框，方便继续调整。
    const auto* mark = m_editor.selected();
    const bool keep = m_tools.tool() == Tool::Select && m_tools.expanded() && mark
        && (mark->segment() || mark->tool == Tool::Text);
    if (!keep) m_editor.deselect();
    emit changed();
}

void EditorInteraction::execute(Command command)
{
    if (m_editor.busy()) return;
    finishInput();
    switch (command) {
    case Command::Undo: m_editor.undo(); break;
    case Command::Redo: m_editor.redo(); break;
    case Command::Delete: m_editor.remove(); break;
    case Command::Clear: m_editor.clearMarks(); break;
    }
    emit changed();
}

bool EditorInteraction::handleKey(QKeyEvent* event)
{
    if (m_toolbar.handleMenuKey(event)) return true;
    if (event->matches(QKeySequence::Undo)) {
        execute(Command::Undo);
        return true;
    }
    if (event->matches(QKeySequence::Redo) || event->keyCombination() == QKeyCombination(Qt::ControlModifier, Qt::Key_Y)) {
        execute(Command::Redo);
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
        emit changed();
        return true;
    }
    if (shift) return false;
    if (event->key() == Qt::Key_Delete) {
        execute(Command::Delete);
        return true;
    }
    if (event->key() == Qt::Key_E) {
        if (!event->isAutoRepeat()) m_tools.toggle();
        return true;
    }
    for (const auto& def : annotationTools) {
        if (def.key != event->key()) continue;
        if (!event->isAutoRepeat()) m_tools.select(def.tool);
        return true;
    }
    return false;
}

} // namespace Capture
