#include "regression_checks.h"
#include "settings.h"
#include "ui/settings/settings_view.h"
#include "ui/settings/ai_provider_page.h"
#include "ui/settings/application_settings_pages.h"
#include "ui/settings/capture_settings_pages.h"
#include "ui/settings/translation_settings_page.h"
#include "ui/capture_options.h"
#include "translate/ai_request_options.h"
#include "translate/ai_model_selector.h"
#include "translate/translation_page.h"
#include <QListWidget>
#include <QApplication>
#include <QDir>
#include <QTimer>
#include <QDialog>
#include <QTreeWidget>
#include <QAbstractItemDelegate>

namespace {
void checkSettingsPages(QStringList& failures)
{
    Settings defaults(Settings::defaultsDict());
    defaults.setPersistenceEnabled(false);
    Settings sample = defaults;
    sample.notify_translate_fail = false;
    sample.log_debug_enabled = false;
    sample.capture_output = "both";
    sample.cursor_keyboard_mode = "both";
    sample.magnifier_zoom = 7.2;
    sample.zoom_label_bg_alpha = 41;
    sample.coord_label_text_alpha = 54;
    sample.color_label_bg_alpha = 69;
    sample.save_format = "jpg";
    sample.ai_target_lang = "自定义目标语言";
    sample.ai_stream_thinking = false;

    GeneralSettingsPage general(sample);
    CaptureSettingsPage capture(sample);
    MagnifierSettingsPage magnifier(sample);
    ColorSettingsPage colors(sample);
    StorageSettingsPage storage(sample);
    TranslationSettingsPage translation(sample);
    Settings draft = defaults;
    general.collect(draft);
    capture.collect(draft);
    magnifier.collect(draft);
    colors.collect(draft);
    storage.collect(draft);
    translation.collect(draft);
    const auto changes = draft.changesSince(defaults);
    if (draft.notify_translate_fail || draft.log_debug_enabled || draft.capture_output != "both"
        || draft.cursor_keyboard_mode != "both" || draft.magnifier_zoom != sample.magnifier_zoom
        || draft.zoom_label_bg_alpha != 41 || draft.coord_label_text_alpha != 54
        || draft.color_label_bg_alpha != 69 || draft.save_format != "jpg"
        || draft.ai_target_lang != sample.ai_target_lang || draft.ai_stream_thinking
        || !changes.logging || !changes.capture || !changes.translation || changes.ocr || changes.hotkey)
        failures << "settings pages lost configured values or notified unrelated services";

    // 单页重置复用回填，不应影响其他页的草稿或留下空的必填路径。
    storage.load(defaults);
    storage.collect(draft);
    if (!storage.validationError().isEmpty() || draft.save_dir != defaults.save_dir
        || draft.save_format != defaults.save_format || draft.capture_output != "both")
        failures << "storage reset left invalid defaults or changed the capture page";
    colors.load(defaults);
    colors.collect(draft);
    if (draft.coord_label_text_alpha != defaults.coord_label_text_alpha
        || draft.color_label_bg_alpha != defaults.color_label_bg_alpha || draft.zoom_label_bg_alpha != 41)
        failures << "resetting color labels changed magnifier label slots";
}
}

