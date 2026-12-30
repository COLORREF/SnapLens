#include "translation_edit.h"
#include "ui/image_input.h"
#include <QAbstractTextDocumentLayout>
#include <QClipboard>
#include <QDragEnterEvent>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QMimeData>
#include <QScrollBar>

namespace {
bool imagePayload(const QMimeData* data)
{
    if (data->hasImage()) return true;
    for (const auto& url : data->urls())
        if (url.isLocalFile()) return true;
    return false;
}
}

TranslationEdit::TranslationEdit(ImageInput* images, QWidget* parent)
    : QTextEdit(parent), m_images(images)
{
    setAcceptRichText(false);
    setTabChangesFocus(true);
    setFrameShape(QFrame::NoFrame);
    setMinimumSize(44, 40);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    viewport()->setAutoFillBackground(false);
    document()->setDocumentMargin(4);
    auto f = font();
    f.setPixelSize(15);
    setFont(f);
    connect(document()->documentLayout(), &QAbstractTextDocumentLayout::documentSizeChanged,
            this, &TranslationEdit::fitSection);
}

void TranslationEdit::setSection(bool section, bool stretch)
{
    m_section = section;
    m_stretch = stretch;
    fitSection();
}

void TranslationEdit::fitSection()
{
    const int h = m_section ? qBound(32, qCeil(document()->size().height()) + 4, 280) : 40;
    setMinimumHeight(h);
    setMaximumHeight(m_stretch ? QWIDGETSIZE_MAX : h);
}

void TranslationEdit::focusInEvent(QFocusEvent* event)
{
    QTextEdit::focusInEvent(event);
    emit activated();
}

void TranslationEdit::keyPressEvent(QKeyEvent* event)
{
    // 插图会同步将焦点移到下一段。避免 QTextEdit 在按键处理结束时重新点亮旧段光标。
    if (!isReadOnly() && event->matches(QKeySequence::Paste)) {
        const auto* mime = QGuiApplication::clipboard()->mimeData();
        if (mime && imagePayload(mime)) {
            insertFromMimeData(mime);
            event->accept();
            return;
        }
    }
    QTextEdit::keyPressEvent(event);
}

void TranslationEdit::wheelEvent(QWheelEvent* event)
{
    auto* bar = verticalScrollBar();
    const int dy = event->angleDelta().y();
    if (m_section && ((dy > 0 && bar->value() == bar->minimum()) ||
                      (dy < 0 && bar->value() == bar->maximum()))) {
        event->ignore();
        return;
    }
    QTextEdit::wheelEvent(event);
}

bool TranslationEdit::canInsertFromMimeData(const QMimeData* source) const
{
    if (isReadOnly() || !source) return false;
    return imagePayload(source) ? m_images->accepts(source) : source->hasText();
}

void TranslationEdit::insertFromMimeData(const QMimeData* source)
{
    if (!canInsertFromMimeData(source)) return;
    if (imagePayload(source)) {
        emit activated();
        m_images->importImage(source);
    }
    else insertPlainText(source->text());
}

void TranslationEdit::dragEnterEvent(QDragEnterEvent* event)
{
    if (!imagePayload(event->mimeData())) return QTextEdit::dragEnterEvent(event);
    if (canInsertFromMimeData(event->mimeData())) {
        event->setDropAction(Qt::CopyAction);
        event->accept();
    }
}

void TranslationEdit::dragMoveEvent(QDragMoveEvent* event)
{
    if (!imagePayload(event->mimeData())) return QTextEdit::dragMoveEvent(event);
    if (canInsertFromMimeData(event->mimeData())) {
        event->setDropAction(Qt::CopyAction);
        event->accept();
    }
}

void TranslationEdit::dropEvent(QDropEvent* event)
{
    if (!imagePayload(event->mimeData())) return QTextEdit::dropEvent(event);
    if (!canInsertFromMimeData(event->mimeData())) return;
    setTextCursor(cursorForPosition(event->position().toPoint()));
    emit activated();
    if (m_images->importImage(event->mimeData())) {
        event->setDropAction(Qt::CopyAction);
        event->accept();
    }
}
