#include "ai_client.h"
#include "providers.h"
#include "model_capabilities.h"
#include "reply_waiter.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QTimer>
#include <QUrl>

namespace {
QString validateChat(const ApiClient::ChatParams& params)
{
    if (params.apiBase.trimmed().isEmpty())
        return QStringLiteral("API 地址未配置，请在设置中检查服务商与 API Base");
    if (params.model.trimmed().isEmpty())
        return QStringLiteral("未选择模型，请在设置中配置翻译/AI 模型");
    bool hasContent = false;
    for (const auto& message : params.messages) {
        const auto content = message.toObject().value("content");
        if (!content.toString().trimmed().isEmpty()) hasContent = true;
        for (const auto& block : content.toArray()) {
            const auto part = block.toObject();
            if (part.value("type") == "text" && !part.value("text").toString().trimmed().isEmpty())
                hasContent = true;
            if (part.value("type") == "image_url"
                && !part.value("image_url").toObject().value("url").toString().trimmed().isEmpty()) {
                if (ModelCapabilities::fromMetadata(params.modelMetadata).imageInput == false)
                    return "当前模型不支持图片输入";
                hasContent = true;
            }
        }
    }
    if (!hasContent) return QStringLiteral("消息内容为空，无法发送 API 请求");
    if (providerEndpoint(params.apiBase, "chat/completions").isEmpty())
        return QStringLiteral("API 地址无效，请填写 http:// 或 https:// 开头的接口根地址");
    return {};
}
} // namespace

ApiClient::ApiClient(QObject* parent)
    : QObject(parent)
    , m_nam(new QNetworkAccessManager(this))
{
}

ApiClient::~ApiClient() = default;

QJsonObject ApiClient::buildRequestBody(const ChatParams& params, bool stream, QString* error)
{
    if (error) error->clear();
    auto fail = [error](const QString& message) {
        if (error) *error = message;
        return QJsonObject{};
    };
    const auto enabled = params.enabledParameters.split(',', Qt::SkipEmptyParts);
    const auto cfg = getProviderConfig(params.provider);
    const auto capabilities = ModelCapabilities::fromMetadata(params.modelMetadata);
    QJsonObject body{{"model", params.model}, {"messages", params.messages}, {"stream", stream}};
    if (enabled.contains("max_tokens")) {
        const QString field = params.maxTokensField == "auto" || params.maxTokensField.isEmpty()
            ? (capabilities.outputField.isEmpty() ? cfg.maxTokensField : capabilities.outputField)
            : params.maxTokensField;
        if (field != "max_tokens" && field != "max_completion_tokens")
            return fail("输出长度字段必须为 max_tokens 或 max_completion_tokens");
        body[field] = params.maxTokens;
    }
    if (enabled.contains("temperature")) body["temperature"] = params.temperature;
    if (enabled.contains("top_p")) body["top_p"] = params.topP;
    if (enabled.contains("frequency_penalty")) body["frequency_penalty"] = params.frequencyPenalty;
    if (enabled.contains("presence_penalty")) body["presence_penalty"] = params.presencePenalty;
    if (enabled.contains("seed")) body["seed"] = params.seed;
    if (!params.stop.isEmpty()) body["stop"] = QJsonArray::fromStringList(params.stop);
    if (params.doSample == "on" || params.doSample == "off")
        body["do_sample"] = params.doSample == "on";
    if (params.thinking == "on" || params.thinking == "off") {
        QString format = params.thinkingFormat;
        if ((format == "auto" || format.isEmpty()) && !capabilities.thinkingFormat.isEmpty())
            format = capabilities.thinkingFormat;
        if (format == "auto" || format.isEmpty()) {
            if (params.provider == "custom" || cfg.thinkingStyle == ThinkingStyle::None)
                return fail("未知的思考开关格式，请选择字段形式，或使用推理强度/自定义 JSON");
            format = cfg.thinkingStyle == ThinkingStyle::EnableThinkingFlag
                ? "enable_thinking" : "thinking";
        }
        if (format == "enable_thinking") body[format] = params.thinking == "on";
        else if (format == "thinking")
            body[format] = QJsonObject{{"type", params.thinking == "on" ? "enabled" : "disabled"}};
        else return fail("未知的思考开关格式，请使用自定义 JSON");
    }
    if (!params.reasoningEffort.trimmed().isEmpty() && params.reasoningEffort != "auto")
        body["reasoning_effort"] = params.reasoningEffort.trimmed();
    if (stream && params.streamUsage)
        body["stream_options"] = QJsonObject{{"include_usage", true}};
    if (!params.extraBody.trimmed().isEmpty()) {
        QJsonParseError parseError;
        const auto doc = QJsonDocument::fromJson(params.extraBody.toUtf8(), &parseError);
        if (parseError.error != QJsonParseError::NoError || !doc.isObject())
            return fail("自定义请求参数必须是 JSON 对象：" + parseError.errorString());
        const auto extra = doc.object();
        for (auto it = extra.begin(); it != extra.end(); ++it) {
            if (QStringList{"model", "messages", "stream"}.contains(it.key()))
                return fail("自定义参数不能覆盖 " + it.key());
            // null 是本地删除标记，避免将 null 与未指定混淆。
            if (it.value().isNull()) body.remove(it.key());
            else body[it.key()] = it.value();
        }
    }
    if (!stream) body.remove("stream_options");
    if (body.contains("max_tokens") && body.contains("max_completion_tokens"))
        return fail("不能同时发送 max_tokens 和 max_completion_tokens；请用 null 删除其中一个");
    for (const auto& field : {"max_tokens", "max_completion_tokens"}) {
        const auto value = body.value(field);
        if (!value.isUndefined() && (!value.isDouble() || value.toDouble() < 1
                || value.toDouble() != double(value.toInteger())))
            return fail(QString("%1 必须为正整数").arg(field));
    }
    return body;
}

