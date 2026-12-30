#pragma once
#include <QTextEdit>

class ImageInput;

// 文本和原始图片分别保存，外部富文本、文件路径和缩略图不会混入原文。
class TranslationEdit final : public QTextEdit
{
    Q_OBJECT
public:
    explicit TranslationEdit(ImageInput* images, QWidget* parent);

    void setSection(bool section, bool stretch);

signals:
    void activated();

protected:
    void focusInEvent(QFocusEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    bool canInsertFromMimeData(const QMimeData* source) const override;
    void insertFromMimeData(const QMimeData* source) override;
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dragMoveEvent(QDragMoveEvent* event) override;
    void dropEvent(QDropEvent* event) override;

private:
    void fitSection();
    ImageInput* m_images;
    bool m_section = false;
    bool m_stretch = true;
};
