#include "regression_checks.h"
#include "settings.h"
#include "ui/settings/settings_view.h"
#include "translate/ai_request_options.h"
#include <QListWidget>
#include <QTreeWidget>

void checkAiProviders(QStringList& failures)
{
    auto check = [&](bool ok, const QString& message) { if (!ok) failures << message; };
    Settings settings({{"ai_provider", "custom"}, {"ai_api_base", "http://localhost/v1"},
                       {"ai_api_key", "first-key"}, {"ai_model", "shared"}, {"ai_custom_models", "a,b"},
                       {"ai_timeout", 65}, {"ai_reasoning_effort", "low"}});
    settings.setPersistenceEnabled(false);
    const auto original = AiRequestOptions::fromSettings(settings);
    check(original.apiKey == "first-key" && original.model == "shared" && original.timeout == 65
          && original.reasoningEffort == "low" && !settings.toDict().contains("ai_api_key"),
          "legacy settings migration lost original request or duplicated key");
    SettingsView view(&settings, nullptr);
    auto* list = view.findChild<QListWidget*>("aiProviders");
    auto* name = view.findChild<QLineEdit*>("aiProviderName");
    auto* key = view.findChild<QLineEdit*>("aiApiKeyEdit");
    auto* base = view.findChild<QLineEdit*>("aiApiBaseEdit");
    auto* models = view.findChild<QTreeWidget*>("aiModelList");
    auto* copy = view.findChild<QPushButton*>("aiCopyProvider");
    auto* add = view.findChild<QPushButton*>("aiAddProvider");
    auto* use = view.findChild<QPushButton*>("aiUseProvider");
    auto* enabled = view.findChild<ElaToggleSwitch*>("aiProviderEnabled");
    if (!list || !name || !key || !base || !models || !copy || !add || !use || !enabled) {
        failures << "provider manager controls missing";
        return;
    }
    auto save = [&] { QMetaObject::invokeMethod(&view, "onSave", Qt::DirectConnection); };
    copy->click();
    check(list->count() == 2 && key->text().isEmpty() && base->text() == original.apiBase,
          "provider duplicate did not clear secret or lost base");
    name->setText("Second");
    key->setText("second-key");
    if (auto* entry = models->topLevelItem(1)) entry->setCheckState(0, Qt::Unchecked);
    save();
    Settings restored(settings.toDict());
    if (restored.ai.providers.size() != 2) {
        failures << "provider manager failed to save both accounts";
        return;
    }
    const auto second = restored.ai.providers.last();
    check(second.hidden.contains("a") && !restored.ai.providers.first().hidden.contains("a")
          && second.key == "second-key" && restored.ai.activeId == original.providerId,
          "editing a different account changed the active account or model visibility");
    use->click();
    save();
    const auto selected = AiRequestOptions::fromSettings(settings);
    check(selected.apiKey == second.key && selected.providerId == second.id
          && selected.model == original.model, "same-endpoint provider selection failed");
    enabled->setIsToggled(false);
    save();
    check(!AiRequestOptions::fromSettings(settings).isConfigured(), "disabled account still receives requests");
    enabled->setIsToggled(true);
    save();
    add->click();
    check(list->count() == 3 && base->text().isEmpty() && key->text().isEmpty(), "new service inherited credentials");
    list->setCurrentRow(0);
    check(key->text() == original.apiKey, "provider switch lost key");
    base->setText("http://localhost:8123/v1");
    check(key->text().isEmpty(), "key retained across base change");
    QMetaObject::invokeMethod(&view, "onRevert", Qt::DirectConnection);
    check(list->count() == 2 && key->text() == second.key && name->text() == second.name,
          "discard failed to restore provider list or active service");
}
