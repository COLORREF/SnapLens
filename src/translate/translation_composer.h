#pragma once
#include "ui/widgets/cards.h"

class Settings;
class CaptureOptions;
class ImageInput;
class TranslationEdit;
class QToolButton;

// 一份草稿中手输原文、图片、可校订的 OCR 原文分别保存，切换发送方式不改写草稿。
class TranslationComposer : public SnapUi::Card
{
    Q_OBJECT
public:
    TranslationComposer(Settings* settings, CaptureOptions* options, QWidget* parent);

    ImageInput* input() const { return m_images; }
    QHBoxLayout* footer() const { return m_footer; }
    QString text() const;
    QString ocrText() const;
    bool sendsImage() const;
    bool hasImage() const;
    bool recognizing() const { return m_recognizing; }
    bool canTranslate() const;
    void setBusy(bool busy);
    void setBottomLayout(bool bottom);
    void setImageAllowed(bool allowed);
    void setRecipient(const QString& destination, bool unknown);
    void setPromptEdited(bool edited);
    void refreshSettings();
    void clear();

signals:
    void draftChanged();
    void recognitionFinished(bool success);
    void editPromptRequested();
    void clearRequested();
    void ocrSettingsRequested();

protected:
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dropEvent(QDropEvent* event) override;

private:
    void replaceImage();
    void updateRoute();
    void recognize();
    void cancelRecognition();

    Settings* m_settings;
    ImageInput* m_images;
    TranslationEdit* m_text;
    TranslationEdit* m_ocr;
    QComboBox* m_route;
    QToolButton* m_thumbnail;
    QWidget* m_attachment;
    QWidget* m_imageRow;
    QWidget* m_ocrPanel;
    QWidget* m_add;
    QPushButton* m_prompt;
    QLabel* m_dimensions;
    QLabel* m_hint;
    QToolButton* m_retry;
    QToolButton* m_remove;
    QToolButton* m_copy;
    QBoxLayout* m_attachmentLayout;
    QHBoxLayout* m_footer;
    bool m_allowed = true;
    bool m_preferImage;
    bool m_recognizing = false;
    bool m_workerRunning = false;
    bool m_missingPacks = false;
    quint64 m_revision = 0;
};