void checkAiProviders(QStringList& failures)
{
    checkSettingsPages(failures);
    auto check = [&](bool ok, const QString& message) { if (!ok) failures << message; };
    QDir().mkpath("regression");
    const auto previousTheme = SnapUi::currentThemeMode();
    for (const auto theme : {SnapUi::ThemeMode::Light, SnapUi::ThemeMode::Dark}) {
        SnapUi::applyThemeMode(theme);
        Settings sample({{"ai_provider", "deepseek"}, {"ai_model", "deepseek-flash"}, {"ai_reasoning_effort", "max"}});
        sample.setPersistenceEnabled(false);
        AiModelSelector picker(&sample);
        picker.setAttribute(Qt::WA_DontShowOnScreen);
        picker.setAutoFillBackground(true);
        auto palette = picker.palette();
        palette.setColor(QPalette::Window, SnapUi::colorRail());
        picker.setPalette(palette);
        picker.resize(224, 32);
        picker.show();
        auto* button = picker.findChild<QPushButton*>("translationModelButton");
        if (!button) {
            failures << "missing model button";
            break;
        }
        const QString suffix = theme == SnapUi::ThemeMode::Dark ? "dark" : "light";
        picker.grab().save("regression/model-button-" + suffix + ".png");
        picker.resize(108, 32);
        picker.grab().save("regression/model-button-narrow-" + suffix + ".png");
        check(!button->text().contains("⌄") && button->toolTip().contains("deepseek-flash"),
              "model button embeds a font arrow or lost its full model ID");
    }
    SnapUi::applyThemeMode(previousTheme);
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
    auto* filter = view.findChild<QLineEdit*>("aiModelFilter");
    auto* initial = view.findChild<QComboBox*>("aiModelCombo");
    auto* copy = view.findChild<QPushButton*>("aiCopyProvider");
    auto* add = view.findChild<QPushButton*>("aiAddProvider");
    auto* use = view.findChild<QPushButton*>("aiUseProvider");
    auto* enabled = view.findChild<ElaToggleSwitch*>("aiProviderEnabled");
    if (!list || !name || !key || !base || !models || !filter || !initial || !copy || !add || !use || !enabled) {
        failures << "provider manager controls missing";
        return;
    }
    auto save = [&] { QMetaObject::invokeMethod(&view, "onSave", Qt::DirectConnection); };
    SettingsChanges savedChanges;
    QObject::connect(&view, &SettingsView::settingsSaved, &view,
                     [&](SettingsChanges changes) { savedChanges = changes; });
    auto* startup = view.findChild<QComboBox*>("startupMode");
    auto* closeAction = view.findChild<QComboBox*>("closeToTray");
    if (startup && closeAction) {
        settings.app_mode = "screenshot";
        settings.close_to_tray = true;
        save();
        check(settings.app_mode == "screenshot" && settings.close_to_tray.toBool()
              && startup->currentData() == "screenshot" && closeAction->currentIndex() == 1,
              "saving the form overwrote preferences changed from the tray or close dialog");
        startup->setCurrentIndex(startup->findData("translate"));
        closeAction->setCurrentIndex(0);
        save();
        check(settings.app_mode == "translate" && settings.close_to_tray.isNull()
              && savedChanges.startup && !savedChanges.translation && !savedChanges.hotkey,
              "explicit window preferences or settings change categories were lost");
    } else failures << "startup or close preference missing";

    const QString personal = "deepseek-v4.1-flash-个人";
    const QString work = "deepseek-v4.1-flash-公司";
    name->setText("DeepSeek-个人");
    auto* providers = view.findChild<AiProviderPage*>();
    if (!providers) {
        failures << "provider editor missing";
        return;
    }
    initial->setEditText("  draft-only  ");
    providers->syncTranslationChoices();
    check(initial->currentText() == "  draft-only  " && settings.ai.providers.first().model == "shared",
          "refreshing choices changed the draft or submitted the provider");
    const auto& draft = providers->collect();
    check(draft.providers.first().model == "draft-only" && settings.ai.providers.first().model == "shared",
          "collecting the draft did not isolate live settings");
    initial->setEditText("shared");
    providers->syncTranslationChoices();
    if (auto* entry = models->topLevelItem(0)) {
        models->editItem(entry, 1);
        auto* editor = models->findChild<QLineEdit*>();
        if (!editor) {
            failures << "missing display name editor";
            return;
        }
        editor->setText("  " + personal + "  ");
        models->itemDelegate()->commitData(editor);
        models->itemDelegate()->closeEditor(editor);
        check(entry->text(0) == "shared" && entry->text(1) == personal, "alias editor changed the model ID");
        filter->setText("FLASH-个人");
        check(!entry->isHidden() && models->topLevelItemCount() > 1 && models->topLevelItem(1)->isHidden(),
              "alias search in settings failed");
        filter->clear();
    }
    copy->click();
    check(list->count() == 2 && key->text().isEmpty() && base->text() == original.apiBase,
          "provider duplicate did not clear secret or lost base");
    name->setText("DeepSeek-公司专用");
    key->setText("second-key");
    if (auto* entry = models->topLevelItem(0)) {
        check(entry->text(1).isEmpty(), "account copy reused personal alias");
        initial->setEditText("manual-id");
        entry->setText(1, work);
        check(initial->currentText() == "manual-id", "editing alias overwrote manual initial model");
        initial->setEditText("shared");
    }
    if (auto* entry = models->topLevelItem(1)) entry->setCheckState(0, Qt::Unchecked);
    save();
    Settings restored(settings.toDict());
    if (restored.ai.providers.size() != 2) {
        failures << "provider manager failed to save both accounts";
        return;
    }
    const auto second = restored.ai.providers.last();
    check(second.modelDisplayName("shared") == work &&
          restored.ai.providers.first().modelDisplayName("shared") == personal,
          "provider aliases did not survive settings save and reload");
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
    selector.resize(224, 32);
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
    tree->window()->grab().save("regression/provider-menu.png");
    models->resize(560, 210);
    models->grab().save("regression/provider-models.png");
    if (tree->topLevelItemCount() != 3 || tree->topLevelItem(0)->childCount() != 1
        || tree->topLevelItem(1)->childCount() != 3 || tree->topLevelItem(2)->childCount() != 2) {
        failures << "model groups, favorites or hidden models incorrect";
        return;
    }
    check(tree->topLevelItem(1)->child(0)->text(0) == personal && tree->topLevelItem(2)->child(0)->text(0) == work
          && tree->topLevelItem(0)->child(0)->text(0).contains(personal)
          && tree->topLevelItem(2)->child(0)->toolTip(0).contains("shared")
          && trigger->text().contains("公司"), "display name, favorite or original ID missing");
    search->setText("公司专用");
    check(tree->topLevelItem(1)->isHidden() && !tree->topLevelItem(2)->isHidden(),
          "provider search did not filter accounts");
    search->setText("FLASH-个人");
    check(!tree->topLevelItem(0)->isHidden() && !tree->topLevelItem(1)->isHidden() && tree->topLevelItem(2)->isHidden(),
          "alias search did not include the favorite and its provider");
    search->setText("shared");
    check(!tree->topLevelItem(1)->isHidden() && !tree->topLevelItem(2)->isHidden(), "raw ID search lost aliases");
    search->clear();
    tree->itemClicked(tree->topLevelItem(0)->child(0), 0);
    const auto picked = selector.snapshot();
    const auto body = ApiClient::buildRequestBody(picked.toChatParams(
        QJsonArray{QJsonObject{{"role", "user"}, {"content", "test"}}}), false);
    check(picked.apiKey == original.apiKey && body.value("model").toString() == "shared"
          && trigger->text().contains("个人"), "favorite sent alias or selected wrong account");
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
    check(textDefault->currentText().contains(personal) && imageDefault->currentText().contains(work)
          && imageDefault->currentData(Qt::UserRole + 1).toString() == "shared",
          "default model label replaced the ID or used the wrong alias");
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

    // 保存其他设置也会通知打开的翻译页，不应重置本次草稿的临时选择。
    {
        CaptureOptions options(&settings, &view);
        TranslationPage page(&settings, nullptr, &options, nullptr);
        QObject::connect(&view, &SettingsView::settingsSaved, &page, &TranslationPage::refreshSettings);
        auto* picker = page.findChild<AiModelSelector*>();
        auto* model = page.findChild<QComboBox*>("translationModel");
        if (picker && model) {
            model->setCurrentText("b");
            save();
            check(picker->currentRef() == AiModelRef{original.providerId, "b"}
                  && settings.ai.forMode(TranslationMode::Text).model == "shared",
                  "saving unrelated settings cleared temporary model");
            QMetaObject::invokeMethod(&page, "clearWorkspace", Qt::DirectConnection);
            check(picker->currentRef() == AiModelRef{original.providerId, "shared"},
                  "clearing the draft did not restore fixed model");
            model->setCurrentText("b");
            textDefault->setCurrentIndex(0);
            save();
            check(picker->currentRef() == settings.ai.selected(),
                  "removing the fixed model kept a stale temporary override");
            textDefault->setCurrentIndex(textDefault->findData(original.providerId));
            save();
        } else failures << "translation page model picker missing";
    }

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
