#include "overlay.h"
#include "toolbar.h"
#include "edit_bar.h"
#include "rendering/annotations.h"

#include <QKeyEvent>
#include <QLayout>
#include <QMouseEvent>
#include <QPlainTextEdit>
#include <QTextDocument>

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
        if (tools->tool() != Tool::Select || !tools->expanded() || !mark || !mark->segment())
            m_editor.deselect();
        syncEditor();
    });
    connect(tools, &Capture::EditBar::sizePreview, this, [this, tools](int size) {
        m_editor.previewSize(size, tools->tool());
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
    if (!m_toolbar || m_state != Selected || m_text) return;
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
        if (m_editor.adjustingSegment()) updateEditCursor();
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
    m_replaceText = replace;
    m_textPoint = point;
    m_textStyle = replace ? m_editor.selected()->style : m_toolbar->editBar()->style();
    const Capture::Mark sample{Tool::Text, m_textStyle};
    m_toolbar->hide();
    auto* edit = new QPlainTextEdit(this);
    m_text = edit;
    edit->setObjectName("captureText");
    edit->setFont(sample.font(1));
    edit->setLineWrapMode(QPlainTextEdit::NoWrap);
    edit->setPlaceholderText("输入文字");
    edit->setToolTip("Enter 完成 · Shift+Enter 换行 · Esc 取消截图");
    edit->setTabChangesFocus(false);
    auto pal = edit->palette();
    pal.setColor(QPalette::Base, qGray(m_textStyle.color.rgb()) < 75 ? QColor(250, 250, 250) : QColor(34, 34, 34));
    pal.setColor(QPalette::Text, m_textStyle.color);
    edit->setPalette(pal);
    if (replace) {
        edit->setPlainText(m_editor.selected()->text);
        edit->moveCursor(QTextCursor::End);
    }
    const auto origin = (QPointF(point) / dpr()).toPoint() - QPoint(5, 5);
    auto resize = [this, edit, origin] {
        const auto text = edit->toPlainText();
        const auto fm = edit->fontMetrics();
        int longest = 180;
        for (const auto& line : text.split('\n')) longest = qMax(longest, fm.horizontalAdvance(line) + 32);
        const int w = qMin(longest, width());
        const int h = qMin(height(), qMin(8, edit->blockCount()) * fm.lineSpacing() + 24);
        edit->setGeometry(qBound(0, origin.x(), width() - w), qBound(0, origin.y(), height() - h), w, h);
    };
    connect(edit, &QPlainTextEdit::textChanged, edit, resize);
    resize();
    edit->installEventFilter(this);
    if (keyboardGrabber() == this) releaseKeyboard();
    edit->show();
    edit->setFocus();
}

void SnipOverlay::finishText(bool commit)
{
    if (!m_text) return;
    auto* edit = m_text;
    m_text = nullptr;
    if (commit) m_editor.setText(m_textPoint, edit->toPlainText(), m_textStyle, m_replaceText);
    edit->hide();
    edit->deleteLater();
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
        if ((key->key() == Qt::Key_Return || key->key() == Qt::Key_Enter)
            && !key->modifiers().testFlag(Qt::ShiftModifier)) {
            finishText(true);
            return true;
        }
    }
    return QWidget::eventFilter(watched, event);
}
