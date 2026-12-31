#include "text_input.h"
#include <QAbstractTextDocumentLayout>
#include <QApplication>
#include <QInputMethod>
#include <QInputMethodEvent>
#include <QPainter>
#include <QTextBlock>
#include <QTimer>

namespace Capture {

TextInput::TextInput(QWidget* parent, const Mark& mark, qreal scale)
    : QTextEdit(parent), m_scale(scale)
{
    setObjectName("captureText");
    setAccessibleName("截图文字");
    setAcceptRichText(false);
    setTabChangesFocus(false);
    setAttribute(Qt::WA_TransparentForMouseEvents);
    setFrameShape(QFrame::NoFrame);
    setAutoFillBackground(false);
    viewport()->setAutoFillBackground(false);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setLineWrapMode(QTextEdit::FixedPixelWidth);
    setWordWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
    document()->setDocumentMargin(0);
    setPlainText(mark.text);
    moveCursor(QTextCursor::End);
    sync(mark);
    connect(this, &QTextEdit::textChanged, this, [this] {
        if (!m_composing) emit draftChanged(toPlainText());
    });
    connect(this, &QTextEdit::cursorPositionChanged, this, &TextInput::refreshCursor);
    connect(this, &QTextEdit::selectionChanged, this, &TextInput::refreshCursor);
    if (const int interval = QApplication::cursorFlashTime(); interval > 0) {
        auto* timer = new QTimer(this);
        connect(timer, &QTimer::timeout, this, [this] {
            if (isVisible() && hasFocus() && !textCursor().hasSelection() && !m_preeditLength) {
                m_blink = !m_blink;
                parentWidget()->update(geometry());
            }
        });
        timer->start(interval / 2);
    }
}

void TextInput::sync(const Mark& mark)
{
    const QSignalBlocker block(this);
    m_frame = std::make_unique<TextFrame>(mark, m_scale);
    const auto& layout = m_frame->document();
    if (document()->defaultFont() != layout.defaultFont()) document()->setDefaultFont(layout.defaultFont());
    if (lineWrapColumnOrWidth() != qRound(layout.textWidth())) setLineWrapColumnOrWidth(qRound(layout.textWidth()));
    const QRectF box(m_frame->bounds());
    setGeometry(QRectF(box.topLeft() / m_scale, box.size() / m_scale).toAlignedRect());
    refreshCursor();
}

void TextInput::refreshCursor()
{
    m_blink = true;
    parentWidget()->update(geometry());
    if (hasFocus()) QGuiApplication::inputMethod()->update(Qt::ImCursorRectangle);
}

void TextInput::placeCursor(QPoint point, bool extend, bool word)
{
    if (m_preeditLength) QGuiApplication::inputMethod()->commit();
    setFocus();
    const auto local = m_frame->documentTransform().inverted().map(QPointF(point));
    const int pos = m_frame->document().documentLayout()->hitTest(local, Qt::FuzzyHit);
    auto cursor = textCursor();
    cursor.setPosition(qBound(0, pos, document()->characterCount() - 1),
                       extend ? QTextCursor::KeepAnchor : QTextCursor::MoveAnchor);
    if (word) cursor.select(QTextCursor::WordUnderCursor);
    setTextCursor(cursor);
    refreshCursor();
}

QRectF TextInput::caret() const
{
    const auto& doc = m_frame->document();
    const int pos = qBound(0, textCursor().position() + m_preeditCursor, doc.characterCount() - 1);
    const auto block = doc.findBlock(pos);
    const int offset = pos - block.position();
    const auto line = block.layout()->lineForTextPosition(offset);
    if (!line.isValid()) return {};
    return QRectF(block.layout()->position() + QPointF(line.cursorToX(offset), line.y()),
                  QSizeF(qMax(1., m_scale), line.height()));
}

QVariant TextInput::inputMethodQuery(Qt::InputMethodQuery query) const
{
    if (query == Qt::ImCursorRectangle && m_frame) {
        const auto area = m_frame->documentTransform().mapRect(caret());
        return QRectF(area.topLeft() / m_scale - pos(), area.size() / m_scale).toAlignedRect();
    }
    return QTextEdit::inputMethodQuery(query);
}

QVariant TextInput::inputMethodQuery(Qt::InputMethodQuery query, QVariant argument) const
{
    // Qt 输入法既可发查询事件，也可通过元对象直接调用双参数重载。
    if (query == Qt::ImCursorRectangle) return inputMethodQuery(query);
    return QTextEdit::inputMethodQuery(query, argument);
}

void TextInput::inputMethodEvent(QInputMethodEvent* event)
{
    // Qt 的预编辑串尚未写入正文。只把它加入临时画面，提交后由真实文本替换。
    m_composing = true;
    QTextEdit::inputMethodEvent(event);
    m_composing = false;
    auto draft = toPlainText();
    m_preeditLength = event->preeditString().size();
    m_preeditCursor = m_preeditLength;
    for (const auto& attr : event->attributes())
        if (attr.type == QInputMethodEvent::Cursor) m_preeditCursor = attr.start;
    draft.insert(textCursor().position(), event->preeditString());
    emit draftChanged(draft);
}

void TextInput::drawGuides(QPainter& p) const
{
    p.save();
    p.scale(1. / m_scale, 1. / m_scale);
    p.setTransform(m_frame->documentTransform(), true);
    const auto cursor = textCursor();
    const int start = cursor.selectionStart();
    const int end = cursor.selectionEnd() + m_preeditLength;
    for (auto block = m_frame->document().findBlock(start); block.isValid() && block.position() < end; block = block.next()) {
        const auto* layout = block.layout();
        for (int i = 0; i < layout->lineCount(); ++i) {
            const auto line = layout->lineAt(i);
            const int a = qMax(start - block.position(), line.textStart());
            const int b = qMin(end - block.position(), line.textStart() + line.textLength());
            if (a >= b) continue;
            QRectF area(QPointF(line.cursorToX(a), line.y()), QPointF(line.cursorToX(b), line.y() + line.height()));
            area = area.normalized().translated(layout->position());
            if (m_preeditLength) area.setTop(area.bottom() - m_scale);
            p.fillRect(area, QColor(22, 127, 246, m_preeditLength ? 255 : 85));
        }
    }
    if (m_blink && !cursor.hasSelection()) {
        const auto bar = caret();
        p.fillRect(bar.adjusted(-.6, 0, .6, 0), QColor(255, 255, 255, 200));
        p.fillRect(bar, QColor(25, 25, 25));
    }
    p.restore();
}

} // namespace Capture
