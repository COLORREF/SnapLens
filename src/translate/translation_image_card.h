#pragma once
#include "ui/widgets/cards.h"

class ImageInput;
class TranslationEdit;

class TranslationImageCard final : public SnapUi::Card
{
    Q_OBJECT
public:
    TranslationImageCard(const QPixmap& source, ImageInput* images, QWidget* parent);
    const QPixmap& image() const { return m_image; }
    QWidget* focusEditor() const;
    void setLabel(const QString& label);
    void setBottomLayout(bool bottom);
    void setMoveEnabled(bool up, bool down);
    void setOcrVisible(bool visible);
    void updateControls(bool busy, bool pending);
    void showQueued(bool ready);
    void showRecognizing();
    void showResult(const QString& text, const QString& error);

signals:
    void activated();
    void moveRequested(int direction);
    void removeRequested();
    void retryRequested();
    void ocrEdited(const QString& text);

private:
    const QPixmap m_image;
    QBoxLayout* m_layout;
    QLabel* m_number;
    QToolButton* m_up = nullptr;
    QToolButton* m_down = nullptr;
    QToolButton* m_remove = nullptr;
    QToolButton* m_retry;
    QToolButton* m_copy;
    QWidget* m_panel;
    TranslationEdit* m_ocr;
};
