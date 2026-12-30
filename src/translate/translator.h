#pragma once
#include "ai_request_options.h"
#include <QImage>
#include <QThread>

class Settings;

// OCR 模式只保存已核对的文字，只有用户选择直传才把像素交给网络任务。
struct TranslationRequest {
    enum class Mode { Text, Ocr, Image };
    Mode mode = Mode::Text;
    // 每段只包含文字或原图，按用户编辑顺序排列。
    struct Part {
        QString text;
        QImage image;
    };
    QList<Part> parts;
    QString language;
    QString scenario;
    QString instructions;
    QString promptTemplate;

    QString plainSource() const;
    static QString defaultPrompt(const Settings& settings, Mode mode);
    QJsonArray messages(const AiRequestOptions& ai, QString& error) const;
};

class TranslationService final : public QThread
{
    Q_OBJECT
public:
    TranslationService(const TranslationRequest& request, const AiRequestOptions& ai);
    void requestCancel() { m_cancelFlag.store(1); }

signals:
    void translationDelta(const QString& text);
    void translated(const QString& text);
    void thinkingDelta(const QString& text);
    void error(const QString& message);

private:
    void run() override;
    const TranslationRequest m_request;
    const AiRequestOptions m_ai;
    std::atomic<int> m_cancelFlag{0};
};
