#include "ai_catalog.h"
#include "providers.h"
#include <QRegularExpression>
#include <QSet>
#include <QUuid>

namespace {
const QMap<TranslationMode, QString> modeNames{
    {TranslationMode::Text, "text"}, {TranslationMode::Ocr, "ocr"}, {TranslationMode::Image, "image"}
};

QString newId()
{
    return QUuid::createUuid().toString(QUuid::WithoutBraces);
}

QJsonObject legacyObject(const QJsonValue& value)
{
    return value.isObject() ? value.toObject() :
        QJsonDocument::fromJson(value.toString().toUtf8()).object();
}

AiProvider migrate(const QJsonObject& old)
{
    auto p = AiProvider::create(old.value("ai_provider").toString("deepseek"));
    p.base = old.value("ai_api_base").toString(p.base).trimmed();
    p.key = old.value("ai_api_key").toString().trimmed();
    p.model = old.value("ai_model").toString().trimmed();
    p.manualModels = old.value("ai_custom_models").toString();
    p.timeout = qBound(5, old.value("ai_timeout").toInt(30), 120);
    p.idleTimeout = qBound(0, old.value("ai_response_idle_timeout").toInt(), 3600);
    p.metadata = legacyObject(old.value("ai_model_metadata"));
    p.choices = legacyObject(old.value("ai_translation_choices"));
    p.profiles = legacyObject(old.value("ai_model_profiles"));
    // 最早的配置只有一套顶层参数。仅拷贝模型参数，避免把密钥带入预览或副本。
    if (p.profiles.isEmpty() && !p.model.isEmpty()) {
        QJsonObject profile;
        for (auto field : {"ai_enabled_parameters", "ai_temperature", "ai_top_p", "ai_frequency_penalty",
                           "ai_presence_penalty", "ai_max_tokens", "ai_seed", "ai_do_sample", "ai_thinking",
                           "ai_reasoning_effort", "ai_thinking_format", "ai_max_tokens_field", "ai_stop",
                           "ai_stream_usage", "ai_extra_body"})
            if (old.contains(field)) profile[field] = old.value(field);
        p.profiles[aiModelProfileKey(p.base, p.model)] = profile;
    }
    return p;
}

QStringList strings(const QJsonValue& value)
{
    QStringList list;
    for (const auto& item : value.toArray())
        if (!item.toString().isEmpty()) list.append(item.toString());
    return list;
}
}

AiProvider AiProvider::create(const QString& type)
{
    AiProvider p;
    p.id = newId();
    p.type = PROVIDER_CONFIGS.contains(type) ? type : QStringLiteral("custom");
    const auto preset = getProviderConfig(p.type);
    p.name = preset.label;
    p.base = preset.apiBase;
    p.model = preset.defaultModel;
    return p;
}

AiProvider AiProvider::duplicate() const
{
    auto copy = *this;
    copy.id = newId();
    copy.name += " 副本";
    copy.key.clear();
    copy.metadata = {};
    copy.choices = {};
    copy.modelAliases = {};
    return copy;
}

QString AiProvider::endpoint() const
{
    return providerEndpoint(base, "chat/completions").toString();
}

bool AiProvider::canConnect() const
{
    return enabled && !endpoint().isEmpty() && (!providerNeedsApiKey(type) || !key.trimmed().isEmpty());
}

QString AiProvider::recentModel() const
{
    const auto recent = choices.value(endpoint()).toObject().value("model").toString();
    if (!recent.isEmpty() && !hidden.contains(recent)) return recent;
    return hidden.contains(model) ? QString() : model;
}

void AiProvider::setModelAlias(const QString& modelId, const QString& alias)
{
    const auto id = modelId.trimmed();
    if (id.isEmpty()) return;
    const auto name = alias.trimmed();
    if (name.isEmpty() || name == id) modelAliases.remove(id);
    else modelAliases[id] = name;
}

QString AiProvider::modelDisplayName(const QString& modelId) const
{
    return modelAliases.value(modelId).toString(modelId);
}

QString AiProvider::modelToolTip(const QString& modelId) const
{
    const auto label = modelDisplayName(modelId);
    QString text = name + " · " + label;
    if (label != modelId) text += "\n模型 ID：" + modelId;
    return text;
}

QStringList AiProvider::models(bool includeHidden) const
{
    const auto saved = choices.value(endpoint()).toObject();
    QStringList candidates{model, saved.value("model").toString()};
    candidates += manualModels.split(QRegularExpression("[,，;；\\r\\n]+"), Qt::SkipEmptyParts);
    candidates += metadata.value(providerEndpoint(base, "models").toString())
                      .toObject().value("models").toObject().keys();
    candidates += saved.value("models").toObject().keys();
    QStringList result;
    QSet<QString> seen;
    if (!includeHidden) seen = QSet<QString>(hidden.begin(), hidden.end());
    for (const auto& candidate : candidates) {
        const QString modelId = candidate.trimmed();
        if (modelId.isEmpty() || seen.contains(modelId)) continue;
        seen.insert(modelId);
        result.append(modelId);
    }
    return result;
}

