#include "ai_request_options.h"
#include "providers.h"
#include "model_capabilities.h"
#include "../settings.h"
#include <QJsonDocument>
#include <QRegularExpression>
#include <utility>

TranslationChoices TranslationChoices::load(const Settings& settings, const QString& providerId)
{
    const auto* p = settings.ai.find(providerId.isEmpty() ? settings.ai.activeId : providerId);
    if (!p || !p->enabled) return {};
    const auto data = p->choices.value(p->endpoint()).toObject();
    return {p->id, p->recentModel(), data.value("models").toObject()};
}

bool TranslationChoices::save(Settings& settings, bool activate) const
{
    const auto previous = settings.ai;
    auto* p = settings.ai.find(providerId);
    if (!p || !p->enabled || p->endpoint().isEmpty() || model.isEmpty() || p->hidden.contains(model))
        return false;
    auto data = p->choices.value(p->endpoint()).toObject();
    data["models"] = models;
    // 已指定场景默认时，临时选择仅影响本次草稿，保留全局最近模型。
    if (activate) data["model"] = model;
    if ((!activate || settings.ai.activeId == providerId) && p->choices.value(p->endpoint()) == data) return true;
    p->choices[p->endpoint()] = data;
    if (activate) settings.ai.activeId = providerId;
    if (settings.save()) return true;
    settings.ai = previous;
    return false;
}

AiRequestOptions AiRequestOptions::fromSettings(const Settings& s, const QString& model)
{
    auto ref = s.ai.selected();
    if (!model.trimmed().isEmpty()) ref.model = model.trimmed();
    return forModel(s, ref);
}

AiRequestOptions AiRequestOptions::forModel(const Settings& s, const AiModelRef& ref)
{
    const auto* p = s.ai.find(ref.providerId);
    if (!p || !p->enabled || p->hidden.contains(ref.model)) return {};
    return forProvider(*p, ref.model, s.ai_stream_thinking);
}

AiRequestOptions AiRequestOptions::forProvider(const AiProvider& p, const QString& model, bool stream)
{
    const Settings profile(p.profiles.value(aiModelProfileKey(p.base, model)).toObject());
    AiRequestOptions o;
    o.providerId        = p.id;
    o.providerName      = p.name;
    o.provider          = p.type;
    o.apiKey            = p.key;
    o.apiBase           = p.base;
    o.model             = model;
    o.modelMetadata     = ModelCapabilities::cachedModel(p.metadata, p.base, model);
    o.timeout           = p.timeout;
    o.responseIdleTimeout = p.idleTimeout;
    o.temperature       = profile.ai_temperature;
    o.maxTokens         = profile.ai_max_tokens;
    o.topP              = profile.ai_top_p;
    o.frequencyPenalty  = profile.ai_frequency_penalty;
    o.presencePenalty   = profile.ai_presence_penalty;
    o.enabledParameters = profile.ai_enabled_parameters;
    o.extraBody = profile.ai_extra_body;
    o.thinkingFormat = profile.ai_thinking_format;
    o.maxTokensField = profile.ai_max_tokens_field;
    o.seed              = profile.ai_seed;
    o.doSample          = profile.ai_do_sample;
    const auto choice = p.choices.value(p.endpoint()).toObject().value("models").toObject().value(model).toObject();
    o.overrideThinking = choice.contains("thinking");
    o.overrideEffort = choice.contains("effort");
    o.thinking = choice.value("thinking").toString(profile.ai_thinking);
    o.reasoningEffort = choice.value("effort").toString(profile.ai_reasoning_effort);
    const auto caps = ModelCapabilities::suggestions(o.modelMetadata, o.apiBase, o.model);
    if (caps.reasoning == false) {
        o.thinking = o.reasoningEffort = "auto";
        o.overrideThinking = o.overrideEffort = true;
    } else if (o.thinking != "auto" && !caps.thinkingChoices(o.provider, o.thinkingFormat).contains(o.thinking)) {
        o.thinking = "auto";
    }
    o.stop              = AiRequestOptions::parseStop(profile.ai_stop);
    o.streamUsage       = profile.ai_stream_usage;
    o.streamThinking    = stream;
    return o;
}

bool AiRequestOptions::isConfigured() const
{
    return !model.trimmed().isEmpty() && !providerEndpoint(apiBase, "chat/completions").isEmpty()
        && (!providerNeedsApiKey(provider) || !apiKey.trimmed().isEmpty());
}

QStringList AiRequestOptions::parseStop(const QString& raw)
{
    QStringList result;
    const QStringList lines = raw.split(QRegularExpression(QStringLiteral("[\\r\\n]+")), Qt::SkipEmptyParts);
    for (const QString& line : lines) {
        const QString value = line.trimmed();
        if (!value.isEmpty()) result.append(value);
    }
    return result;
}

QString AiRequestOptions::joinStop(const QStringList& stop)
{
    return stop.join(QLatin1Char('\n'));
}

ApiClient::ChatParams AiRequestOptions::toChatParams(const QJsonArray& messages, std::atomic<int>* cancelFlag) const
{
    ApiClient::ChatParams params;
    params.apiKey        = apiKey;
    params.apiBase       = apiBase;
    params.model         = model;
    params.provider      = provider;
    params.messages      = messages;
    params.timeoutSecs       = timeout;
    params.responseIdleTimeoutSecs = responseIdleTimeout;
    params.temperature       = temperature;
    params.maxTokens     = maxTokens;
    params.topP          = topP;
    params.frequencyPenalty  = frequencyPenalty;
    params.presencePenalty   = presencePenalty;
    params.enabledParameters = enabledParameters;
    params.extraBody = extraBody;
    // 翻译页明确选过的字段优先，保留其他扩展参数和待校验的无效 JSON。
    if ((overrideThinking || overrideEffort) && !extraBody.isEmpty()) {
        const auto doc = QJsonDocument::fromJson(extraBody.toUtf8());
        if (doc.isObject()) {
            auto extra = doc.object();
            if (overrideThinking) {
                extra.remove("thinking");
                extra.remove("enable_thinking");
            }
            if (overrideEffort) extra.remove("reasoning_effort");
            params.extraBody = QString::fromUtf8(QJsonDocument(extra).toJson(QJsonDocument::Compact));
        }
    }
    params.thinkingFormat = thinkingFormat;
    params.maxTokensField = maxTokensField;
    params.seed          = seed;
    params.doSample      = doSample;
    params.thinking      = thinking;
    params.reasoningEffort   = reasoningEffort;
    params.modelMetadata = modelMetadata;
    params.stop          = stop;
    params.streamUsage       = streamUsage;
    params.cancelFlag    = cancelFlag;

    return params;
}

int AiRequestOptions::execute(const QJsonArray& messages, std::atomic<int>* cancelFlag,
                              ApiClient::StreamChunkCallback callback) const
{
    if (cancelFlag && cancelFlag->load(std::memory_order_relaxed)) {
        if (callback) callback({}, {}, true, -3, QStringLiteral("用户取消"));
        return -3;
    }
    ApiClient client;
    const auto params = toChatParams(messages, cancelFlag);
    if (streamThinking) return client.chatCreateStream(params, std::move(callback));
    const auto result = client.chatCreate(params);
    if (callback) callback(result.content, result.thinking, true, result.errorCode, result.errorMsg);
    return result.errorCode;
}
