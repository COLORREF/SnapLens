#include "translator.h"
#include "model_capabilities.h"
#include "settings.h"
#include <QBuffer>
#include <QCoreApplication>

QString TranslationRequest::defaultPrompt(const Settings& settings, Mode mode)
{
    if (mode == Mode::Text)
        return settings.text_translation_prompt.trimmed().isEmpty() ? DEFAULT_TEXT_TRANSLATION_PROMPT
                                                                    : settings.text_translation_prompt;
    const auto& custom = settings.ai_translation_prompt;
    if (!custom.trimmed().isEmpty() && custom != DEFAULT_TRANSLATION_PROMPT) return custom;
    const QString input = mode == Mode::Ocr
        ? "原文已合并为纯文字，其中可能有 OCR 识别错误。仅纠正依据上下文可以确定的错误。"
        : "逐张按版面阅读顺序提取图片中的文字，在每张图片所在位置翻译，衔接前后文字。";
    return DEFAULT_TRANSLATION_PROMPT + "\n" + input;
}

QString TranslationRequest::plainSource() const
{
    QStringList paragraphs;
    for (const auto& part : parts)
        if (!part.text.isEmpty()) paragraphs << part.text;
    return paragraphs.join("\n\n");
}

QJsonArray TranslationRequest::messages(const AiRequestOptions& ai, QString& error) const
{
    error.clear();
    if (language.trimmed().isEmpty() || promptTemplate.trimmed().isEmpty()) {
        error = "请填写目标语言和翻译提示词";
        return {};
    }
    const QString source = mode == Mode::Image ? QString() : plainSource();
    if (parts.isEmpty() || (mode != Mode::Image && source.trimmed().isEmpty())) {
        error = "翻译内容为空";
        return {};
    }
    auto prompt = promptTemplate;
    prompt.replace("{target_lang}", language);
    if (!prompt.contains("{scenario}") && !scenario.isEmpty() && scenario != "通用场景")
        prompt += "\n翻译领域：" + scenario;
    prompt.replace("{scenario}", scenario);
    if (!instructions.trimmed().isEmpty()) prompt.prepend("补充要求：" + instructions.trimmed() + "\n\n");
    if (mode == Mode::Text) {
        if (prompt.contains("{source_text}")) prompt.replace("{source_text}", source);
        else prompt += "\n\n原文：\n" + source;
        return {QJsonObject{{"role", "user"}, {"content", prompt}}};
    }

    // 提示词独立于原文。原图直接出现在对应位置，不在文字里插入占位符。
    QJsonValue content;
    if (mode == Mode::Ocr) {
        content = source;
    } else {
        const auto caps = ModelCapabilities::suggestions(ai.modelMetadata, ai.apiBase, ai.model);
        if (caps.imageInput == false) {
            error = "当前模型不支持图片输入，请切换模型或使用本地 OCR";
            return {};
        }
        QJsonArray blocks;
        QStringList order;
        int count = 0;
        for (const auto& part : parts) {
            if (part.image.isNull()) {
                if (!part.text.isEmpty()) {
                    blocks.append(QJsonObject{{"type", "text"}, {"text", part.text}});
                    order << "文字";
                }
                continue;
            }
            QBuffer png;
            if (!png.open(QIODevice::WriteOnly) || !part.image.save(&png, "PNG")) {
                error = QString("无法编码第 %1 张图片").arg(count + 1);
                return {};
            }
            const QString url = "data:image/png;base64," + QString::fromLatin1(png.data().toBase64());
            blocks.append(QJsonObject{{"type", "image_url"}, {"image_url", QJsonObject{{"url", url}}}});
            order << QString("图片 %1").arg(++count);
        }
        if (!count) {
            error = "未找到待发送的图片";
            return {};
        }
        if (order.size() > 1)
            prompt += "\n本次原文的阅读顺序（无需输出编号）：" + order.join(" → ");
        content = blocks;
    }
    return {QJsonObject{{"role", "system"}, {"content", prompt}},
            QJsonObject{{"role", "user"}, {"content", content}}};
}

TranslationService::TranslationService(const TranslationRequest& request, const AiRequestOptions& ai)
    : m_request(request), m_ai(ai)
{
    connect(qApp, &QCoreApplication::aboutToQuit, this, [this] {
        requestCancel();
        wait();
    });
}

void TranslationService::run()
{
    if (m_cancelFlag.load()) return;
    if (!m_ai.isConfigured()) {
        emit error("请检查接口地址、模型和 API Key");
        return;
    }
    QString problem;
    const auto request = m_request.messages(m_ai, problem);
    if (m_cancelFlag.load()) return;
    if (!problem.isEmpty()) {
        emit error(problem);
        return;
    }
    // 客户端给出累计内容，跨线程只排队新增片段，结束时另发完整译文。
    qsizetype contentSize = 0, thinkingSize = 0;
    m_ai.execute(request, &m_cancelFlag,
        [&](const QString& content, const QString& reasoning, bool final, int code, const QString& message) {
            if (m_cancelFlag.load()) return;
            if (code != 0) {
                emit error(message);
                return;
            }
            if (reasoning.size() > thinkingSize) {
                emit thinkingDelta(reasoning.mid(thinkingSize));
                thinkingSize = reasoning.size();
            }
            if (final) emit translated(content);
            else if (content.size() > contentSize) {
                emit translationDelta(content.mid(contentSize));
                contentSize = content.size();
            }
        });
}