ApiClient::ModelsResult ApiClient::parseModels(const QJsonObject& response)
{
    ModelsResult result;
    auto add = [&](const QString& id, QJsonObject model) {
        if (id.trimmed().isEmpty() || result.metadata.contains(id)) return;
        model["id"] = id;
        result.modelIds.append(id);
        result.metadata[id] = model;
    };
    if (response.value("data").isArray()) {
        for (const auto& value : response.value("data").toArray()) {
            const auto model = value.toObject();
            add(model.value("id").toString(), model);
        }
    } else if (response.value("models").isObject()) {
        // Enriched compatible gateways use a map; its key is the endpoint-facing ID.
        const auto models = response.value("models").toObject();
        for (auto it = models.begin(); it != models.end(); ++it)
            if (it.value().isObject()) add(it.key(), it.value().toObject());
    } else {
        result.errorCode = -1;
        result.errorMsg = "模型列表应包含 data 数组或 models 对象；请确认这是 OpenAI 兼容接口";
    }
    return result;
}

void ApiClient::setupRequest(QNetworkRequest& req, const QString& apiKey, int timeoutSecs)
{
    if (!apiKey.trimmed().isEmpty())
        req.setRawHeader("Authorization", ("Bearer " + apiKey.trimmed()).toUtf8());
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::SameOriginRedirectPolicy);
    req.setRawHeader("Content-Type", "application/json");
    req.setRawHeader("Accept", "application/json");
    req.setTransferTimeout(qBound(0, timeoutSecs, 86400) * 1000);
}

namespace {
QString apiError(const QJsonObject& object)
{
    const auto error = object.value("error");
    if (error.isUndefined() || error.isNull()) return {};
    const QString message = error.isObject() ? error.toObject().value("message").toString()
                                             : error.toString();
    return message.isEmpty() ? QStringLiteral("服务端返回错误") : message.left(500);
}

QString networkError(QNetworkReply* reply)
{
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (status == 401 || status == 403) return "API Key 鉴权失败，请确认 Key 是否正确";
    if (status == 429) return "API 额度不足或受到频率限制";
    if (!status) return reply->errorString();
    const auto body = reply->readAll();
    const auto error = apiError(QJsonDocument::fromJson(body).object());
    return QString("API 请求失败 (%1)：%2").arg(status).arg(
        error.isEmpty() ? QString::fromUtf8(body.left(500)) : error);
}

// 同一个解码器处理 JSON、分段 SSE 以及忽略 stream 的兼容网关。
class ChatResponse {
public:
    explicit ChatResponse(const ApiClient::StreamChunkCallback& callback) : m_callback(callback) {}

    bool complete() const { return m_done || !result.errorMsg.isEmpty(); }

    void append(const QByteArray& bytes, bool final)
    {
        m_buffer += bytes;
        if (m_buffer.trimmed().startsWith('{')) {
            if (final) decode(m_buffer);
            return;
        }
        while (!m_buffer.isEmpty() && !complete()) {
            const auto newline = m_buffer.indexOf('\n');
            if (newline < 0 && !final) break;
            const auto line = m_buffer.left(newline < 0 ? m_buffer.size() : newline).trimmed();
            m_buffer.remove(0, newline < 0 ? m_buffer.size() : newline + 1);
            if (!line.startsWith("data:")) continue;
            const auto data = line.mid(5).trimmed();
            if (data == "[DONE]") { m_done = true; break; }
            if (!data.isEmpty()) decode(data);
        }
    }

    void decode(const QByteArray& bytes)
    {
        const auto doc = QJsonDocument::fromJson(bytes);
        if (!doc.isObject()) {
            result.errorMsg = "解析 API 响应失败";
            return;
        }
        result.errorMsg = apiError(doc.object());
        const auto choices = doc.object().value("choices").toArray();
        if (!result.errorMsg.isEmpty() || choices.isEmpty()) return;
        const auto choice = choices.first().toObject();
        const bool delta = choice.contains("delta");
        const auto message = choice.value(delta ? "delta" : "message").toObject();
        const auto reason = choice.value("finish_reason");
        if (reason == "length") result.errorMsg = "输出已截断，请提高输出上限或缩小选区";
        if (reason == "content_filter") result.errorMsg = "回复被服务商过滤";
        if (!message.value("refusal").toString().isEmpty()) result.errorMsg = message.value("refusal").toString();
        const auto content = message.value("content").toString();
        const auto thinking = message.value("reasoning_content").toString(message.value("reasoning").toString());
        result.content += content;
        result.thinking += thinking;
        if (delta && m_callback && (!content.isEmpty() || !thinking.isEmpty()))
            m_callback(result.content, result.thinking, false, 0, {});
    }

