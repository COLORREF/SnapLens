#pragma once
#include <QTextEdit>

class ImageInput;

// 文本和原始图片分别保存，外部富文本、文件路径和缩略图不会混入原文。
class TranslationEdit final : public QTextEdit
{
public:
    explicit TranslationEdit(ImageInput* images, QWidget* parent);

protected:
    bool canInsertFromMimeData(const QMimeData* source) const override;
    void insertFromMimeData(const QMimeData* source) override;
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dragMoveEvent(QDragMoveEvent* event) override;
    void dropEvent(QDropEvent* event) override;

private:
    ImageInput* m_images;
};
