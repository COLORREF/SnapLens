#pragma once
#include "translator.h"
#include <QPointer>
#include <QWidget>
#include <array>

class AiModelSelector;
class CaptureOptions;
class ImageInput;
class NotifyManager;
struct SettingsChanges;
class TranslationComposer;
class QComboBox;
class QVBoxLayout;
class QSplitter;
class QPushButton;
class QCheckBox;
class QLabel;
class QTextEdit;
class QPlainTextEdit;

// 工具箱和截图工具栏共用这一工作区。每个实例只管理自己的草稿和当前请求。
class TranslationPage final : public QWidget
{
    Q_OBJECT
public:
    TranslationPage(Settings* settings, NotifyManager* notify, CaptureOptions* options, QWidget* parent);
    ~TranslationPage() override;

    ImageInput* input() const;
    bool isBusy() const;
    void setCapture(const QPixmap& image, bool autoTranslate);
    void prepareForQuit();
    void onSettingsSaved(const SettingsChanges& changes);
    void refreshSettings();

signals:
    void settingsRequested(const QString& category);
    void configurationReady();

private slots:
    void onTranslate();
    void clearWorkspace();

private:
    using Mode = TranslationRequest::Mode;
    Mode mode() const;
    void buildHeader(QVBoxLayout* layout);
    void buildResult();
    void editPrompt();
    void applyLayout(bool horizontal, double ratio);
    void saveLayout();
    void updateModel(const AiModelRef& ref);
    void updateControls();
    void clearResults();
    void renderResult();
    void setBusy(bool busy);
    void stop();
    void start(const AiRequestOptions& ai);

    Settings* m_settings;
    NotifyManager* m_notify;
    TranslationComposer* m_composer;
    AiModelSelector* m_selector;
    QComboBox* m_scenario;
    QComboBox* m_language;
    QSplitter* m_splitter;
    QWidget* m_result;
    QPushButton* m_layout;
    QPushButton* m_send;
    QPushButton* m_copy;
    QPushButton* m_fold;
    QCheckBox* m_markdown;
    QTextEdit* m_target;
    QPlainTextEdit* m_think;
    QLabel* m_status;
    QPointer<TranslationService> m_service;
    QString m_recipient;
    QString m_destination;
    QString m_defaultLanguage;
    QString m_instructions;
    std::array<QString, 3> m_templates;
    QString m_translation;
    bool m_unknown = true;
    bool m_waitingForAi = false;
    bool m_refreshPending = false;
    bool m_autoPending = false;
    bool m_standalone;
};
