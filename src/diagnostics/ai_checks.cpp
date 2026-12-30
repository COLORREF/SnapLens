#include "regression_checks.h"
#include "settings.h"
#include "ui/settings/settings_view.h"
#include "translate/ai_request_options.h"
#include "translate/ai_model_selector.h"
#include <QListWidget>
#include <QApplication>
#include <QDir>
#include <QTimer>
#include <QDialog>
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
          && original.reasoningEffort == "low" && !settings.toDict().contains("ai_api_key")
          && !settings.toDict().contains("ai_reasoning_effort"),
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

    // 相同地址和模型 ID 下，菜单行仍需准确关联账号、偏好和密钥。
    list->setCurrentRow(0);
    if (auto* entry = models->topLevelItem(0)) models->itemClicked(entry, 3);
    save();
    check(settings.ai.providers.first().favorites.contains("shared"), "favorite not saved");
    auto disabled = second.duplicate();
    disabled.enabled = false;
    settings.ai.providers.append(disabled);
    AiModelSelector selector(&settings);
    selector.show();
    auto* tree = selector.findChild<QTreeWidget*>("translationModels");
    auto* search = selector.findChild<QLineEdit*>("translationModelSearch");
    auto* trigger = selector.findChild<QPushButton*>("translationModelButton");
    if (!tree || !trigger || !search) {
        failures << "grouped model picker missing";
        return;
    }
    trigger->click();
    QApplication::processEvents();
    QDir().mkpath("regression");
    tree->window()->grab().save("regression/provider-menu.png");
    if (tree->topLevelItemCount() != 3 || tree->topLevelItem(0)->childCount() != 1
        || tree->topLevelItem(2)->childCount() != 2) {
        failures << "model groups, favorites or hidden models incorrect";
        return;
    }
    search->setText("second");
    check(tree->topLevelItem(1)->isHidden() && !tree->topLevelItem(2)->isHidden(),
          "provider search did not filter accounts");
    search->clear();
    tree->itemClicked(tree->topLevelItem(0)->child(0), 0);
    check(selector.snapshot().apiKey == original.apiKey, "same-name favorite selected wrong account");
    selector.findChild<QComboBox*>("translationEffort")->setCurrentText("high");
    trigger->click();
    tree->itemClicked(tree->topLevelItem(2)->child(0), 0);
    check(selector.snapshot().apiKey == second.key && selector.snapshot().reasoningEffort == "low",
          "cross-provider switch leaked reasoning settings or credentials");
    save();
    check(AiRequestOptions::fromSettings(settings).apiKey == second.key
          && AiRequestOptions::forModel(settings, {original.providerId, "shared"}).reasoningEffort == "high",
          "stale settings draft overwrote model preferences");

    view.selectCategory("translate");
    auto* textDefault = view.findChild<QComboBox*>("aiDefaultText");
    auto* imageDefault = view.findChild<QComboBox*>("aiDefaultImage");
    auto* ocrDefault = view.findChild<QComboBox*>("aiDefaultOcr");
    if (!textDefault || !imageDefault || !ocrDefault) {
        failures << "missing translation defaults";
        return;
    }
    textDefault->setCurrentIndex(textDefault->findData(original.providerId));
    imageDefault->setCurrentIndex(imageDefault->findData(second.id));
    save();
    selector.setMode(TranslationMode::Text, true);
    check(selector.snapshot().apiKey == original.apiKey, "fixed text provider ignored");
    selector.findChild<QComboBox*>("translationModel")->setCurrentText("a");
    check(selector.snapshot().model == "a" && settings.ai.activeId == second.id
          && settings.ai.forMode(TranslationMode::Text).model == "shared",
          "temporary selection replaced saved default or global last choice");
    selector.setMode(TranslationMode::Ocr);
    check(selector.snapshot().apiKey == second.key, "OCR did not follow last selection");
    selector.setMode(TranslationMode::Text);
    check(selector.snapshot().model == "shared", "returning to text did not restore default");

    view.selectCategory("ai");
    auto* remove = view.findChild<QPushButton*>("aiDeleteProvider");
    if (remove) {
        list->setCurrentRow(1);
        QTimer::singleShot(100, &view, [] {
            if (auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget())) dialog->accept();
        });
        remove->click();
        check(list->count() == 1 && settings.ai.providers.size() == 2, "deletion did not stay in draft");
        save();
        check(settings.ai.providers.size() == 1 && !settings.ai.find(second.id)
              && settings.ai.forMode(TranslationMode::Image).providerId.isEmpty()
              && !QJsonDocument(settings.toDict()).toJson().contains("second-key"),
              "deleted provider survived save or fixed recipient silently changed");
    } else failures << "missing delete button";
}
