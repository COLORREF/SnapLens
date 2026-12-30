#include "translation_edit.h"
#include "ui/image_input.h"
#include <QDragEnterEvent>
#include <QMimeData>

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
}

bool TranslationEdit::canInsertFromMimeData(const QMimeData* source) const
{
    if (isReadOnly() || !source) return false;
    return imagePayload(source) ? ImageInput::accepts(source) : source->hasText();
}

void TranslationEdit::insertFromMimeData(const QMimeData* source)
{
    if (!canInsertFromMimeData(source)) return;
    if (imagePayload(source)) m_images->importImage(source);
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
    if (canInsertFromMimeData(event->mimeData()) && m_images->importImage(event->mimeData())) {
        event->setDropAction(Qt::CopyAction);
        event->accept();
    }
}
