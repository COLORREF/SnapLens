#include "ai_catalog.h"
#include "providers.h"
#include <QDebug>

int main()
{
    const QString base = "http://localhost/v1/";
    const auto endpoint = providerEndpoint(base, "chat/completions").toString();
    const QJsonObject choices{{endpoint, QJsonObject{{"model", "b"}}}};
    const QJsonObject old{{"ai_provider", "custom"}, {"ai_api_base", base}, {"ai_api_key", "fixture"},
                          {"ai_model", "a"}, {"ai_custom_models", "a, b, c"}, {"ai_temperature", 0.0},
                          {"ai_translation_choices", QString::fromUtf8(QJsonDocument(choices).toJson())}};
    auto catalog = AiCatalog::fromSettings(old);
    const auto first = catalog.providers.first();
    const auto profile = first.profiles.value(aiModelProfileKey(base, "a")).toObject();
    if (first.key != "fixture" || first.recentModel() != "b" || profile.contains("ai_api_key")
        || profile.value("ai_temperature").toDouble(-1) != 0 || first.models().size() != 3)
        qFatal("legacy migration failed");
    auto second = first.duplicate();
    if (second.id == first.id || !second.key.isEmpty() || second.recentModel() != "a")
        qFatal("duplicate inherited credentials or recent selection");
    second.key = "another";
    second.hidden = {"c"};
    second.favorites = {"b"};
    if (first.modelDisplayName("a") != "a") qFatal("old catalog changed the model name");
    catalog.providers.first().setModelAlias("a", "  shared-personal  ");
    second.setModelAlias("a", "shared-work");
    second.setModelAlias("unlisted", "offline");
    if (second.models().contains("unlisted") || second.duplicate().modelDisplayName("a") != "a")
        qFatal("alias created a model or copied the account label");
    catalog.providers.append(second);
    catalog.defaults[TranslationMode::Image] = {second.id, "a"};
    const auto json = catalog.toJson();
    auto restored = AiCatalog::fromSettings({{"ai_catalog", json}});
    if (restored.toJson() != json || restored.find(second.id)->models().contains("c")
        || !restored.find(first.id)->models().contains("c") || restored.selected().providerId != first.id)
        qFatal("catalog round trip or account isolation failed");
    if (restored.forMode(TranslationMode::Image).providerId != second.id ||
        restored.forMode(TranslationMode::Ocr).providerId != first.id) qFatal("mode default ignored");
    if (restored.find(first.id)->modelDisplayName("a") != "shared-personal"
        || restored.find(second.id)->modelDisplayName("a") != "shared-work"
        || restored.forMode(TranslationMode::Image).model != "a" || restored.available({second.id, "shared-work"}))
        qFatal("model display names not isolated from identity");
    restored.find(second.id)->setModelAlias("a", "   ");
    restored.find(second.id)->setModelAlias("unlisted", "unlisted");
    if (restored.find(second.id)->modelDisplayName("a") != "a" || !restored.find(second.id)->modelAliases.isEmpty())
        qFatal("clearing a model alias did not restore the original ID");
    restored.find(second.id)->enabled = false;
    if (!restored.forMode(TranslationMode::Image).providerId.isEmpty()) qFatal("disabled image default rerouted");
    restored.find(second.id)->enabled = true;
    restored.find(first.id)->enabled = false;
    if (!restored.selected().providerId.isEmpty()) qFatal("disabled provider fell back to another account");
    restored.providers.removeFirst();
    if (!restored.selected().providerId.isEmpty()) qFatal("deleted provider fell back to another account");
    return 0;
}
