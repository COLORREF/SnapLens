#pragma once
#include "ai_request_options.h"
#include <QImage>
#include <QThread>

class Settings;

// 两种翻译任务只负责生成消息。请求、取消与进度通知共用一套生命周期。
class TranslationService : public QThread
{
    Q_OBJECT
public:
    explicit TranslationService(const AiRequestOptions& ai, QObject* parent = nullptr);
    void requestCancel() { m_cancelFlag.store(1); }

signals:
    void progress(const QString& text);
    void translated(const QString& text);
    void thinking(const QString& text);
    void error(const QString& message);

protected:
    void run() final;
    virtual QJsonArray messages() = 0;
    const AiRequestOptions m_ai;

private:
    std::atomic<int> m_cancelFlag{0};
};

enum class ScreenshotInput { OcrText, Image };

class TranslateService final : public TranslationService
{
    Q_OBJECT
public:
    TranslateService(const QImage& image, const QString& targetLang, const Settings& settings,
                     const AiRequestOptions& ai, ScreenshotInput input);

signals:
    void ocrText(const QString& text);

private:
    QJsonArray messages() override;
    QImage m_image;
    QString m_prompt;
    QString m_tessdataDir;
    QString m_ocrLangs;
    ScreenshotInput m_input;
};

class TextTranslateService final : public TranslationService
{
    Q_OBJECT
public:
    TextTranslateService(const QString& sourceText, const QString& targetLang,
                         const QString& scenario, const QString& promptTemplate,
                         const QString& fullPrompt, const AiRequestOptions& ai,
                         QObject* parent = nullptr);
private:
    QJsonArray messages() override;
    QString m_prompt;
};
