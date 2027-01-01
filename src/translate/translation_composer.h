#pragma once
#include "translation_draft.h"
#include "ui/widgets/cards.h"

class Settings;
class CaptureOptions;
class ImageInput;
class TranslationEdit;
class TranslationImageCard;
class QScrollArea;
class QTextBrowser;
class QCheckBox;

class TranslationComposer : public SnapUi::Card
{
    Q_OBJECT
public:
    TranslationComposer(Settings* settings, CaptureOptions* options, QWidget* parent);

    ImageInput* input() const { return m_images; }
    QHBoxLayout* footer() const { return m_footer; }
    QList<TranslationPart> parts() const { return m_draft.parts(sendsImage()); }
    int imageCount() const { return m_draft.imageCount(); }
    bool sendsImage() const;
    bool hasImage() const { return imageCount() != 0; }
    bool recognizing() const { return m_draft.nextPending() >= 0; }
    bool canTranslate() const { return m_draft.canTranslate(sendsImage()); }
    void setBusy(bool busy);
    void setBottomLayout(bool bottom);
    void setImageAllowed(bool allowed);
    void setRecipient(const QString& destination, bool unknown);
    void setPromptEdited(bool edited);
    void refreshSettings();
    void retryMissingLanguagePacks();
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
    TranslationImageCard* createCard();
    TranslationEdit* createEditor();
    void insertImage();
    void removeImage(TranslationImageCard* picture);
    void moveImage(TranslationImageCard* picture, int direction);
    void arrange();
    void updateOrder();
    void updateRoute();
    void queueRecognition(int i);
    void updateControls(int i);
    void runNext();
    void setPreview(bool enabled);
    void focusEditor(TranslationEdit* edit);

    Settings* m_settings;
    ImageInput* m_images;
    QComboBox* m_route;
    QWidget* m_imageBar;
    QLabel* m_order = nullptr;
    QWidget* m_add = nullptr;
    QPushButton* m_prompt;
    QLabel* m_hint;
    QHBoxLayout* m_titleRow;
    QHBoxLayout* m_footer;
    QCheckBox* m_markdown;
    QTextBrowser* m_preview;
    QScrollArea* m_scroll;
    QVBoxLayout* m_body;

    TranslationDraft m_draft;
    QList<TranslationEdit*> m_texts;
    QList<TranslationImageCard*> m_pictures;
    TranslationEdit* m_active = nullptr;
    bool m_allowed = true;
    bool m_preferImage;
    bool m_workerRunning = false;
    bool m_busy = false;
    bool m_bottom = false;
};
