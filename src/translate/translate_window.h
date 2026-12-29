#ifndef SNAPLENS_TRANSLATE_TRANSLATE_WINDOW_H
#define SNAPLENS_TRANSLATE_TRANSLATE_WINDOW_H

#include "ui/ela_widgets.h"

#include <QPixmap>
#include <QString>
#include <QPointer>

class QComboBox;
class QPushButton;
class QLabel;
class QPlainTextEdit;
class QSplitter;
class QStackedWidget;
class Settings;
class AiModelSelector;
class NotifyManager;
class TranslateService;
class CaptureOptions;
class ImageInput;

class ImageTranslationPage : public QWidget
{
    Q_OBJECT
public:
    ImageTranslationPage(Settings* settings, NotifyManager* notifyManager, CaptureOptions* options, QWidget* parent);
    ~ImageTranslationPage() override;
    bool isBusy() const { return m_translating; }
    ImageInput* input() const { return m_imageInput; }
    void refreshSettings();
    void prepareForQuit();
    void startTranslation();

signals:
    void settingsRequested(const QString& category);
    void configurationReady();

private slots:
    void onTranslated(const QString& text);
    void onOcrText(const QString& text);
    void onThinking(const QString& text);
    void onError(const QString& msg);
    void copyTranslated();
    void copyOcrText();

private:
    void clearResults();
    void launchService();
    void updateInput(const QString& model);
    void setBusy(bool busy);

    AiModelSelector* m_aiSelector = nullptr;
    Settings*       m_settings;
    bool            m_preferImage;
    QString         m_defaultLanguage;
    NotifyManager*  m_notifyManager;

    QComboBox*      m_input = nullptr;
    QLabel*         m_inputHint = nullptr;
    QString         m_imageRecipient;
    QComboBox*      m_langCombo = nullptr;
    QPushButton*    m_translateBtn = nullptr;
    QPushButton*    m_copyTransBtn = nullptr;
    QPushButton*    m_copyOcrBtn = nullptr;
    QLabel*         m_statusLabel = nullptr;
    ImageInput*     m_imageInput = nullptr;
    ElaPivot*       m_pivot = nullptr;
    QStackedWidget* m_stack = nullptr;
    QPlainTextEdit* m_transEdit = nullptr;
    QPlainTextEdit* m_ocrEdit = nullptr;
    QPlainTextEdit* m_thinkEdit = nullptr;
    ElaProgressRing* m_progressRing = nullptr;

    // 线程对象通过 finished → deleteLater 自动删除，QPointer 确保删除后
    // 成员自动置空，杜绝 closeEvent/startTranslation 访问悬空指针（use-after-free）。
    QPointer<TranslateService> m_service;
    bool m_translating = false;
    bool m_refreshPending = false;
    bool m_waitingForAi = false;
    QString m_ocrText;
};

// 保留全局截图工具栏的独立结果窗口，与主页共用同一翻译流程。
class TranslateWindow : public ElaWindow
{
    Q_OBJECT
public:
    explicit TranslateWindow(const QPixmap& pixmap, Settings* settings,
                             bool autoTranslate = true, NotifyManager* notifyManager = nullptr,
                             QWidget* parent = nullptr);
    bool isBusy() const { return m_page->isBusy(); }
    void refreshSettings() { m_page->refreshSettings(); }

signals:
    void closed();
    void settingsRequested(const QString& category);

protected:
    void closeEvent(QCloseEvent* event) override;

private:
    ImageTranslationPage* m_page;
};

#endif