const AiProvider* AiCatalog::find(const QString& id) const
{
    for (const auto& p : providers)
        if (p.id == id) return &p;
    return nullptr;
}

AiProvider* AiCatalog::find(const QString& id)
{
    // QList 隐式共享。取得可写元素前必须先分离。
    for (auto& p : providers)
        if (p.id == id) return &p;
    return nullptr;
}

AiModelRef AiCatalog::selected() const
{
    const auto* p = find(activeId);
    if (!p || !p->enabled) return {};
    return {p->id, p->recentModel()};
}

bool AiCatalog::available(const AiModelRef& ref) const
{
    const auto* p = find(ref.providerId);
    return p && p->enabled && !ref.model.isEmpty() && p->models().contains(ref.model);
}

AiModelRef AiCatalog::forMode(TranslationMode mode) const
{
    if (!defaults.contains(mode)) return selected();
    const auto ref = defaults.value(mode);
    return available(ref) ? ref : AiModelRef{};
}

AiCatalog AiCatalog::fromSettings(const QJsonObject& settings)
{
    AiCatalog catalog;
    if (!settings.contains("ai_catalog")) {
        catalog.providers.append(migrate(settings));
        catalog.activeId = catalog.providers.first().id;
        return catalog;
    }
    const auto data = settings.value("ai_catalog").toObject();
    for (const auto& item : data.value("providers").toArray()) {
        const auto row = item.toObject();
        if (row.isEmpty()) continue;
        AiProvider p;
        p.id = row.value("id").toString();
        if (p.id.isEmpty() || catalog.find(p.id)) p.id = newId();
        p.type = row.value("type").toString();
        p.name = row.value("name").toString().trimmed();
        if (p.name.isEmpty()) p.name = getProviderConfig(p.type).label;
        p.base = row.value("base").toString().trimmed();
        p.key = row.value("key").toString().trimmed();
        p.model = row.value("model").toString().trimmed();
        p.manualModels = row.value("manual_models").toString();
        p.enabled = row.value("enabled").toBool(true) && PROVIDER_CONFIGS.contains(p.type);
        p.timeout = qBound(5, row.value("timeout").toInt(30), 120);
        p.idleTimeout = qBound(0, row.value("idle_timeout").toInt(), 3600);
        p.profiles = row.value("profiles").toObject();
        p.metadata = row.value("metadata").toObject();
        p.choices = row.value("choices").toObject();
        const auto aliases = row.value("model_aliases").toObject();
        for (auto it = aliases.constBegin(); it != aliases.constEnd(); ++it)
            p.setModelAlias(it.key(), it.value().toString());
        p.hidden = strings(row.value("hidden"));
        p.favorites = strings(row.value("favorites"));
        catalog.providers.append(p);
    }
    // 缺失、删除、停用的接收方不能静默落到其他账号。
    catalog.activeId = data.value("active_id").toString();
    const auto defaults = data.value("defaults").toObject();
    for (auto it = modeNames.cbegin(); it != modeNames.cend(); ++it) {
        if (!defaults.contains(it.value())) continue;
        const auto ref = defaults.value(it.value()).toObject();
        catalog.defaults[it.key()] = {ref.value("provider_id").toString(), ref.value("model").toString()};
    }
    return catalog;
}

QJsonObject AiCatalog::toJson() const
{
    QJsonArray rows;
    for (const auto& p : providers) {
        QJsonObject row{
            {"id", p.id}, {"name", p.name}, {"type", p.type}, {"base", p.base}, {"key", p.key},
            {"model", p.model}, {"manual_models", p.manualModels}, {"enabled", p.enabled},
            {"timeout", p.timeout}, {"idle_timeout", p.idleTimeout}, {"profiles", p.profiles},
            {"metadata", p.metadata}, {"choices", p.choices}, {"hidden", QJsonArray::fromStringList(p.hidden)},
            {"favorites", QJsonArray::fromStringList(p.favorites)}};
        if (!p.modelAliases.isEmpty()) row["model_aliases"] = p.modelAliases;
        rows.append(row);
    }
    QJsonObject selections;
    for (auto it = defaults.cbegin(); it != defaults.cend(); ++it)
        selections[modeNames.value(it.key())] = QJsonObject{
            {"provider_id", it->providerId}, {"model", it->model}};
    return {{"providers", rows}, {"active_id", activeId}, {"defaults", selections}};
}
