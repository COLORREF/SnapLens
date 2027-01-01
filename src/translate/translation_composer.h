#pragma once
#include "translator.h"
#include "ui/widgets/cards.h"

class Settings;
class CaptureOptions;
class ImageInput;
class TranslationEdit;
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
    QList<TranslationRequest::Part> parts() const;
    int imageCount() const { return m_pictures.size(); }
    bool sendsImage() const;
    bool hasImage() const { return !m_pictures.isEmpty(); }
    bool recognizing() const;
    bool canTranslate() const;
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
    class Picture;
    TranslationEdit* createEditor();
    void insertImage();
    void removeImage(Picture* picture);
    void moveImage(Picture* picture, int direction);
    void arrange();
    void updateOrder();
    void updateRoute();
    void queueRecognition(Picture* picture);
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

    // 每张图前后都有输入位置。第 i 张图始终位于文本 i 与 i+1 之间。
    QList<TranslationEdit*> m_texts;
    QList<Picture*> m_pictures;
    TranslationEdit* m_active = nullptr;
    bool m_allowed = true;
    bool m_preferImage;
    bool m_workerRunning = false;
    bool m_busy = false;
    bool m_bottom = false;
};