    ApiClient::ChatResult result;
private:
    bool m_done = false;
    QByteArray m_buffer;
    const ApiClient::StreamChunkCallback& m_callback;
};
}

ApiClient::ChatResult ApiClient::chat(const ChatParams& params, bool stream,
                                      const StreamChunkCallback& callback)
{
    if (params.cancelFlag && params.cancelFlag->load()) return {-3, "用户取消", {}, {}};
    QString error = validateChat(params);
    if (!error.isEmpty()) return {-1, error, {}, {}};
    const auto body = buildRequestBody(params, stream, &error);
    if (!error.isEmpty()) return {-1, error, {}, {}};

    QNetworkRequest request(providerEndpoint(params.apiBase, "chat/completions"));
    setupRequest(request, params.apiKey, 0);
    if (stream) request.setRawHeader("Accept", "text/event-stream");
    auto* reply = m_nam->post(request, QJsonDocument(body).toJson(QJsonDocument::Compact));
    ChatResponse response(callback);
    QObject context;
    if (stream) {
        connect(reply, &QNetworkReply::readyRead, &context, [&] {
            if (reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() >= 400) return;
            response.append(reply->readAll(), false);
            // SSE 的结束标记或错误事件已结束本轮。部分网关仍会保持 HTTP 流打开。
            if (response.complete() && !reply->isFinished()) reply->abort();
        });
    }
    const auto wait = waitForReply(reply, {params.timeoutSecs, params.responseIdleTimeoutSecs, 0},
                                   params.cancelFlag);
    reply->deleteLater();
    if (wait.errorCode) return {wait.errorCode, wait.error, {}, {}};
    if (!response.complete()) {
        if (reply->error() != QNetworkReply::NoError) return {-1, networkError(reply), {}, {}};
        if (stream) response.append(reply->readAll(), true);
        else response.decode(reply->readAll());
    }
    auto& result = response.result;
    if (result.errorMsg.isEmpty() && result.content.trimmed().isEmpty())
        result.errorMsg = "API 未返回有效正文";
    result.errorCode = result.errorMsg.isEmpty() ? 0 : -1;
    return result;
}

ApiClient::ChatResult ApiClient::chatCreate(const ChatParams& params)
{
    return chat(params, false, {});
}

int ApiClient::chatCreateStream(const ChatParams& params, StreamChunkCallback callback)
{
    const auto result = chat(params, true, callback);
    if (callback) callback(result.content, result.thinking, true, result.errorCode, result.errorMsg);
    return result.errorCode;
}

ApiClient::ModelsResult ApiClient::readModels(QNetworkReply* reply)
{
    reply->deleteLater();
    if (reply->error() == QNetworkReply::OperationCanceledError ||
        reply->error() == QNetworkReply::TimeoutError) return {-2, "请求超时", {}, {}};
    if (reply->error() != QNetworkReply::NoError) return {-1, networkError(reply), {}, {}};
    const auto doc = QJsonDocument::fromJson(reply->readAll());
    if (!doc.isObject()) return {-1, "解析模型列表响应失败", {}, {}};
    const auto error = apiError(doc.object());
    if (!error.isEmpty()) return {-1, error, {}, {}};
    return parseModels(doc.object());
}

ApiClient::ModelsResult ApiClient::listModels(const QString& apiKey, const QString& apiBase,
                                              int timeoutSecs)
{
    const auto url = providerEndpoint(apiBase, "models");
    if (url.isEmpty()) return {-1, "API 地址无效，请填写接口根地址", {}, {}};
    QNetworkRequest request(url);
    setupRequest(request, apiKey, timeoutSecs);
    auto* reply = m_nam->get(request);
    waitForReply(reply, {0, 0, qBound(1, timeoutSecs, 86400)});
    return readModels(reply);
}

void ApiClient::listModelsAsync(const QString& apiKey, const QString& apiBase, int timeoutSecs,
                                std::function<void(const ModelsResult&)> callback)
{
    const auto url = providerEndpoint(apiBase, "models");
    if (url.isEmpty()) {
        if (callback) callback({-1, "API 地址无效，请填写接口根地址", {}, {}});
        return;
    }
    QNetworkRequest request(url);
    setupRequest(request, apiKey, timeoutSecs);
    auto* reply = m_nam->get(request);
    QTimer::singleShot(qBound(1, timeoutSecs, 86400) * 1000, reply, &QNetworkReply::abort);
    connect(reply, &QNetworkReply::finished, this, [reply, callback] {
        const auto result = readModels(reply);
        if (callback) callback(result);
    });
}
