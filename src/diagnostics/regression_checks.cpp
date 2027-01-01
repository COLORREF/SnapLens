#include "ui/dialogs/close_dialog.h"
#include "ui/widgets/capture_button.h"
#include "regression_checks.h"
#include "../ui/main_window.h"
#include "ui/capture_options.h"
#include "ui/tray_icon.h"
#include "../settings.h"
#include "../notify/notify_manager.h"
#include "ui/settings/settings_view.h"
#include "../ocr/ocr_engine.h"
#include "ocr/language_packs.h"
#include "ui/settings/ocr_lang_manager.h"
#include <QApplication>
#include <QTimer>
#include <QElapsedTimer>
#include <QThread>
#include <QDir>
#include <QFile>
#include <QPainter>
#include <QTcpServer>
#include <QTcpSocket>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include "../translate/ai_client.h"
#include "../translate/translator.h"
#include "../translate/model_capabilities.h"
#include "../translate/ai_model_selector.h"
#include "../translate/translate_window.h"
#include "../translate/providers.h"
#include "../capture/snip_session.h"
#include "../ui/image_input.h"
#include "../capture/overlay.h"
#include "ui/zoomable_view.h"
#include "ui/pin_window.h"
#include "ocr/ocr_window.h"
#include "platform/hotkey.h"
#include <QSslSocket>
#include <QWheelEvent>
#include <QKeyEvent>
#include <QKeySequenceEdit>
#include "../capture/screen_capture.h"
#include <QSystemTrayIcon>
#include <QTemporaryDir>
#include <QPlainTextEdit>
#include <QComboBox>
#include <QCheckBox>
#include <QLineEdit>
#include <QMouseEvent>
#include <QScrollArea>
#include <QScrollBar>
#include <QStyleOptionSlider>
#include <QSlider>
#include <QTreeWidget>
#include <QSplitter>
#include "../translate/translation_page.h"
#include "../translate/translation_composer.h"
#include <QDropEvent>
#include <QMimeData>
#include <QTextEdit>
#include <leptonica/allheaders.h>

namespace {
class CaptureTestPanel final : public QWidget
{
public:
    explicit CaptureTestPanel(QColor color)
        : QWidget(nullptr, Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint), fill(color) {}
    const QColor fill;
protected:
    void paintEvent(QPaintEvent*) override { QPainter(this).fillRect(rect(), fill); }
};

class TestCursorProvider : public ICursorProvider {
public:
    QPoint position{80, 80};
    int reads = 0;
    void getPos(int& x, int& y) override { ++reads; x = position.x(); y = position.y(); }
    bool setPos(int x, int y) override { position = QPoint(x, y); return true; }
};

void settle(int milliseconds = 180)
{
    QElapsedTimer time;
    time.start();
    while (time.elapsed() < milliseconds) {
        QApplication::processEvents();
        QThread::msleep(5);
    }
}

void pressAndRelease(QWidget* widget, QPoint press, QPoint release)
{
    QMouseEvent down(QEvent::MouseButtonPress, press, widget->mapToGlobal(press),
                     Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(widget, &down);
    QMouseEvent up(QEvent::MouseButtonRelease, release, widget->mapToGlobal(release),
                   Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(widget, &up);
}
}

int runRegressionChecks(QApplication& app)
{
    if (app.arguments().contains("--ai-only")) {
        QStringList failures;
        checkAiProviders(failures);
        if (!failures.isEmpty()) qCritical().noquote() << failures.join('\n');
        else qInfo() << "AI provider checks passed";
        return failures.isEmpty() ? 0 : 1;
    }
    // 桌面回归仍默认执行。离屏任务只跳过真实抓屏、窗口枚举和全局热键。
    const bool desktop = !app.arguments().contains("--no-desktop");
    Settings settings(Settings::defaultsDict());
    settings.setPersistenceEnabled(false);
    NotifyManager notify;
    notify.setSettings(&settings);
    qInfo("regression: construct window");
    CaptureOptions captureOptions(&settings, &app);
    TrayIcon tray(&captureOptions);
    MainWindow window(&settings, &notify, &captureOptions);
    qInfo("regression: show window");
    notify.setDefaultParent(&window);
    window.show();
    settle();
    QStringList failures;
    auto check = [&](bool value, const QString& message) { if (!value) failures << message; };
    checkAiProviders(failures);
    check(QSslSocket::supportsSsl(), "no TLS backend available for AI and OCR downloads");
    check(QFile::exists(":/include/Font/ElaAwesome.ttf"), "embedded Ela icon font missing");
    const QString output = QDir::current().filePath("regression");
    QDir().mkpath(output);
    check(window.findChildren<QPushButton*>("homeToolCard").size() == 2 &&
          !window.property("tool.ocr").toString().isEmpty() &&
          !window.property("tool.translate").toString().isEmpty() &&
          window.findChildren<TranslationPage*>().size() == 1,
          "home must offer one unified translation page and offline OCR");
    window.grab().save(output + "/home.png");
    const auto buttons = window.findChildren<CaptureButton*>();
    check(buttons.size() == 3, "capture split buttons missing");
    auto* hideMain = captureOptions.hideAction();
    check(hideMain->isChecked() && tray.contextMenu()->actions().contains(hideMain),
          "tray does not share capture visibility");
    int homeCaptures = 0;
    QObject::connect(&window, &MainWindow::snipRequested, &window, [&] { ++homeCaptures; });
    for (auto* button : buttons) {
        auto* menu = button->menu();
        check(button->popupMode() == QToolButton::MenuButtonPopup && !button->icon().isNull()
              && button->findChildren<QAbstractButton*>().isEmpty(), "expected one split capture control");
        check(menu && menu->actions().contains(hideMain), "missing shared capture action");
        if (!button->isVisible() || !menu) continue;
        const QRect bounds(button->mapTo(&window, QPoint()), button->size());
        window.grab(bounds.adjusted(-8, -8, 8, 8)).save(output + "/capture-button.png");
        const auto text = button->rect().center();
        const QPoint icon(15, text.y());
        const QPoint arrow(button->width() - 20, text.y());

        // Ela 在松开后延迟展开菜单，showMenu() 会进入嵌套事件循环。
        int opened = 0;
        QTimer dismiss;
        dismiss.setSingleShot(true);
        QObject::connect(menu, &QMenu::aboutToShow, &dismiss, [&] { dismiss.start(200); });
        QObject::connect(&dismiss, &QTimer::timeout, menu, [&] {
            if (!menu->isVisible()) return;
            ++opened;
            menu->grab().save(output + "/capture-menu.png");
            menu->hide();
        });
        pressAndRelease(button, arrow, arrow);
        settle(350);
        check(opened == 1 && homeCaptures == 0, "arrow must open only the capture menu");
        pressAndRelease(button, text, arrow);
        pressAndRelease(button, arrow, text);
        settle();
        check(homeCaptures == 0 && opened == 1, "crossing capture regions triggered an action");
        pressAndRelease(button, icon, icon);
        pressAndRelease(button, text, text);
        check(homeCaptures == 2 && opened == 1, "icon and text must capture directly");
        menu->actions().first()->trigger();
        check(homeCaptures == 3, "capture menu action missing or duplicated");
        QKeyEvent down(QEvent::KeyPress, Qt::Key_Down, Qt::NoModifier);
        QApplication::sendEvent(button, &down);
        check(opened == 2 && homeCaptures == 3, "Down must open only the capture menu");
        QKeyEvent enter(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
        QApplication::sendEvent(button, &enter);
        check(homeCaptures == 4 && opened == 2, "Enter must capture directly");
    }
    check(homeCaptures > 0, "home capture button was not exercised");
    hideMain->trigger();
    check(!settings.hide_main_on_capture && !Settings(settings.toDict()).hide_main_on_capture,
          "capture preferences were not immediately persisted");
    const auto originalKey = settings.hotkey;
    settings.hotkey = "Ctrl+Alt+F9";
    captureOptions.refresh();
    for (auto* button : buttons) {
        auto* menu = button->menu();
        check(menu && button->toolTip().contains(settings.hotkey)
              && menu->actions().first()->text().contains(settings.hotkey)
              && button->toolTip().contains("保留主窗口") && !hideMain->isChecked(),
              "button hotkey or menu state stale");
    }
    check(tray.toolTip().contains(settings.hotkey) &&
          tray.contextMenu()->actions().first()->text().contains(settings.hotkey), "tray shortcut stale");
    settings.hotkey = originalKey;
    if (desktop) {
        SnipSession session(&settings);
        session.prepareWindows(&window);
        check(session.start(Capture::Destination::OcrPage), "main window capture did not start");
        const auto* provider = session.findChild<IWindowProvider*>();
        bool foundMain = false;
        if (provider) {
            for (const auto& item : provider->items())
                if (item.handle == static_cast<qintptr>(window.winId())) foundMain = true;
        }
        check(foundMain, "visible SnapLens main window missing from capture targets");
        session.close();
    }
    window.showSettings("general");
    settle(400);
    window.grab().save(output + "/settings.png");
    check(window.settingsView()->pageCount() == 8, "settings categories missing");
    if (desktop) checkPopupCapture(window, failures);
    checkSelectionRendering(failures);
    window.settingsView()->selectCategory("general");

    // 使用主窗口同款导航，保留搜索、折叠后跳转与主题视觉回归入口。
    auto* navigation = window.settingsView()->findChild<ElaNavigationBar*>();
    auto* tree = navigation ? navigation->findChild<ElaNavigationView*>() : nullptr;
    if (tree) {
        check(tree->isAnimated(), "settings tree expansion animation disabled");
        const auto group = tree->model()->index(1, 0);
        const auto groupKey = static_cast<ElaNavigationNode*>(group.internalPointer())->getNodeKey();
        const auto ocr = tree->model()->index(1, 0, group);
        const auto originalTheme = eTheme->getThemeMode();
        for (const auto theme : {ElaThemeType::Dark, ElaThemeType::Light}) {
            eTheme->setThemeMode(theme);
            window.settingsView()->selectCategory("ai");
            settle(300);
            const QPoint center = tree->visualRect(ocr).center();
            QMouseEvent hover(QEvent::MouseMove, center, tree->viewport()->mapToGlobal(center),
                              Qt::NoButton, Qt::NoButton, Qt::NoModifier);
            QApplication::sendEvent(tree->viewport(), &hover);
            settle(40);
            const QString suffix = theme == ElaThemeType::Dark ? "dark" : "light";
            window.grab(QRect(tree->mapTo(&window, QPoint()), tree->size())).save(output + "/sidebar-hover-" + suffix + ".png");
            window.settingsView()->selectCategory("ocr");
            settle(40);
            window.grab(QRect(tree->mapTo(&window, QPoint()), tree->size())).save(output + "/sidebar-selected-" + suffix + ".png");
        }
        eTheme->setThemeMode(originalTheme);
        navigation->collapseNode(groupKey);
        settle(60);
        window.grab(QRect(tree->mapTo(&window, QPoint()), tree->size())).save(output + "/sidebar-collapse-mid.png");
        settle(300);
        check(!tree->isExpanded(group), "settings group did not collapse");
        window.grab(QRect(tree->mapTo(&window, QPoint()), tree->size())).save(output + "/sidebar-collapsed.png");
        for (auto* edit : window.settingsView()->findChildren<QLineEdit*>()) {
            if (edit->placeholderText() != "搜索设置分类") continue;
            edit->setText("OCR");
            check(!tree->isRowHidden(ocr.row(), group) && tree->isRowHidden(0, {}),
                  "settings category search failed");
            edit->clear();
        }
        navigation->collapseNode(groupKey);
        settle(300);
        window.settingsView()->selectCategory("ocr");
        settle(300);
        const auto* model = qobject_cast<ElaNavigationModel*>(tree->model());
        check(tree->isExpanded(group) && model &&
                  model->getSelectedNode() == static_cast<ElaNavigationNode*>(ocr.internalPointer()),
              "category jump did not expand and select target");
        window.settingsView()->selectCategory("general");
    } else {
        check(false, "settings sidebar is not an ElaNavigationBar");
    }

    QMetaObject::invokeMethod(window.settingsView(), "onSave", Qt::DirectConnection);
    check(!window.settingsView()->findChild<ElaToggleSwitch*>("hideMainOnCapture")
          && !settings.hide_main_on_capture && !hideMain->isChecked()
          && tray.toolTip().contains(originalKey), "settings save overwrote capture preference or shortcut");
    hideMain->trigger();
    check(settings.hide_main_on_capture && hideMain->isChecked(), "tray and split actions out of sync");
    check(settings.app_mode == "translate", "saving settings lost startup mode data");
    check(settings.ai_ocr_langs.contains("eng"), "saving unrelated settings lost OCR language selection");
    for (auto* combo : window.settingsView()->findChildren<QComboBox*>()) {
        if (combo->findData("screenshot") >= 0) {
            combo->setCurrentIndex(combo->findData("screenshot"));
            QMetaObject::invokeMethod(window.settingsView(), "onSave", Qt::DirectConnection);
            check(settings.app_mode == "screenshot", "background startup preference was not saved");
            combo->setCurrentIndex(combo->findData("translate"));
            QMetaObject::invokeMethod(window.settingsView(), "onSave", Qt::DirectConnection);
        }
    }

    auto* provider = window.settingsView()->findChild<QComboBox*>("aiProviderCombo");
    auto* apiBase = window.settingsView()->findChild<QLineEdit*>("aiApiBaseEdit");
    auto* apiKey = window.settingsView()->findChild<QLineEdit*>("aiApiKeyEdit");
    auto* customModels = window.settingsView()->findChild<QLineEdit*>("aiCustomModelsEdit");
    auto* model = window.settingsView()->findChild<QComboBox*>("aiModelCombo");
    check(provider && apiBase && apiKey && customModels && model, "custom AI controls missing");
    if (provider && apiBase && apiKey && customModels && model) {
        provider->setCurrentIndex(provider->findData("custom"));
        apiBase->setText("http://127.0.0.1:5001/v1/");
        apiKey->clear();
        customModels->setText("local-a, local-b");
        model->setCurrentText("local-b");
        QMetaObject::invokeMethod(window.settingsView(), "onSave", Qt::DirectConnection);
        check(settings.ai.providers.first().type == "custom" && settings.ai.providers.first().base.endsWith("/v1/")
              && settings.ai.providers.first().model == "local-b" && settings.ai.providers.first().manualModels.contains("local-a"),
              "custom AI settings were not saved");
        provider->setCurrentIndex(provider->findData("deepseek"));
        provider->setCurrentIndex(provider->findData("custom"));
        check(apiBase->text().endsWith("/v1/") && model->currentText() == "local-b",
              "custom AI values were lost when switching providers");

        // 停止序列和流式用量保留在设置中，思考和档位由翻译页管理。
        // 并按服务商能力显隐。显隐判断需要 AI 页处于当前页，否则整页被判定为隐藏。
        window.settingsView()->selectCategory("ai");
        // 细粒度参数收在「高级设置」折叠区里，显隐断言前先展开。
        auto* advanced = window.settingsView()->findChild<SnapUi::AdvancedSection*>("aiAdvancedSection");
        check(advanced != nullptr, "AI advanced section is missing");
        check(advanced && !advanced->isExpanded(), "advanced section should be collapsed by default");
        if (advanced) {
            // 点击标题行应展开（整行热区，而非仅小箭头）。
            if (auto* header = advanced->findChild<QWidget*>("advancedHeader")) {
                QMouseEvent press(QEvent::MouseButtonPress, QPointF(20, 10),
                                  Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
                QMouseEvent release(QEvent::MouseButtonRelease, QPointF(20, 10),
                                    Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
                QApplication::sendEvent(header, &press);
                QApplication::sendEvent(header, &release);
                check(advanced->isExpanded(), "clicking the header should expand the section");
            }
            advanced->setExpanded(true);
            settle(180);
            auto sliders = advanced->findChildren<QSlider*>();
            check(sliders.size() == 4, "missing advanced sampling sliders");
            int lastBottom = -1;
            for (auto* slider : sliders) {
                QStyleOptionSlider option;
                option.initFrom(slider);
                option.orientation = Qt::Horizontal;
                option.minimum = slider->minimum();
                option.maximum = slider->maximum();
                for (int value : {option.minimum, (option.minimum + option.maximum) / 2, option.maximum}) {
                    option.sliderPosition = value;
                    auto rect = [&](QStyle::SubControl part) {
                        return slider->style()->subControlRect(QStyle::CC_Slider, &option, part, slider);
                    };
                    auto handle = rect(QStyle::SC_SliderHandle);
                    check(handle.center().y() == rect(QStyle::SC_SliderGroove).center().y()
                          && slider->rect().contains(handle), "slider thumb misaligned or clipped");
                }
                const int prior = slider->value();
                const bool enabled = slider->isEnabled();
                slider->setEnabled(true);
                slider->setValue(option.minimum);
                const auto middle = slider->rect().center();
                QMouseEvent click(QEvent::MouseButtonPress, middle, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
                QMouseEvent up(QEvent::MouseButtonRelease, middle, Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
                QApplication::sendEvent(slider, &click);
                QApplication::sendEvent(slider, &up);
                option.sliderPosition = slider->value();
                const auto actual = slider->style()->subControlRect(QStyle::CC_Slider, &option,
                                                                    QStyle::SC_SliderHandle, slider);
                check(qAbs(actual.center().x() - middle.x()) <= 1,
                      "slider thumb did not land at the clicked pixel");
                slider->setValue(prior);
                slider->setEnabled(enabled);
                auto* row = slider->parentWidget();
                while (row && !qobject_cast<SnapUi::SettingsCard*>(row)) row = row->parentWidget();
                if (row && row->isVisible()) {
                    check(lastBottom < 0 || row->y() - lastBottom >= 5, "advanced cards touch");
                    lastBottom = row->geometry().bottom();
                }
            }
            for (auto* scroll : window.settingsView()->findChildren<QScrollArea*>()) {
                if (!scroll->isAncestorOf(advanced)) continue;
                auto* bar = scroll->verticalScrollBar();
                bar->setValue(advanced->mapTo(scroll->widget(), QPoint()).y());
                settle(3200); // 等待前面连续保存设置的提示消失，避免挡住滑块快照。
                const auto origin = advanced->mapTo(&window, QPoint());
                window.grab(QRect(origin, QSize(advanced->width(), 470))).save(output + "/advanced-sliders.png");
                bar->setValue(0);
                break;
            }
        }
        auto* doSample = window.settingsView()->findChild<QComboBox*>("aiDoSampleCombo");
        auto* thinking = window.settingsView()->findChild<QComboBox*>("aiThinkingCombo");
        auto* effort = window.settingsView()->findChild<QComboBox*>("aiEffortCombo");
        auto* stop = window.settingsView()->findChild<QPlainTextEdit*>("aiStopEdit");
        auto* streamUsage = window.settingsView()->findChild<ElaToggleSwitch*>("aiStreamUsageToggle");
        check(!thinking && !effort, "settings still expose duplicate thinking controls");
        check(doSample && stop && streamUsage, "AI parameter controls missing");
        if (doSample && stop && streamUsage) {
            provider->setCurrentIndex(provider->findData("deepseek"));
            stop->setPlainText("END\n###\n\nSTOP");
            streamUsage->setIsToggled(false);
            QMetaObject::invokeMethod(window.settingsView(), "onSave", Qt::DirectConnection);
            const auto savedOptions = AiRequestOptions::fromSettings(settings);
            check(savedOptions.stop == QStringList{"END", "###", "STOP"}, "stop sequences were not normalized");
            check(!savedOptions.streamUsage, "stream usage toggle was not saved");

            // 新模型默认自动；同一端点/模型恢复自己的高级参数。
            auto* sendTemp = window.settingsView()->findChild<QCheckBox*>("aiSend_temperature");
            auto* extra = window.settingsView()->findChild<QPlainTextEdit*>("aiExtraBody");
            check(sendTemp && extra, "optional parameter controls missing");
            if (sendTemp && extra) {
                sendTemp->setChecked(true);
                extra->setPlainText(R"({"provider_extension":{"mode":"custom"}})");
                const QString firstModel = model->currentText();
                model->setCurrentText("unlisted-model");
                check(!sendTemp->isChecked() && extra->toPlainText().isEmpty(), "new model inherited parameters");
                model->setCurrentText(firstModel);
                check(sendTemp->isChecked()
                      && extra->toPlainText().contains("provider_extension"),
                      "model profile did not restore explicit options");
                QMetaObject::invokeMethod(window.settingsView(), "onSave", Qt::DirectConnection);
                QMetaObject::invokeMethod(window.settingsView(), "onRevert", Qt::DirectConnection);
                check(sendTemp->isChecked(),
                      "model profile did not survive save/reload");
                check(AiRequestOptions::fromSettings(settings).enabledParameters.contains("temperature"),
                      "runtime snapshot did not use saved profile");
                Settings otherEndpoint(settings.toDict());
                otherEndpoint.ai.providers.first().base = "http://different.invalid/v1";
                check(AiRequestOptions::fromSettings(otherEndpoint).enabledParameters.isEmpty(),
                      "runtime snapshot leaked profile to another endpoint");
                Settings sameEndpoint(settings.toDict());
                sameEndpoint.ai.providers.first().base += '/';
                check(AiRequestOptions::fromSettings(sameEndpoint).enabledParameters.contains("temperature"),
                      "trailing slash changed profile identity");
                settle();
                window.grab().save(output + "/ai-parameters.png");
                for (auto* scroll : window.settingsView()->findChildren<QScrollArea*>()) {
                    if (!scroll->isAncestorOf(extra)) continue;
                    scroll->ensureWidgetVisible(extra);
                    settle();
                    window.grab().save(output + "/ai-parameters-advanced.png");
                    break;
                }
                model->setCurrentText("unlisted-model");
                check(!sendTemp->isChecked(), "saved new model is not automatic");
                model->setCurrentText(firstModel);
            }
            provider->setCurrentIndex(provider->findData("custom"));
        }
    }

    int dialogs = 0;
    QTimer cancelTimer;
    QObject::connect(&cancelTimer, &QTimer::timeout, &window, [&] {
        if (auto* dialog = qobject_cast<CloseDialog*>(QApplication::activeModalWidget())) {
            ++dialogs;
            dialog->grab().save(output + "/close.png");
            check(dialog->width() <= 360 && dialog->height() <= 196,
                  "close dialog exceeds compact layout");
            dialog->reject();
        }
    });
    cancelTimer.start(30);
    auto* bar = window.findChild<ElaAppBar*>(QString(), Qt::FindDirectChildrenOnly);
    check(bar != nullptr, "main app bar missing");
    if (bar) {
        for (auto* button : bar->findChildren<ElaIconButton*>()) {
            if (button->getAwesome() == ElaIconType::Xmark) {
                button->click();
                break;
            }
        }
    }
    settle(500);
    check(dialogs == 1, "titlebar cancel must show exactly one dialog");
    check(window.isVisible(), "cancel hid the main window");
    window.close();
    settle(400);
    check(dialogs == 2, "native close must show one more dialog");
    cancelTimer.stop();

    int quitCount = 0;
    QObject::connect(&window, &MainWindow::quitRequested, &window, [&] { ++quitCount; });
    settings.close_to_tray = false;
    window.close();
    settle();
    check(quitCount == 1, "exit must dispatch once without another dialog");
    settings.close_to_tray = true;
    window.close();
    settle();
    if (QSystemTrayIcon::isSystemTrayAvailable()) check(!window.isVisible(), "tray close did not hide window");
    check(quitCount == 1, "tray close requested exit");

    // Saving into an invalid directory must report failure without replacing a file.
    QTemporaryDir temp;
    Settings disk(Settings::defaultsDict());
    QFile blocker(temp.filePath("file"));
    check(blocker.open(QIODevice::WriteOnly), "cannot create persistence test fixture");
    blocker.write("unchanged");
    blocker.close();
    disk.config_dir = blocker.fileName() + "/invalid";
    check(!disk.save(), "failed settings save reported success");

    // 使用未绑定的功能键测试热键注册、冲突、注销和重新注册。
    if (desktop) {
        Win32HotkeyProvider first, second;
        check(!first.start("Ctrl+X, Ctrl+Y"), "multi-stroke global shortcut accepted");
        const QString key = "Ctrl+Alt+Shift+F23";
        check(first.start(key), "global hotkey registration failed");
        check(!second.start(key), "duplicate global hotkey registered");
        int activations = 0;
        QObject::connect(&first, &IHotkeyProvider::triggered, &first, [&] { ++activations; });
        auto dispatch = [&] {
            PostMessageW(first.registrationWindow(), WM_HOTKEY, first.registrationId(),
                         MAKELPARAM(MOD_CONTROL | MOD_ALT | MOD_SHIFT, VK_F23));
            settle(40);
        };
        dispatch();
        check(activations == 1, "WM_HOTKEY was not dispatched by the GUI event loop");
        first.stop();
        dispatch();
        check(activations == 1, "unregistered hotkey still received events");
        check(second.start(key), "released hotkey still occupied");
    }
    ScreenShot shot;
    shot.pixmap = QPixmap(200, 100);
    shot.pixmap.fill(Qt::white);
    shot.devicePixelRatio = 2.0;
    check(CapturedDesktop::crop(shot, QRect(500, 500, 10, 10)).isNull(), "out-of-bounds crop exposed entire screen");
    check(CapturedDesktop::crop(shot, QRect(0, 0, 20, 10)).size() == QSize(40, 20), "high DPI crop dimensions incorrect");

    {
        ScreenShot left;
        left.geometry = QRect(-1200, -200, 800, 600);
        left.devicePixelRatio = 1.5;
        left.pixmap = QPixmap(1200, 900);
        left.pixmap.fill(Qt::white);
        left.pixmap.setDevicePixelRatio(1.5);
        check(left.physicalOrigin() == QPointF(-1200, -200), "negative desktop origin lost");
        WindowInfo windowInfo;
        windowInfo.rect = QRect(-1170, -170, 300, 150);
        Settings defaults(Settings::defaultsDict());
        SnipOverlay overlay(left, {windowInfo}, nullptr, &defaults);
        QRect selected;
        QObject::connect(&overlay, &SnipOverlay::regionSelected, &overlay,
                         [&](SnipOverlay*, QRect rect) { selected = rect; });
        auto mouse = [&](QEvent::Type type, QPointF pos) {
            QMouseEvent event(type, pos, pos, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
            QApplication::sendEvent(&overlay, &event);
        };
        mouse(QEvent::MouseButtonPress, {40, 35});
        mouse(QEvent::MouseButtonRelease, {40, 35});
        check(selected == QRect(20, 20, 200, 100), "click without mouse move missed the window on a left screen");
        for (const auto& start : {QPoint(110, 110), QPoint(60, 60), QPoint(110, 60), QPoint(60, 110)}) {
            overlay.clearSelection();
            selected = {};
            mouse(QEvent::MouseButtonPress, start);
            mouse(QEvent::MouseButtonRelease, QPoint(170, 170) - start);
            check(selected == QRect(60, 60, 51, 51), "drag bounds differ by direction");
        }
        check(CapturedDesktop::crop(left, QRect(-5, -5, 15, 15)).size() == QSize(15, 15),
              "fractional DPI crop was not clipped to screen");
        ZoomableView view;
        view.setPixmap(left.pixmap);
        check(view.sceneRect().size() == QSizeF(800, 600), "preview used physical instead of logical bounds");
        QPointer<PinWindow> pin = new PinWindow(left.pixmap, {});
        pin->show();
        const auto size = pin->size();
        QWheelEvent wheel({100, 100}, {100, 100}, {}, {0, 120}, Qt::NoButton, Qt::NoModifier,
                          Qt::NoScrollPhase, false);
        QApplication::sendEvent(pin, &wheel);
        check(pin->width() > size.width(), "pin wheel zoom failed");
        QKeyEvent escape(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
        QApplication::sendEvent(pin, &escape);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        check(!pin, "pin close did not release window");
    }
    {
        Settings defaults(Settings::defaultsDict());
        check(defaults.coord_label_bg_alpha == 67 && defaults.cursor_keyboard_enabled
              && defaults.cursor_keyboard_mode == "arrows", "keyboard cursor defaults incorrect");
        for (qreal scale : {1.0, 1.25, 1.5, 2.0}) {
            for (const QString& mode : {QString("arrows"), QString("wasd"), QString("both")}) {
                TestCursorProvider cursor;
                Settings config(Settings::defaultsDict());
                config.cursor_keyboard_mode = mode;
                ScreenShot fixture;
                fixture.geometry = QRect(0, 0, 640, 480);
                fixture.devicePixelRatio = scale;
                QImage pixels(qRound(640 * scale), qRound(480 * scale), QImage::Format_RGB32);
                pixels.fill(Qt::white);
                pixels.setPixelColor(81, 80, QColor(17, 34, 51));
                fixture.pixmap = QPixmap::fromImage(pixels);
                SnipOverlay overlay(fixture, {}, &cursor, &config);
                auto press = [&](int code, Qt::KeyboardModifiers mods = Qt::NoModifier, bool repeat = false) {
                    QKeyEvent event(QEvent::KeyPress, code, mods, {}, repeat);
                    QApplication::sendEvent(&overlay, &event);
                };
                const int right = mode == "wasd" ? Qt::Key_D : Qt::Key_Right;
                press(right);
                check(cursor.position == QPoint(81, 80), "cursor did not move one physical pixel");
                const int reads = cursor.reads;
                overlay.setAttribute(Qt::WA_UnderMouse);
                QImage frame(pixels.size(), QImage::Format_RGB32);
                frame.setDevicePixelRatio(scale);
                overlay.render(&frame);
                check(cursor.reads == reads, "painting queried the cursor again instead of using one position");
                if (scale == 1.5 && mode == "both") {
                    QString copiedColor;
                    QObject::connect(&overlay, &SnipOverlay::copyColorRequested, &overlay,
                                     [&](const QString& text) { copiedColor = text; });
                    press(Qt::Key_C);
                    settle(80);
                    check(copiedColor == "rgb(17, 34, 51)",
                          "color sampling rounded away a single physical pixel at 150 percent DPI");
                    overlay.setAttribute(Qt::WA_UnderMouse, true);
                    overlay.grab().save(output + "/cursor-keyboard-150-percent.png");
                    settle(30);
                }
                press(right, Qt::NoModifier, true);
                press(right, Qt::ControlModifier);
                check(cursor.position == QPoint(81, 80), "repeat or modified key moved cursor");
                if (mode != "both") {
                    press(mode == "wasd" ? Qt::Key_Right : Qt::Key_D);
                    check(cursor.position == QPoint(81, 80), "disabled cursor key group still active");
                }
                if (mode == "both") {
                    press(Qt::Key_A);
                    check(cursor.position == QPoint(80, 80), "WASD failed in both mode");
                    press(Qt::Key_Right);
                }
                press(mode == "wasd" ? Qt::Key_W : Qt::Key_Up);
                press(mode == "wasd" ? Qt::Key_A : Qt::Key_Left);
                press(mode == "wasd" ? Qt::Key_S : Qt::Key_Down);
                check(cursor.position == QPoint(80, 80), "cursor directional round trip failed");
                config.cursor_keyboard_enabled = false;
                SnipOverlay disabled(fixture, {}, &cursor, &config);
                QKeyEvent event(QEvent::KeyPress, right, Qt::NoModifier);
                QApplication::sendEvent(&disabled, &event);
                check(cursor.position == QPoint(80, 80), "disabled keyboard movement still moved cursor");
            }
        }
        auto* mode = window.settingsView()->findChild<QComboBox*>("cursorKeyboardMode");
        auto* enabled = window.settingsView()->findChild<ElaToggleSwitch*>("cursorKeyboardEnabled");
        check(mode && enabled, "keyboard cursor settings missing");
        if (mode && enabled) {
            mode->setCurrentIndex(2);
            enabled->setIsToggled(false);
            QMetaObject::invokeMethod(window.settingsView(), "onSave", Qt::DirectConnection);
            Settings restored(settings.toDict());
            check(!restored.cursor_keyboard_enabled && restored.cursor_keyboard_mode == "both",
                  "keyboard cursor preferences did not persist");
            mode->setCurrentIndex(0);
            QMetaObject::invokeMethod(window.settingsView(), "onRevert", Qt::DirectConnection);
            check(mode->currentIndex() == 2 && !mode->isEnabled(), "keyboard cursor preferences did not reload");
        }
    }

    {
        ScreenShot colorShot;
        colorShot.geometry = QRect(0, 0, 800, 600);
        colorShot.pixmap = QPixmap(800, 600);
        colorShot.pixmap.fill(QColor(26, 43, 60));
        Settings colorSettings(Settings::defaultsDict());
        colorSettings.copy_color_key = "Alt+C";
        SnipOverlay overlay(colorShot, {}, nullptr, &colorSettings);
        QString copiedColor;
        QObject::connect(&overlay, &SnipOverlay::copyColorRequested, &overlay,
                         [&](const QString& text) { copiedColor = text; });
        auto key = [&](QEvent::Type type, int code, Qt::KeyboardModifiers modifiers, bool repeat = false) {
            QKeyEvent event(type, code, modifiers, {}, repeat);
            QApplication::sendEvent(&overlay, &event);
            settle(30);
        };
        key(QEvent::KeyPress, Qt::Key_C, Qt::AltModifier);
        check(copiedColor == "rgb(26, 43, 60)", "custom color copy shortcut failed");
        key(QEvent::KeyPress, Qt::Key_Shift, Qt::ShiftModifier);
        key(QEvent::KeyRelease, Qt::Key_Shift, Qt::NoModifier);
        key(QEvent::KeyPress, Qt::Key_C, Qt::AltModifier);
        check(copiedColor == "#1a2b3c", "Shift did not switch copied color to Hex");
        key(QEvent::KeyPress, Qt::Key_Shift, Qt::ShiftModifier);
        key(QEvent::KeyPress, Qt::Key_C, Qt::ShiftModifier);
        key(QEvent::KeyRelease, Qt::Key_Shift, Qt::NoModifier);
        key(QEvent::KeyPress, Qt::Key_C, Qt::AltModifier);
        check(copiedColor == "#1a2b3c", "Shift chord unexpectedly toggled color format");
        key(QEvent::KeyPress, Qt::Key_Shift, Qt::ShiftModifier);
        key(QEvent::KeyRelease, Qt::Key_Shift, Qt::NoModifier, true);
        key(QEvent::KeyPress, Qt::Key_Shift, Qt::ShiftModifier, true);
        key(QEvent::KeyRelease, Qt::Key_Shift, Qt::NoModifier);
        key(QEvent::KeyPress, Qt::Key_C, Qt::AltModifier);
        check(copiedColor == "rgb(26, 43, 60)", "Shift auto-repeat toggled more than once");
        overlay.setAttribute(Qt::WA_UnderMouse, true);
        overlay.grab().save(output + "/color-label-rgb.png");
        key(QEvent::KeyPress, Qt::Key_Shift, Qt::ShiftModifier);
        key(QEvent::KeyRelease, Qt::Key_Shift, Qt::NoModifier);
        overlay.grab().save(output + "/color-label-hex.png");
        check(colorSettings.color_format == "rgb", "temporary color format switch changed saved default");
        check(colorSettings.color_label_bg_alpha == 67 && colorSettings.color_swatch_enabled,
              "color label defaults must use 67 percent opacity and show swatch");
        colorSettings.color_format_key = "F2";
        SnipOverlay customOverlay(colorShot, {}, nullptr, &colorSettings);
        QObject::connect(&customOverlay, &SnipOverlay::copyColorRequested, &customOverlay,
                         [&](const QString& text) { copiedColor = text; });
        QKeyEvent customToggle(QEvent::KeyPress, Qt::Key_F2, Qt::NoModifier);
        QApplication::sendEvent(&customOverlay, &customToggle);
        QKeyEvent copyColor(QEvent::KeyPress, Qt::Key_C, Qt::AltModifier);
        QApplication::sendEvent(&customOverlay, &copyColor);
        settle(80);
        check(copiedColor == "#1a2b3c", "custom color format shortcut failed: " + copiedColor);
        QKeyEvent oldShiftPress(QEvent::KeyPress, Qt::Key_Shift, Qt::ShiftModifier);
        QKeyEvent oldShiftRelease(QEvent::KeyRelease, Qt::Key_Shift, Qt::NoModifier);
        QApplication::sendEvent(&customOverlay, &oldShiftPress);
        QApplication::sendEvent(&customOverlay, &oldShiftRelease);
        settle(30);
        QApplication::sendEvent(&customOverlay, &copyColor);
        settle(80);
        check(copiedColor == "#1a2b3c", "replaced Shift shortcut still toggles format: " + copiedColor);
        for (double zoom : {4.0, 7.0, 9.5, 10.0}) {
            for (bool swatch : {true, false}) {
                colorSettings.magnifier_zoom = zoom;
                colorSettings.color_swatch_enabled = swatch;
                SnipOverlay preview(colorShot, {}, nullptr, &colorSettings);
                preview.setAttribute(Qt::WA_UnderMouse, true);
                preview.grab().save(output + QString("/color-layout-%1-%2.png").arg(zoom).arg(swatch));
            }
        }
        auto* mode = window.settingsView()->findChild<QComboBox*>("colorFormatKeyMode");
        auto* formatEdit = window.settingsView()->findChild<QKeySequenceEdit*>("colorFormatKeyEdit");
        check(mode && formatEdit, "color format shortcut settings missing");
        if (mode && formatEdit) {
            mode->setCurrentIndex(1);
            formatEdit->setKeySequence(QKeySequence("F2"));
            QMetaObject::invokeMethod(window.settingsView(), "onSave", Qt::DirectConnection);
            check(Settings(settings.toDict()).color_format_key == "F2", "custom color shortcut was not saved");
            mode->setCurrentIndex(0);
            QMetaObject::invokeMethod(window.settingsView(), "onRevert", Qt::DirectConnection);
            check(mode->currentIndex() == 1 && formatEdit->keySequence() == QKeySequence("F2"),
                  "custom color shortcut was not restored");
        }
    }

    if (desktop) {
        // 比较实际抓屏像素，半透明的退场动画也会令检查失败。
        CaptureTestPanel background(QColor(0x1f, 0x57, 0xdd));
        CaptureTestPanel cover(QColor(0xdd, 0x57, 0x1f));
        const auto center = app.primaryScreen()->availableGeometry().center();
        background.setGeometry(QRect(center - QPoint(100, 80), QSize(200, 160)));
        cover.setGeometry(QRect(center - QPoint(65, 45), QSize(130, 90)));
        background.show();
        cover.show();
        cover.raise();
        settle(300);
        Settings options(Settings::defaultsDict());
        for (bool hide : {false, true}) {
            options.hide_main_on_capture = hide;
            SnipSession session(&options);
            session.prepareWindows(&cover);
            check(session.start(), "visibility capture failed");
            check(cover.isVisible() != hide, "capture did not honor window visibility");
            QColor sampled;
            for (auto* widget : QApplication::topLevelWidgets()) {
                auto* overlay = qobject_cast<SnipOverlay*>(widget);
                if (!overlay || !overlay->isVisible() || overlay->shot().screen != app.primaryScreen()) continue;
                const auto& screenShot = overlay->shot();
                const auto point = screenShot.pixelRect(QRect(center - screenShot.geometry.topLeft(), QSize(1, 1))).center();
                sampled = screenShot.pixmap.copy(QRect(point, QSize(1, 1))).toImage().pixelColor(0, 0);

                // 同一进程的两个窗口重叠。单击应选中实际可见的顶层窗口，隐藏后命中下一层。
                QRect selected;
                const auto connection = QObject::connect(overlay, &SnipOverlay::regionSelected, &session,
                    [&](SnipOverlay*, QRect rect) { selected = rect; });
                const QPoint click = center - screenShot.geometry.topLeft();
                pressAndRelease(overlay, click, click);
                QObject::disconnect(connection);
                const QRect expected = (hide ? background : cover).geometry().translated(-screenShot.geometry.topLeft());
                // 非整数缩放下，物理边界换算为逻辑选区会向外取整。
                check(expected.adjusted(-1, -1, 1, 1).contains(selected)
                      && selected.contains(expected.adjusted(1, 1, -1, -1)),
                      hide ? "click missed the window beneath hidden SnapLens" : "click missed the visible SnapLens window");
            }
            const auto expectedColor = (hide ? background : cover).fill;
            check(sampled == expectedColor, QString("capture visibility (hide=%1): expected %2, got %3")
                  .arg(hide).arg(expectedColor.name(), sampled.name()));
            session.close();
            check(cover.isVisible(), "capture cancel did not restore window");
            settle(200);
        }
        cover.hide();
        SnipSession session(&options);
        session.prepareWindows(&cover);
        session.start();
        session.close();
        check(!cover.isVisible(), "capture unexpectedly showed hidden window");
        settle();
    }

    if (desktop) {
        for (bool pick : {false, true}) {
            SnipSession session(&settings);
            int finished = 0;
            QObject::connect(&session, &SnipSession::finished, &window, [&] { ++finished; });
            QPixmap copied;
            QObject::connect(&session, &SnipSession::outputRequested, &window,
                             [&](const QPixmap& image, Capture::Actions actions) {
                                 if (actions == Capture::Action::Copy) copied = image;
                             });
            QPixmap picked;
            QObject::connect(&session, &SnipSession::imagePicked, &window,
                             [&](const QPixmap& image) { picked = image; });
            check(session.start(pick ? Capture::Destination::TranslationPage : Capture::Destination::Standard),
                  "screen capture session could not start");
            auto* overlay = qobject_cast<SnipOverlay*>(QWidget::keyboardGrabber());
            if (overlay) {
                const QRect region(30, 40, 120, 80);
                const auto expected = overlay->shot().pixelRect(region).size();
                QMouseEvent press(QEvent::MouseButtonPress, region.topLeft(), region.topLeft(),
                                  Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
                QMouseEvent release(QEvent::MouseButtonRelease, region.bottomRight(), region.bottomRight(),
                                    Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
                QKeyEvent copy(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
                QApplication::sendEvent(overlay, &press);
                QApplication::sendEvent(overlay, &release);
                QApplication::sendEvent(overlay, &copy);
                check((pick ? picked : copied).size() == expected, "desktop action cropped wrong pixels");
                check((pick ? copied : picked).isNull(), "page capture and clipboard actions overlapped");
            }
            check(!(pick ? picked : copied).isNull() && finished == 1, "capture did not finish session");
            session.close();
            session.close();
            check(finished == 1, "capture close must finish exactly once");
        }
    }

    // Exercise both encoder and decoder with the OCR SDK linked into this process.
    for (const auto& format : {"PNG", "JPG", "BMP"}) {
        const QString file = temp.filePath(QString("image.%1").arg(QString::fromLatin1(format).toLower()));
        check(shot.pixmap.save(file, format), QString("image save failed: %1").arg(format));
        check(QImage(file).size() == shot.pixmap.size(), QString("image read failed: %1").arg(format));
    }

    // Crossing the Qt / Leptonica boundary catches ABI mismatches on either side.
    QFile jpegFixture(temp.filePath("image.jpg"));
    check(jpegFixture.open(QIODevice::ReadOnly), "cannot read JPEG fixture");
    const QByteArray jpegBytes = jpegFixture.readAll();
    PIX* leptImage = pixReadMemJpeg(reinterpret_cast<const l_uint8*>(jpegBytes.constData()),
                                  size_t(jpegBytes.size()), 0, 1, nullptr, 0);
    check(leptImage != nullptr, "Leptonica cannot decode Qt JPEG (possible ABI mismatch)");
    if (leptImage) {
        l_uint8* encoded = nullptr;
        size_t encodedSize = 0;
        const int result = pixWriteMemJpeg(&encoded, &encodedSize, leptImage, 90, 1);
        check(result == 0 && encoded != nullptr, "Leptonica JPEG encoding failed");
        if (encoded) {
            const QImage decoded = QImage::fromData(encoded, int(encodedSize), "JPG");
            check(decoded.size() == shot.pixmap.size(), "Qt cannot decode Leptonica progressive JPEG");
            lept_free(encoded);
        }
        pixDestroy(&leptImage);
    }

    QTcpServer server;
    check(server.listen(QHostAddress::LocalHost), "mock HTTP server could not listen");
    QByteArray payload = R"({"choices":[{"message":{"content":"hello","reasoning_content":"reason"}}]})";
    int status = 200;
    bool stall = false;
    int responseDelayMs = 0;
    QList<QByteArray> pacedChunks;
    const int chunkIntervalMs = 650;
    QByteArray lastRequest;
    QObject::connect(&server, &QTcpServer::newConnection, &window, [&] {
        while (auto* socket = server.nextPendingConnection()) {
            QObject::connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
            QObject::connect(socket, &QTcpSocket::readyRead, socket, [&, socket] {
                auto request = socket->property("request").toByteArray() + socket->readAll();
                socket->setProperty("request", request);
                const auto end = request.indexOf("\r\n\r\n");
                if (end < 0) return;
                int length = 0;
                for (const auto& line : request.left(end).toLower().split('\n'))
                    if (line.startsWith("content-length:")) length = line.mid(15).trimmed().toInt();
                if (request.size() < end + 4 + length) return;
                lastRequest = request;
                if (socket->property("sent").toBool() || stall) return;
                socket->setProperty("sent", true);
                QByteArray response = payload;
                if (!pacedChunks.isEmpty()) {
                    response.clear();
                    for (const auto& chunk : pacedChunks) response += chunk;
                }
                const QByteArray header = "HTTP/1.1 " + QByteArray::number(status)
                    + " Test\r\nContent-Type: application/json\r\nContent-Length: "
                    + QByteArray::number(response.size()) + "\r\nConnection: close\r\n\r\n";
                if (!pacedChunks.isEmpty()) {
                    socket->write(header);
                    for (int i = 0; i < pacedChunks.size(); ++i) {
                        const auto chunk = pacedChunks[i];
                        const bool last = i == pacedChunks.size() - 1;
                        QTimer::singleShot((i + 1) * chunkIntervalMs, socket, [socket, chunk, last] {
                            socket->write(chunk);
                            if (last) socket->disconnectFromHost();
                        });
                    }
                } else {
                    QTimer::singleShot(responseDelayMs, socket, [socket, header, response] {
                        socket->write(header + response);
                        socket->disconnectFromHost();
                    });
                }
            });
        }
    });
    const QString base = QString("http://127.0.0.1:%1/v1").arg(server.serverPort());
    // 同一网关下切换账号，旧响应既不能占用新账号的按钮，也不能覆盖新账号的缓存。
    {
        const auto originalPayload = payload;
        Settings catalog({{"ai_provider", "custom"}, {"ai_api_base", base},
                          {"ai_api_key", "fixture-a"}, {"ai_model", "same"}});
        catalog.setPersistenceEnabled(false);
        SettingsView editor(&catalog, nullptr);
        auto* test = editor.findChild<QPushButton*>("aiTestConnection");
        auto* fetch = editor.findChild<QPushButton*>("aiFetchModels");
        auto* copy = editor.findChild<QPushButton*>("aiCopyProvider");
        auto* key = editor.findChild<QLineEdit*>("aiApiKeyEdit");
        if (test && fetch && copy && key) {
            payload = R"({"data":[{"id":"old-response"}]})";
            responseDelayMs = 450;
            lastRequest.clear();
            fetch->click();
            settle(120);
            check(!test->isEnabled() && lastRequest.contains("Bearer fixture-a"), "first fetch did not start");
            copy->click();
            key->setText("fixture-b");
            check(test->isEnabled(), "old fetch blocked second account");
            payload = R"({"data":[{"id":"test-only"}]})";
            responseDelayMs = 0;
            test->click();
            settle(120);
            check(lastRequest.contains("Bearer fixture-b") && lastRequest.startsWith("GET /v1/models"),
                  "connection test used wrong credentials or endpoint");
            payload = R"({"data":[{"id":"new-response"}]})";
            fetch->click();
            settle(500);
            QMetaObject::invokeMethod(&editor, "onSave", Qt::DirectConnection);
            const auto items = catalog.ai.providers.last().models();
            check(catalog.ai.providers.size() == 2 && items.contains("new-response")
                  && !items.contains("old-response") && !items.contains("test-only")
                  && catalog.ai.providers.first().metadata.isEmpty(), "stale fetch crossed account boundary");
        } else failures << "connection test controls missing";
        payload = originalPayload;
        lastRequest.clear();
    }
    ApiClient api;
    const QJsonArray messages{QJsonObject{{"role", "user"}, {"content", "fixture"}}};
    auto makeParams = [&](const QString& key, const QString& url,
                          const QString& provider = QStringLiteral("custom")) {
        ApiClient::ChatParams params;
        params.apiKey = key;
        params.apiBase = url;
        params.model = QStringLiteral("fixture-model");
        params.provider = provider;
        params.messages = messages;
        params.timeoutSecs = 2;
        return params;
    };
    auto chat = api.chatCreate(makeParams("fixture-key", base));
    check(chat.errorCode == 0 && chat.content == "hello" && chat.thinking == "reason", "JSON chat response failed: " + chat.errorMsg);
    chat = api.chatCreate(makeParams({}, base + '/'));
    check(chat.errorCode == 0 && chat.content == "hello", "custom local endpoint without key failed: " + chat.errorMsg);
    check(lastRequest.startsWith("POST /v1/chat/completions HTTP/")
          && !lastRequest.toLower().contains("authorization:"), "custom URL or optional auth header was incorrect");
    {
        const auto upstream = ModelCapabilities::suggestions(
            QJsonObject{{"architecture", QJsonObject{{"input_modalities", QJsonArray{"text", "image"}}}}},
            base, "image-fixture");
        check(upstream.imageInput == true && upstream.imageSource == ModelCapabilities::Source::Upstream,
              "model image metadata ignored");
        const auto openai = getProviderConfig("openai").apiBase;
        check(ModelCapabilities::suggestions({}, openai, "gpt-4o-mini").imageInput == true
              && !ModelCapabilities::suggestions({}, base, "gpt-4o-mini").imageInput.has_value(),
              "documented vision fallback escaped official endpoint");
        const QJsonObject textOnly{{"input_modalities", QJsonArray{"text"}}};
        check(ModelCapabilities::suggestions(textOnly, openai, "gpt-4o-mini").imageInput == false,
              "explicit text-only upstream capability ignored");
        Settings local(Settings::defaultsDict());
        local.setPersistenceEnabled(false);
        local.ai.providers.first().type = "custom";
        local.ai.providers.first().base = base;
        local.ai.providers.first().model = "image-fixture";
        local.ai_prefer_image = true;
        local.ocr_tessdata_dir = temp.filePath("missing");
        local.ai_ocr_langs.clear();
        local.ai_stream_thinking = false;
        const auto ai = AiRequestOptions::fromSettings(local);
        check(ai.isConfigured() && Settings(local.toDict()).ai_prefer_image,
              "keyless vision configuration or persistence failed");
        QImage source(420, 240, QImage::Format_RGB32);
        for (int y = 0; y < source.height(); ++y)
            for (int x = 0; x < source.width(); ++x)
                source.setPixelColor(x, y, QColor((x*y)%256, (x+y)%256, (x*x+y*y)%256));
        lastRequest.clear();
        TranslateWindow vision(QPixmap::fromImage(source), &local, true);
        vision.show();
        settle();
        auto* input = vision.findChild<QComboBox*>("screenshotInput");
        auto* send = vision.findChild<QPushButton*>("startTranslation");
        check(send && input && input->currentIndex() == 1 && !vision.isBusy() && lastRequest.isEmpty(),
              "screenshot sent without explicit confirmation or image option unavailable");
        local.ai.providers.first().model = "new-model";
        if (send) send->click();
        check(!vision.isBusy() && lastRequest.isEmpty(), "sent image after external model change");
        if (send) send->click();
        QElapsedTimer deadline;
        deadline.start();
        while (vision.isBusy() && deadline.elapsed() < 5000) settle(20);
        settle(600);
        const auto wire = QJsonDocument::fromJson(lastRequest.mid(lastRequest.indexOf("\r\n\r\n") + 4)).object();
        const auto visionMessages = wire.value("messages").toArray();
        const auto parts = visionMessages.at(1).toObject().value("content").toArray();
        const auto dataUrl = parts.at(0).toObject().value("image_url").toObject().value("url").toString();
        const auto decoded = QImage::fromData(QByteArray::fromBase64(dataUrl.section(',', 1).toLatin1()), "PNG");
        check(!vision.isBusy() && parts.size() == 1 && dataUrl.startsWith("data:image/png;base64,")
              && decoded.convertToFormat(source.format()) == source
              && visionMessages.at(0).toObject()["role"] == "system"
              && visionMessages.at(0).toObject()["content"].toString().contains(local.ai_target_lang)
              && !lastRequest.toLower().contains("\nauthorization:"),
              "keyless image translation did not preserve selected pixels, target or auth");
        bool sawText = false;
        for (auto* field : vision.findChildren<QTextEdit*>("translationResult"))
            if (field->isVisible() && field->toPlainText() == "hello") sawText = true;
        check(sawText, "image translation result did not reach the window");
        vision.grab().save(output + "/vision.png");
        vision.hide();
        {
            TranslationRequest ordered;
            ordered.mode = TranslationRequest::Mode::Image;
            ordered.language = "English";
            ordered.scenario = "计算机 / IT";
            ordered.promptTemplate = TranslationRequest::defaultPrompt(local, ordered.mode);
            QImage second(12, 18, QImage::Format_RGB32);
            second.fill(Qt::green);
            ordered.parts = {{"# Head", {}}, {{}, source}, {"**between**", {}}, {{}, second}, {"tail", {}}};
            QString error;
            const auto result = ordered.messages(ai, error);
            const auto content = result.at(1).toObject()["content"].toArray();
            const auto system = result.at(0).toObject()["content"].toString();
            const auto localPrompt = TranslationRequest::defaultPrompt(local, TranslationRequest::Mode::Ocr);
            check(localPrompt.contains("纯文字") && !localPrompt.contains("逐张") && system.contains("逐张")
                  && error.isEmpty() && system.contains("Markdown") && system.contains("计算机 / IT")
                  && system.contains("文字 → 图片 1 → 文字 → 图片 2 → 文字") && !system.contains("**between**"),
                  "mixed prompt omitted the reading order or merged source into the instructions");
            check(content.size() == 5 && content.at(0).toObject()["text"] == "# Head"
                  && content.at(1).toObject()["image_url"].toObject()["url"] == dataUrl
                  && content.at(2).toObject()["text"] == "**between**"
                  && content.at(3).toObject()["image_url"].toObject()["url"].toString().startsWith("data:image/png")
                  && content.at(3).toObject()["image_url"].toObject()["url"] != dataUrl
                  && content.at(4).toObject()["text"] == "tail", "ordered request scrambled images or Markdown");
            Settings customized(QJsonObject{{"text_translation_prompt", "my custom {source_text}"},
                                            {"ai_translation_prompt", "my custom {target_lang}"}});
            check(customized.text_translation_prompt == "my custom {source_text}"
                  && customized.ai_translation_prompt == "my custom {target_lang}"
                  && DEFAULT_TEXT_TRANSLATION_PROMPT.contains("Markdown"),
                  "upgrading built-in prompts overwrote user templates");
        }

        // 分时送入长思考，覆盖展开、跟随、回看和手动回到底部。
        {
            Settings options(local.toDict());
            options.setPersistenceEnabled(false);
            options.ai_stream_thinking = true;
            TranslateWindow stream(QPixmap(), &options, false);
            stream.resize(940, 570);
            stream.show();
            auto* fold = stream.findChild<QPushButton*>("translationThinkingToggle");
            auto* outputEdit = stream.findChild<QPlainTextEdit*>("translationThinkingText");
            auto* thinkingScroll = outputEdit->verticalScrollBar();
            auto reasoning = [](const QString& part) {
                QJsonObject delta{{"reasoning_content", part}};
                QJsonObject packet{{"choices", QJsonArray{QJsonObject{{"delta", delta}}}}};
                return "data: " + QJsonDocument(packet).toJson(QJsonDocument::Compact) + "\n\n";
            };
            const auto first = QString("first line\n").repeated(60);
            const auto next = QString("next line\n").repeated(15);
            pacedChunks = {reasoning(first), reasoning(next), reasoning("reading\n"), reasoning("last line"),
                           "data: {\"choices\":[{\"delta\":{\"content\":\"ok\"}}]}\n\ndata: [DONE]\n\n"};
            stream.findChild<QTextEdit*>("translationSource")->setPlainText("fixture");
            stream.findChild<QPushButton*>("startTranslation")->click();
            auto waitFor = [&](const QString& suffix) {
                deadline.restart();
                while (stream.isBusy() && !outputEdit->toPlainText().endsWith(suffix) && deadline.elapsed() < 5000)
                    settle(15);
                settle(50);
                check(outputEdit->toPlainText().endsWith(suffix), "stream thinking missing " + suffix.right(12));
            };
            waitFor("first line\n");
            fold->click();
            settle(60);
            const int previous = thinkingScroll->maximum();
            check(previous > 0 && thinkingScroll->value() == previous, "expanding thinking missed the latest line");
            waitFor("next line\n");
            check(thinkingScroll->maximum() > previous && thinkingScroll->value() == thinkingScroll->maximum(), "thinking stopped following output");
            const auto point = outputEdit->viewport()->rect().center();
            QWheelEvent upward(point, outputEdit->viewport()->mapToGlobal(point), {}, {0, 240},
                               Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
            QApplication::sendEvent(outputEdit->viewport(), &upward);
            const int earlier = thinkingScroll->value();
            check(earlier < thinkingScroll->maximum(), "wheel did not pause automatic following immediately");
            QWheelEvent downward(point, outputEdit->viewport()->mapToGlobal(point), {}, {0, -120},
                                 Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
            QApplication::sendEvent(outputEdit->viewport(), &downward);
            const int reading = thinkingScroll->value();
            check(reading > earlier && reading < thinkingScroll->maximum(), "could not scroll thinking down during streaming");
            waitFor("reading\n");
            check(thinkingScroll->value() == reading, "new thinking moved the reader away from earlier lines");
            thinkingScroll->setValue(thinkingScroll->maximum());
            waitFor("last line");
            check(thinkingScroll->value() == thinkingScroll->maximum() && outputEdit->toPlainText() == first + next + "reading\nlast line",
                  "thinking did not resume or repeated a streamed fragment");
            stream.grab().save(output + "/translation-thinking.png");
            deadline.restart();
            while (stream.isBusy() && deadline.elapsed() < 5000) settle(20);
            check(!stream.isBusy() && stream.findChild<QTextEdit*>("translationResult")->toPlainText() == "ok",
                  "streaming translation did not finish");
            pacedChunks.clear();
        }
        // 对官方模型验证文档提示。实际网络始终使用本地服务器。
        const QMap<QString, QString> visionModels{
            {"openai", "gpt-4o-mini"}, {"deepseek", "deepseek-flash"},
            {"qwen", "qwen-vl-max"}, {"kimi", "kimi-k3"},
            {"glm", "glm-5.3-flash"}, {"hunyuan", "hunyuan-vision"},
            {"doubao", "doubao-seed-2-0-lite-260428"}, {"qianfan", "ernie-4.5-turbo-vl-32k"}};
        for (auto it = visionModels.cbegin(); it != visionModels.cend(); ++it) {
            const auto endpoint = getProviderConfig(it.key()).apiBase;
            check(ModelCapabilities::suggestions({}, endpoint, it.value()).imageInput == true,
                  "missing vision hint for " + it.key());
            auto request = makeParams("fixture-key", base, it.key());
            request.messages = wire.value("messages").toArray();
            request.model = it.value();
            const auto result = api.chatCreate(request);
            const auto body = QJsonDocument::fromJson(lastRequest.mid(lastRequest.indexOf("\r\n\r\n") + 4)).object();
            check(result.errorCode == 0 && body["model"] == request.model
                  && body["messages"].toArray() == request.messages, "image request changed for " + it.key());
        }
        auto denied = makeParams({}, base);
        denied.messages = wire.value("messages").toArray();
        denied.modelMetadata = textOnly;
        lastRequest.clear();
        check(api.chatCreate(denied).errorCode != 0 && lastRequest.isEmpty(),
              "image reached text-only model");
        auto malformed = makeParams({}, base);
        malformed.messages = {QJsonObject{{"role", "user"}, {"content", QJsonArray{QJsonObject{{"type", "image_url"}}}}}};
        check(api.chatCreate(malformed).errorCode != 0 && lastRequest.isEmpty(), "empty image part sent");
        payload = R"({"choices":[{"message":{"content":"","reasoning_content":"thinking only"}}]})";
        check(api.chatCreate(makeParams({}, base)).errorCode != 0, "empty JSON message reported success");
        payload = "data: {\"choices\":[{\"delta\":{\"content\":\"partial\"}}]}\n\ndata: {\"error\":{\"message\":\"late failure\"}}\n\n";
        QString streamFailure;
        const int failureCode = api.chatCreateStream(makeParams({}, base),
            [&](const QString&, const QString&, bool final, int, const QString& error) {
                if (final) streamFailure = error;
            });
        check(failureCode != 0 && streamFailure == "late failure", "SSE error after partial content ignored");
        payload = R"({"choices":[{"message":{"content":"hello","reasoning":"reason"}}]})";
        check(api.chatCreateStream(makeParams({}, base), {}) == 0, "gateway JSON fallback failed");

        QPixmap textImage(640, 120);
        textImage.fill(Qt::white);
        {
            QPainter painter(&textImage);
            QFont font("Arial");
            font.setPixelSize(50);
            painter.setFont(font);
            painter.drawText(20, 80, "HELLO WORLD");
        }
        local.ai_ocr_langs = "eng";
        local.ocr_tessdata_dir.clear();
        local.ai_prefer_image = false;
        lastRequest.clear();
        TranslateWindow textRoute(textImage, &local, true);
        textRoute.show();
        deadline.restart();
        while (textRoute.isBusy() && deadline.elapsed() < 10000) settle(20);
        settle(500);
        check(lastRequest.contains("HELLO") && !lastRequest.contains("base64")
              && !textRoute.isBusy(), "OCR translation failed or sent pixels");
        textRoute.hide();

        // 同地址同模型的另一账号也属于接收方变化。原图与 OCR 必须使用各自配置的账号。
        {
            Settings routes = local;
            auto& first = routes.ai.providers.first();
            first.key = "local-ocr";
            const auto firstId = first.id;
            const auto sameModel = first.model;
            auto second = first.duplicate();
            second.key = "local-image";
            first.metadata[providerEndpoint(base, "models").toString()] =
                QJsonObject{{"models", QJsonObject{{sameModel, textOnly}}}};
            routes.ai.providers.append(second);
            routes.ai.defaults[TranslationMode::Image] = {second.id, sameModel};
            routes.ai.defaults[TranslationMode::Ocr] = {firstId, sameModel};
            lastRequest.clear();
            TranslateWindow routed(textImage, &routes, true);
            deadline.restart();
            while (routed.isBusy() && deadline.elapsed() < 10000) settle(20);
            check(lastRequest.contains("Bearer local-ocr") && !lastRequest.contains("base64"),
                  "OCR ignored configured account or sent pixels");
            auto* route = routed.findChild<QComboBox*>("screenshotInput");
            auto* start = routed.findChild<QPushButton*>("startTranslation");
            if (route && start) {
                lastRequest.clear();
                check(route->model()->flags(route->model()->index(1, 0)).testFlag(Qt::ItemIsEnabled),
                      "text-only OCR provider blocked separate vision account");
                route->setCurrentIndex(1);
                check(lastRequest.isEmpty() && start->text() == "发送原图", "mode change leaked original");
                auto third = second.duplicate();
                third.key = "local-other";
                routes.ai.providers.append(third);
                routes.ai.defaults[TranslationMode::Image] = {third.id, sameModel};
                start->click();
                check(lastRequest.isEmpty() && !routed.isBusy(), "same-model account switch skipped confirmation");
                start->click();
                deadline.restart();
                while (routed.isBusy() && deadline.elapsed() < 5000) settle(20);
                check(lastRequest.contains("Bearer local-other") && lastRequest.contains("image_url"),
                      "image did not reach confirmed account");
            } else failures << "screenshot route controls missing";

            lastRequest.clear();
            TranslateWindow delayed(textImage, &routes, true);
            routes.ai.defaults[TranslationMode::Ocr] = {second.id, sameModel};
            deadline.restart();
            while (delayed.isBusy() && deadline.elapsed() < 10000) settle(20);
            check(lastRequest.isEmpty(), "automatic OCR followed a changed account");
        }
        // 识别期间若另一个窗口换了模型，不能把原文自动交给新接收方。
        {
            Settings changed(local.toDict());
            changed.setPersistenceEnabled(false);
            const auto beforeChange = AiRequestOptions::fromSettings(changed).model;
            lastRequest.clear();
            TranslateWindow delayed(textImage, &changed, true);
            auto choices = TranslationChoices::load(changed);
            choices.model = "another-model";
            check(choices.model != beforeChange && choices.save(changed), "could not change OCR recipient");
            deadline.restart();
            while (delayed.isBusy() && deadline.elapsed() < 10000) settle(20);
            check(lastRequest.isEmpty() && !delayed.isBusy() &&
                  delayed.findChild<QTextEdit*>("translationOcrText")->toPlainText().contains("HELLO"),
                  "automatic OCR went to a changed recipient or lost the local draft");
        }

        const auto textPath = temp.filePath("ocr-page.png");
        check(textImage.save(textPath), "cannot save OCR fixture");
        {
            TranslationComposer composer(&local, &captureOptions, nullptr);
            composer.resize(470, 480);
            composer.show();
            auto* sourceEdit = composer.findChild<QTextEdit*>("translationSource");
            auto* route = composer.findChild<QComboBox*>("screenshotInput");
            sourceEdit->setPlainText("typed content");
            sourceEdit->moveCursor(QTextCursor::End);
            QMimeData paste;
            paste.setImageData(textImage.toImage());
            paste.setText("clipboard fallback must not be sent");
            check(composer.input()->importImage(&paste) && composer.recognizing(), "clipboard image did not trigger local OCR");
            auto* preview = composer.findChild<QToolButton*>("translationThumbnail");
            auto* ocr = composer.findChild<QTextEdit*>("translationOcrText");
            QMimeData file;
            file.setUrls({QUrl::fromLocalFile(textPath)});
            QDragEnterEvent drag(QPoint(10, 10), Qt::CopyAction, &file, Qt::LeftButton, Qt::NoModifier);
            QDropEvent drop(QPointF(2, 10), Qt::CopyAction, &file, Qt::LeftButton, Qt::NoModifier);
            QApplication::sendEvent(sourceEdit->viewport(), &drag);
            QApplication::sendEvent(sourceEdit->viewport(), &drop);
            check(drag.isAccepted() && drop.isAccepted() && preview->isVisible(), "local file drop was not accepted");
            deadline.restart();
            while (composer.recognizing() && deadline.elapsed() < 10000) settle(20);
            check(composer.imageCount() == 2 && composer.parts().size() >= 3
                  && composer.parts().first().text.contains("HELLO")
                  && composer.parts().last().text.contains("HELLO"), "queued OCR jobs lost a picture or changed order");
            ocr->setPlainText("corrected");
            route->setCurrentIndex(1);
            check(composer.sendsImage() && !ocr->isVisible(), "image route still exposed OCR editor");
            route->setCurrentIndex(0);
            check(composer.parts().last().text == "corrected" && !composer.recognizing(), "switching route lost OCR edits");
            preview->click();
            settle();
            auto* viewer = composer.findChild<QDialog*>("imageViewer");
            check(viewer && viewer->isVisible(), "thumbnail did not open viewer");
            if (viewer) {
                viewer->findChild<QPushButton*>("actualSize")->click();
                auto* view = viewer->findChild<ZoomableView*>();
                check(view && qAbs(view->transform().m11() * view->viewport()->devicePixelRatioF() - 1.0) < 0.001,
                      "actual size did not map pixels to monitor pixels");
                viewer->grab().save(output + "/translation-viewer.png");
                viewer->reject();
            }
            for (auto* remove : composer.findChildren<QToolButton*>("removeTranslationImage")) remove->click();
            check(!composer.hasImage() && composer.parts().size() == 1 && composer.parts().first().text == "typed content",
                  "image removal damaged typed text or retained OCR");
            composer.input()->setImage(textImage);
            composer.clear();
            settle(300);
            check(!composer.hasImage() && composer.parts().isEmpty() && !composer.canTranslate(), "late OCR repopulated cleared draft");
        }
        window.show();
        window.navigation(window.property("tool.ocr").toString());
        auto* reader = window.findChild<OcrPage*>();
        deadline.restart();
        while (reader && !reader->isVisible() && deadline.elapsed() < 2000) settle(20);
        check(reader && reader->isVisible(), "standalone OCR navigation failed");
        if (reader) {
            auto* capture = reader->findChild<CaptureButton*>();
            ImageInput* target = nullptr;
            const auto route = QObject::connect(&window, &MainWindow::imageCaptureRequested,
                                                &window, [&](ImageInput* input) { target = input; });
            if (capture) pressAndRelease(capture, capture->rect().center(), capture->rect().center());
            QObject::disconnect(route);
            check(target == reader->input(), "OCR capture target missing");
            lastRequest.clear();
            settings.ocr_tessdata_dir.clear();
            settings.ai_ocr_langs = "eng";
            check(reader->input()->loadFile(textPath) && window.isBusy(), "OCR file did not start recognition");
            deadline.restart();
            while (reader->isBusy() && deadline.elapsed() < 10000) settle(20);
            auto* recognized = reader->findChild<QPlainTextEdit*>();
            check(recognized && recognized->toPlainText().contains("HELLO") && lastRequest.isEmpty(),
                  "standalone OCR produced no result or contacted AI");
            window.grab().save(output + "/ocr-page.png");
        }

        // 首次没有可用服务时从截图翻译跳到设置。用 DeepSeek 的字段形式和本机端点验证实际发送值。
        {
            Settings initial(Settings::defaultsDict());
            initial.setPersistenceEnabled(false);
            initial.ai.providers.first().type = "custom";
            initial.ai.providers.first().base.clear();
            initial.ai.providers.first().model.clear();
            initial.ai_ocr_langs = "eng";
            initial.ai_stream_thinking = false;
            MainWindow firstRun(&initial);
            firstRun.show();
            firstRun.navigation(firstRun.property("tool.translate").toString());
            settle(800);
            auto* page = firstRun.findChild<TranslationPage*>();
            auto* view = firstRun.settingsView();
            auto* start = page->findChild<QPushButton*>("startTranslation");
            lastRequest.clear();
            page->input()->setImage(textImage);
            deadline.restart();
            while (page->isBusy() && deadline.elapsed() < 10000) settle(20);
            start->click();
            settle(800);
            check(view->isVisible() && lastRequest.isEmpty(), "missing configuration did not open settings");
            auto* service = view->findChild<QComboBox*>("aiProviderCombo");
            service->setCurrentIndex(service->findData("deepseek"));
            view->findChild<QLineEdit*>("aiApiBaseEdit")->setText(base);
            view->findChild<QLineEdit*>("aiApiKeyEdit")->setText("local-test-key");
            view->findChild<QComboBox*>("aiModelCombo")->setCurrentText("deepseek-flash");
            QMetaObject::invokeMethod(view, "onSave", Qt::DirectConnection);
            settle(1000);
            auto* mode = page->findChild<QComboBox*>("translationThinking");
            auto* level = page->findChild<QComboBox*>("translationEffort");
            mode->setCurrentIndex(mode->findData("on"));
            level->setCurrentText("high");
            const auto firstChoice = AiRequestOptions::fromSettings(initial);
            check(firstChoice.thinking == "on" && firstChoice.reasoningEffort == "high",
                  "translation controls did not persist the first selection");
            check(page->isVisible() && page->input()->image().cacheKey() == textImage.cacheKey()
                  && lastRequest.isEmpty(), "saving AI did not return to original unsent image");
            const auto checkSelection = [&](QWidget* host, const QString& state, const QString& effortName) {
                auto* quick = host->findChild<AiModelSelector*>();
                const auto* thinking = quick->findChild<QComboBox*>("translationThinking");
                const auto* effort = quick->findChild<QComboBox*>("translationEffort");
                check(thinking->currentData() == state
                      && effort->currentText() == effortName, "shared thinking/effort display stale");
            };
            checkSelection(page, "on", "high");
            auto* toolbar = page->findChild<AiModelSelector*>();
            check(page->isVisible() && toolbar->height() <= 36, "translation menu is not compact");
            firstRun.grab(QRect(toolbar->mapTo(&firstRun, QPoint()), toolbar->size()))
                .save(output + "/translation-toolbar.png");
            TranslateWindow popup(textImage, &initial, false);
            checkSelection(&popup, "on", "high");
            if (initial.ai.providers.first().base == base) start->click();
            deadline.restart();
            while (page->isBusy() && deadline.elapsed() < 10000) settle(20);
            const auto sent = QJsonDocument::fromJson(lastRequest.mid(lastRequest.indexOf("\r\n\r\n") + 4)).object();
            check(sent["thinking"].toObject()["type"] == "enabled" && sent["reasoning_effort"] == "high"
                  && sent["model"] == "deepseek-flash", "first translation did not send saved thinking settings");
            settle(1600);
            auto* controls = page->findChild<AiModelSelector*>();
            firstRun.grab(QRect(controls->mapTo(&firstRun, QPoint()), controls->size()))
                .save(output + "/first-ai-controls.png");
            firstRun.grab().save(output + "/first-ai-translation.png");
            mode->setCurrentIndex(mode->findData("off"));
            level->setCurrentText("low");
            QEvent activate(QEvent::WindowActivate);
            QApplication::sendEvent(popup.findChild<AiModelSelector*>(), &activate);
            checkSelection(&popup, "off", "low");
            QMetaObject::invokeMethod(view, "onSave", Qt::DirectConnection);
            popup.refreshSettings();
            checkSelection(page, "off", "low");
            checkSelection(&popup, "off", "low");
            checkSelection(firstRun.findChild<TranslationPage*>(), "off", "low");
            lastRequest.clear();
            if (initial.ai.providers.first().base == base) start->click();
            deadline.restart();
            while (page->isBusy() && deadline.elapsed() < 10000) settle(20);
            const auto updated = QJsonDocument::fromJson(lastRequest.mid(lastRequest.indexOf("\r\n\r\n") + 4)).object();
            check(updated["thinking"].toObject()["type"] == "disabled" && updated["reasoning_effort"] == "low",
                  "second translation still used an earlier thinking profile");
            firstRun.hide();
        }

        const auto previousSettings = settings;
        settings = local;
        settings.ai.providers.first().model = "vision";
        settings.ai_prefer_image = true;
        const QJsonObject pageModels{
            {"text-only", QJsonObject{{"input_modalities", QJsonArray{"text"}}, {"supports_reasoning", false}}},
            {"vision", QJsonObject{{"input_modalities", QJsonArray{"text", "image"}},
                                   {"supported_parameters", QJsonArray{"enable_thinking"}}}}};
        settings.ai.providers.first().metadata = QJsonObject{
            {providerEndpoint(base, "models").toString(), QJsonObject{{"models", pageModels}}}
        };
        window.settingsSaved();
        window.navigation(window.property("tool.translate").toString());
        auto* page = window.findChild<TranslationPage*>();
        deadline.restart();
        while (page && !page->isVisible() && deadline.elapsed() < 2000) settle(20);
        check(page && page->isVisible(), "image translation navigation failed");
        if (page) {
            auto* method = page->findChild<QComboBox*>("screenshotInput");
            auto* start = page->findChild<QPushButton*>("startTranslation");
            auto* selected = page->findChild<QComboBox*>("translationModel");
            auto* thinking = page->findChild<QComboBox*>("translationThinking");
            auto* capture = page->findChild<CaptureButton*>();
            check(method && start && selected && thinking && capture, "missing image translation controls");
            if (method && start && selected && thinking && capture) {
                check(!start->isEnabled() && method->currentIndex() == 1, "empty page or image preference incorrect");
                lastRequest.clear();
                check(page->input()->loadFile(textPath) && start->isEnabled(), "import did not enable translation");
                thinking->setCurrentIndex(thinking->findData("on"));
                settle();
                check(!page->isBusy() && lastRequest.isEmpty(), "image import or thinking change auto-sent an image");
                start->click();
                check(window.isBusy() && !capture->isEnabled() && page->input()->isBusy()
                      && !window.activeCaptureTarget(), "busy translation allowed input replacement");
                deadline.restart();
                while (page->isBusy() && deadline.elapsed() < 10000) settle(20);
                const auto body = QJsonDocument::fromJson(lastRequest.mid(lastRequest.indexOf("\r\n\r\n") + 4)).object();
                check(body["enable_thinking"].toBool() && body["model"] == "vision"
                      && lastRequest.contains("image_url"), "image or thinking flag missing from quick translation");
                check(AiRequestOptions::fromSettings(settings).thinking == "on", "page thinking choice was not saved");
                window.grab().save(output + "/image-translation.png");
                selected->setCurrentText("text-only");
                check(method->currentIndex() == 0 && !thinking->isEnabled() &&
                      !method->model()->flags(method->model()->index(1, 0)).testFlag(Qt::ItemIsEnabled),
                      "text-only model allowed images or unsupported reasoning");
                lastRequest.clear();
                ImageInput* target = nullptr;
                const auto route = QObject::connect(&window, &MainWindow::imageCaptureRequested, &window,
                                                     [&](ImageInput* input) { target = input; });
                pressAndRelease(capture, capture->rect().center(), capture->rect().center());
                QObject::disconnect(route);
                check(target == page->input(), "image translation capture target missing");
                QMetaObject::invokeMethod(page, "clearWorkspace", Qt::DirectConnection);
                QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
                settle();
                window.raise();
                window.activateWindow();
                settle(100);
                if (target) target->setImage(textImage);
                check(page->isBusy() && !page->input()->isBusy() && window.activeCaptureTarget() == page->input(),
                      "shortcut could not queue another capture during local OCR");
                auto* translated = page->findChild<QTextEdit*>("translationResult");
                check(translated && translated->toPlainText().isEmpty(), "replaced image retained old result");
                deadline.restart();
                while (page->isBusy() && deadline.elapsed() < 10000) settle(20);
                check(lastRequest.isEmpty() && !page->isBusy(), "capture automatically contacted model");
                start->click();
                deadline.restart();
                while (page->isBusy() && deadline.elapsed() < 10000) settle(20);
                check(lastRequest.contains("HELLO") && lastRequest.contains("text-only")
                      && !lastRequest.contains("base64") && !lastRequest.contains("enable_thinking"),
                      "page OCR translation sent an image or leaked a model override");
                selected->setCurrentText("vision");
                check(thinking->currentData() == "on" && thinking->isEnabled(),
                      "per-model quick thinking selection lost");

                // 同一份草稿切换三种发送路径，校验实际到达本机服务的内容。
                auto* typed = page->findChild<QTextEdit*>("translationSource");
                auto* corrected = page->findChild<QTextEdit*>("translationOcrText");
                auto* language = page->findChild<QComboBox*>("translationLanguage");
                auto* layout = page->findChild<QPushButton*>("translationLayout");
                auto* splitter = page->findChild<QSplitter*>("translationSplitter");
                auto* markdown = page->findChild<QCheckBox*>("translationMarkdown");
                auto* fold = page->findChild<QPushButton*>("translationThinkingToggle");
                const auto previousPayload = payload;
                payload = R"({"choices":[{"message":{"content":"**Result**","reasoning_content":"fixture note"}}]})";
                auto sendDraft = [&] {
                    lastRequest.clear();
                    start->click();
                    deadline.restart();
                    while (page->isBusy() && deadline.elapsed() < 10000) settle(20);
                    const auto data = lastRequest.mid(lastRequest.indexOf("\r\n\r\n") + 4);
                    return QJsonDocument::fromJson(data).object().value("messages").toArray();
                };
                lastRequest.clear();
                language->setCurrentText("English");
                typed->setPlainText("additional text");
                corrected->setPlainText("corrected OCR");
                layout->click();
                settle();
                check(splitter->orientation() == Qt::Vertical && splitter->widget(1)->isAncestorOf(typed)
                      && !settings.layout_orientation, "bottom layout did not place the composer last");
                window.grab().save(output + "/translation-bottom.png");
                layout->click();
                settle();
                check(splitter->orientation() == Qt::Horizontal && splitter->widget(0)->isAncestorOf(typed)
                      && settings.layout_orientation && lastRequest.isEmpty(), "switching layout changed route or sent a request");
                const auto ocrMessages = sendDraft();
                check(ocrMessages.size() == 2 && ocrMessages.at(1).toObject()["content"].toString()
                      == "additional text\n\ncorrected OCR" && !lastRequest.contains("image_url"),
                      "mixed OCR draft did not send only the edited text");
                check(fold->isVisible() && !fold->isChecked(), "reasoning should be collapsed on arrival");
                fold->click();
                check(page->findChild<QPlainTextEdit*>()->isVisible(), "reasoning did not expand");
                markdown->setChecked(true);
                check(translated->toPlainText().trimmed() == "Result", "Markdown result did not render");
                markdown->setChecked(false);
                check(translated->toPlainText() == "**Result**", "Markdown toggle lost original text");

                lastRequest.clear();
                method->setCurrentIndex(1);
                typed->setFocus();
                QKeyEvent confirm(QEvent::KeyPress, Qt::Key_Return, Qt::ControlModifier);
                QApplication::sendEvent(typed, &confirm);
                settle();
                check(!page->isBusy() && lastRequest.isEmpty(), "shortcut bypassed image upload confirmation");
                const auto mixed = sendDraft().at(1).toObject()["content"].toArray();
                check(mixed.size() == 2 && mixed.at(1).toObject()["type"] == "image_url"
                      && mixed.at(0).toObject()["text"].toString().contains("additional text")
                      && !lastRequest.contains("corrected OCR"), "direct image leaked hidden OCR or omitted typed text");

                page->findChild<QToolButton*>("removeTranslationImage")->click();
                check(typed->toPlainText() == "additional text" && language->currentText() == "English",
                      "attachment removal lost source or language");
                QTimer::singleShot(80, page, [&] {
                    auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
                    if (!dialog) return;
                    dialog->findChild<QPlainTextEdit*>("translationInstructions")->setPlainText("keep names");
                    dialog->findChild<QPlainTextEdit*>("translationTemplate")->setPlainText("Local {target_lang} {scenario}: {source_text}");
                    dialog->grab().save(output + "/translation-prompt.png");
                    dialog->accept();
                });
                page->findChild<QPushButton*>("translationPrompt")->click();
                typed->setPlainText("updated source");
                const auto plain = sendDraft().at(0).toObject()["content"].toString();
                check(plain.contains("keep names") && plain.contains("Local English") && plain.endsWith("updated source")
                      && !lastRequest.contains("image_url"), "text edits overwrote custom prompt or leaked removed image");
                QMetaObject::invokeMethod(page, "clearWorkspace", Qt::DirectConnection);
                typed->setPlainText("## Fresh\n\n**Body** [site](https://example.invalid)");
                auto* plainMarkdown = page->findChild<QCheckBox*>("translationSourceMarkdown");
                auto* plainPreview = page->findChild<QTextEdit*>("translationSourcePreview");
                const auto original = typed->toPlainText();
                plainMarkdown->click();
                check(plainPreview->isVisible() && plainPreview->toPlainText().contains("Body site")
                      && !plainPreview->toPlainText().contains("**"), "pure Markdown source did not render");
                plainMarkdown->click();
                check(typed->toPlainText() == original, "pure Markdown preview changed the source");
                typed->setPlainText("fresh");
                lastRequest.clear();
                window.raise();
                window.activateWindow();
                typed->setFocus();
                settle();
                QKeyEvent translateText(QEvent::KeyPress, Qt::Key_Return, Qt::ControlModifier);
                QApplication::sendEvent(typed, &translateText);
                deadline.restart();
                while (page->isBusy() && deadline.elapsed() < 10000) settle(20);
                const auto fresh = QJsonDocument::fromJson(lastRequest.mid(lastRequest.indexOf("\r\n\r\n") + 4))
                    .object()["messages"].toArray().at(0).toObject()["content"].toString();
                check(!fresh.isEmpty(), "Ctrl+Enter did not translate the text draft");
                check(fresh.contains("fresh") && !fresh.contains("keep names") && !fresh.contains("Local English"),
                      "clearing the workspace retained custom instructions");
                // 从段落中间一次插入两张不同的图，移动图后核对两种模式的线序。
                QMetaObject::invokeMethod(page, "clearWorkspace", Qt::DirectConnection);
                QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
                settle();
                method->setCurrentIndex(1);
                const auto secondPath = temp.filePath("second.png");
                QPixmap second(480, 105);
                second.fill(Qt::white);
                {
                    QPainter painter(&second);
                    QFont font("Arial");
                    font.setPixelSize(46);
                    painter.setFont(font);
                    painter.drawText(20, 70, "SECOND");
                }
                check(second.save(secondPath), "could not prepare second screenshot");
                const QString prefix = "# Chapter 1\n\nStart **here**";
                const QString suffix = "End with `code`";
                typed->setPlainText(prefix + suffix);
                typed->setFocus();
                auto at = typed->textCursor();
                at.setPosition(prefix.size());
                typed->setTextCursor(at);
                QMimeData pictures;
                pictures.setUrls({QUrl::fromLocalFile(textPath), QUrl::fromLocalFile(secondPath)});
                lastRequest.clear();
                check(page->input()->importImage(&pictures), "multi-file insertion rejected");
                settle();
                const auto edits = page->findChildren<QTextEdit*>("translationSource");
                const auto scans = page->findChildren<QTextEdit*>("translationOcrText");
                auto* composer = page->findChild<TranslationComposer*>();
                check(edits.size() == 3 && scans.size() == 2 && composer->imageCount() == 2
                      && typed->toPlainText() == prefix && edits.last()->toPlainText() == suffix,
                      "multi-file insertion lost surrounding text");
                if (edits.size() == 3 && scans.size() == 2) {
                    auto* up = page->findChildren<QToolButton*>("moveImageUp").last();
                    auto* down = page->findChildren<QToolButton*>("moveImageDown").last();
                    up->click();
                    check(composer->parts().at(1).image.size() == second.size(), "unable to swap adjacent pictures");
                    down->click();
                    edits.at(1)->setPlainText("**Between**");
                    up->click();
                    check(composer->parts().at(2).image.size() == second.size(), "picture did not move before adjacent paragraph");
                    down->click();
                    check(composer->parts().size() == 5 && composer->parts().at(2).text == "**Between**"
                          && composer->parts().last().text == suffix, "returning picture merged the surrounding paragraphs");
                    method->setCurrentIndex(0);
                    deadline.restart();
                    while (page->isBusy() && deadline.elapsed() < 10000) settle(20);
                    check(scans[0]->toPlainText().contains("HELLO") && scans[1]->toPlainText().contains("SECOND"),
                          "OCR results were assigned to the wrong screenshots");
                    scans[0]->setPlainText("Corrected A");
                    scans[1]->clear();
                    check(!start->isEnabled(), "empty OCR section would be silently skipped");
                    scans[1]->setPlainText("Corrected B");
                    check(lastRequest.isEmpty(), "editing mixed draft sent an unsolicited request");
                    auto* previewToggle = page->findChild<QCheckBox*>("translationSourceMarkdown");
                    auto* preview = page->findChild<QTextEdit*>("translationSourcePreview");
                    previewToggle->click();
                    settle();
                    const auto rendered = preview->toPlainText();
                    check(preview->isVisible() && !typed->isVisible() && rendered.contains("Start here")
                          && rendered.indexOf("Corrected A") < rendered.indexOf("Between")
                          && rendered.indexOf("Between") < rendered.indexOf("Corrected B")
                          && !rendered.contains("**") && lastRequest.isEmpty(),
                          "Markdown source did not preview edited OCR in place");
                    window.grab().save(output + "/translation-ocr-markdown.png");
                    const auto joined = sendDraft().at(1).toObject()["content"].toString();
                    check(joined == prefix + "\n\nCorrected A\n\n**Between**\n\nCorrected B\n\n" + suffix
                          && !lastRequest.contains("image_url"), "multi-OCR wire order differs from document");
                    method->setCurrentIndex(1);
                    settle();
                    window.grab().save(output + "/translation-sequence.png");
                    check(!previewToggle->isChecked(), "switching input routes retained stale OCR preview");
                    const auto savedPosition = edits.last()->textCursor().position();
                    previewToggle->click();
                    settle();
                    const auto visual = preview->toPlainText();
                    check(visual.count(QChar::ObjectReplacementCharacter) == 2
                          && visual.indexOf(QChar::ObjectReplacementCharacter) < visual.indexOf("Between")
                          && visual.lastIndexOf(QChar::ObjectReplacementCharacter) > visual.indexOf("Between")
                          && !visual.contains("Corrected") && visual.contains("Start here"),
                          "image source preview lost picture positions or leaked OCR");
                    window.grab().save(output + "/translation-markdown.png");
                    const auto lastImage = visual.lastIndexOf(QChar::ObjectReplacementCharacter);
                    if (lastImage >= 0) {
                        QTextCursor imageCursor(preview->document());
                        imageCursor.setPosition(lastImage);
                        const auto spot = preview->cursorRect(imageCursor).center() + QPoint(12, 0);
                        pressAndRelease(preview->viewport(), spot, spot);
                        settle(120);
                        auto* viewer = page->findChild<QDialog*>("imageViewer");
                        check(viewer && viewer->isVisible() && viewer->windowTitle().contains("480 × 105"),
                              "clicking the second Markdown thumbnail did not open its original");
                        if (viewer) viewer->reject();
                    }
                    const auto sequence = sendDraft().at(1).toObject()["content"].toArray();
                    auto sizeOnWire = [&](int index) {
                        const auto url = sequence.at(index).toObject()["image_url"].toObject()["url"].toString();
                        return QImage::fromData(QByteArray::fromBase64(url.section(',', 1).toLatin1())).size();
                    };
                    check(sequence.size() == 5 && sequence.at(0).toObject()["text"] == prefix
                          && sizeOnWire(1) == textImage.size() && sequence.at(2).toObject()["text"] == "**Between**"
                          && sizeOnWire(3) == second.size() && sequence.at(4).toObject()["text"] == suffix
                          && !lastRequest.contains("Corrected"), "five-part direct request lost order or leaked OCR");
                    previewToggle->click();
                    check(typed->isVisible() && typed->toPlainText() == prefix
                          && edits.at(1)->toPlainText() == "**Between**" && edits.last()->toPlainText() == suffix
                          && edits.last()->textCursor().position() == savedPosition,
                          "switching source Markdown rewrote the draft or moved the insertion point");
                }
                QMetaObject::invokeMethod(page, "clearWorkspace", Qt::DirectConnection);
                payload = previousPayload;
            }
        }
        settings = previousSettings;
        window.settingsSaved();

        textImage.fill(Qt::white);
        {
            QPainter painter(&textImage);
            QFont font("Microsoft YaHei");
            font.setPixelSize(56);
            painter.setFont(font);
            painter.drawText(20, 80, "中文文字识别");
        }
        local.ai_ocr_langs = "chi_sim";
        OcrWindow ocr(textImage, &local);
        ocr.show();
        deadline.restart();
        while (ocr.isBusy() && deadline.elapsed() < 10000) settle(20);
        settle(500);
        auto* result = ocr.findChild<QPlainTextEdit*>();
        check(result && result->isVisible() && result->toPlainText().remove(' ').contains("文字识别"),
              "Chinese OCR result missing or hidden");
        ocr.grab().save(output + "/ocr-chinese.png");
        ocr.hide();
    }
    // Inference may stay silent after upload; connection timeout is not a wall-clock generation limit.
    auto slowParams = makeParams({}, base);
    slowParams.timeoutSecs = 1;
    responseDelayMs = 1600;
    chat = api.chatCreate(slowParams);
    check(chat.errorCode == 0 && chat.content == "hello", "silent reasoning exceeded connection timeout: " + chat.errorMsg);
    responseDelayMs = 0;
    pacedChunks = {": keep-alive\n\n",
        "data: {\"choices\":[{\"delta\":{\"reasoning_content\":\"still thinking\"}}]}\n\n",
        "data: {\"choices\":[{\"delta\":{\"content\":\"answer\"}}]}\n\n", "data: [DONE]\n\n"};
    slowParams.responseIdleTimeoutSecs = 1;
    int pacedFinals = 0;
    QString pacedThinking, pacedContent;
    const int pacedCode = api.chatCreateStream(slowParams,
        [&](const QString& content, const QString& reasoning, bool final, int, const QString&) {
            if (final) ++pacedFinals;
            pacedThinking = reasoning;
            pacedContent = content;
        });
    check(pacedCode == 0 && pacedFinals == 1 && pacedThinking == "still thinking" && pacedContent == "answer",
          "SSE heartbeats/thinking did not keep the response alive beyond the connection timeout");
    // 若网关延迟关闭流，结束标记后的数据也不能影响已完成的翻译。
    pacedChunks = {"data: {\"choices\":[{\"delta\":{\"content\":\"ok\"}}]}\n\ndata: [DONE]\n\n",
                   "data: {\"error\":{\"message\":\"past the end\"}}\n\n"};
    check(api.chatCreateStream(slowParams, {}) == 0, "SSE remained open after DONE");
    pacedChunks.clear();
    stall = true;
    chat = api.chatCreate(slowParams);
    check(chat.errorCode == -2 && chat.errorMsg.contains("响应空闲超时"), "configured response idle deadline did not abort a stalled response");
    slowParams.responseIdleTimeoutSecs = 0;
    std::atomic<int> slowCancel{0};
    slowParams.cancelFlag = &slowCancel;
    QTimer slowCancelTimer;
    slowCancelTimer.setSingleShot(true);
    QObject::connect(&slowCancelTimer, &QTimer::timeout, &window, [&] { slowCancel.store(1); });
    slowCancelTimer.start(1400);
    chat = api.chatCreate(slowParams);
    check(chat.errorCode == -3, "unlimited silent inference could not be cancelled or was prematurely timed out");
    check(api.listModels({}, base, 1).errorCode == -2, "model discovery lost its bounded deadline");
    stall = false;

    payload = R"({"data":[{"id":"local-model","context_length":32000,"supported_parameters":["temperature"]}]})";
    auto models = api.listModels({}, base + '/', 2);
    check(models.errorCode == 0 && models.modelIds.contains("local-model"), "custom model list without key failed");
    check(lastRequest.startsWith("GET /v1/models HTTP/"), "custom model list URL had an incorrect path");
    check(models.metadata["local-model"].toObject()["context_length"].toInt() == 32000,
          "synchronous model discovery discarded metadata");
    bool discoveryFinished = false;
    api.listModelsAsync({}, base, 2, [&](const ApiClient::ModelsResult& value) {
        check(value.metadata["local-model"].toObject()["context_length"].toInt() == 32000,
              "asynchronous model discovery discarded metadata");
        discoveryFinished = true;
    });
    QElapsedTimer discoveryDeadline;
    discoveryDeadline.start();
    while (!discoveryFinished && discoveryDeadline.elapsed() < 3000) settle(10);
    check(discoveryFinished, "asynchronous model discovery did not complete");

    // Capability declarations remain route-specific, optional and separate from user intent.
    auto json = [](const QByteArray& text) { return QJsonDocument::fromJson(text).object(); };
    const auto richMetadata = json(R"({"id":"local-model","limit":{"context":64000,"input":60000,"output":4096},
        "supports_reasoning":true,"reasoningLevels":["low","vendor-deep","low"],"reasoningDefaultLevel":"vendor-deep",
        "supported_parameters":["enable_thinking","reasoning_effort","max_completion_tokens"]})");
    const auto caps = ModelCapabilities::fromMetadata(richMetadata);
    check(caps.reasoning == true && caps.effortChoices() == QStringList{"low", "vendor-deep"}
          && caps.defaultEffort == "vendor-deep" && caps.contextWindow == 64000
          && caps.maxInputTokens == 60000 && caps.maxOutputTokens == 4096,
          "model capabilities were not normalized accurately");
    check(caps.thinkingFormat == "enable_thinking" && !caps.thinkingModes
          && caps.outputField == "max_completion_tokens", "field hints fabricated switch support");
    // DeepSeek's live /models response nests its effort declaration under "effort".
    const auto deepseek = ModelCapabilities::fromMetadata(json(R"({"id":"deepseek-v4-pro",
        "context_window":1048576,"max_output_tokens":393216,
        "effort":{"supported_levels":["low","high","max"],"default_level":"high"}})"));
    check(deepseek.efforts && deepseek.effortChoices() == QStringList{"low", "high", "max"}
          && deepseek.defaultEffort == "high" && deepseek.contextWindow == 1048576
          && deepseek.maxOutputTokens == 393216,
          "DeepSeek effort declaration or capacity was not parsed");
    const auto glmListEntry = ModelCapabilities::fromMetadata(json(R"({"id":"glm-5.3",
        "object":"model","created":1,"owned_by":"glm"})"));
    check(!glmListEntry.efforts && glmListEntry.contextWindow == 0,
          "GLM's ID-only model list was treated as an upstream capability declaration");
    const auto glmDocumented = ModelCapabilities::documentedFallback(
        "https://open.bigmodel.cn/api/paas/v4/", "glm-5.3");
    check(glmDocumented && glmDocumented->effortChoices() == QStringList{"low", "high", "max"}
          && glmDocumented->defaultEffort == "max" && glmDocumented->thinkingModes
          && *glmDocumented->thinkingModes == QStringList{"on"},
          "documented GLM-5.3 fallback is missing or incorrectly scoped");
    check(!ModelCapabilities::documentedFallback("https://proxy.example/v1", "glm-5.3")
          && !ModelCapabilities::documentedFallback("https://open.bigmodel.cn/api/paas/v4", "glm-5.3-flashx")
          && !ModelCapabilities::documentedFallback("https://open.bigmodel.cn/api/paas/v4/other", "glm-5.3"),
          "documented GLM suggestions leaked to a proxy, unknown variant or another route");
    const auto unknown = ModelCapabilities::fromMetadata({});
    check(!unknown.reasoning && !unknown.efforts && !unknown.parameters
          && unknown.contextWindow == 0 && unknown.effortChoices().contains("high"),
          "unknown capabilities did not retain fallback suggestions");
    const auto disabled = ModelCapabilities::fromMetadata(json(R"({"supports_reasoning":false,"reasoningLevels":[]})"));
    check(disabled.reasoning == false && disabled.efforts && disabled.effortChoices().isEmpty(),
          "explicit unsupported/empty capabilities treated as unknown");
    const auto malformed = ModelCapabilities::fromMetadata(json(R"({"context_length":-1,"contextWindow":20000,
        "max_output_tokens":1.5,"supports_reasoning":"false","reasoningLevels":[null,3]})"));
    check(malformed.contextWindow == 20000 && malformed.maxOutputTokens == 0
          && !malformed.reasoning && !malformed.efforts, "malformed metadata became valid capability data");
    const auto inputOnly = ModelCapabilities::fromMetadata(json(R"({"max_input_tokens":32000})"));
    check(inputOnly.maxInputTokens == 32000 && inputOnly.contextWindow == 0,
          "input token limit was mislabeled as the combined context window");
    check(ModelCapabilities::fromMetadata(json(R"({"reasoning":{"efforts":[{"id":"tiny"},{"id":"full"}]}})"))
              .effortChoices() == QStringList{"tiny", "full"}, "adapter-owned effort IDs were remapped");
    check(ModelCapabilities::fromMetadata(json(R"({"reasoning_options":[{"type":"effort","values":[null,"minimal","null","high"]}]})"))
              .effortChoices() == QStringList{"minimal", "high"}, "catalog effort options were ignored");
    const auto fixed = ModelCapabilities::fromMetadata(json(R"({"parameter_schema":{"properties":{
        "enable_thinking":{"type":"boolean","const":true}}}})"));
    check(fixed.thinkingModes && *fixed.thinkingModes == QStringList{"on"}, "fixed thinking flag advertised an off switch");
    const auto budget = ModelCapabilities::fromMetadata(json(R"({"supported_parameters":["thinking"],
        "parameter_schema":{"properties":{"thinking":{"required":["type","budget_tokens"],
        "properties":{"type":{"enum":["enabled","disabled"]}}}}}})"));
    check(budget.thinkingFormat.isEmpty() && !budget.thinkingModes, "budget-based thinking guessed as a simple switch");
    const auto mapped = ApiClient::parseModels(json(R"({"models":{"wire-id":{"id":"catalog-id","limit":{"context":128000}}}})"));
    check(mapped.errorCode == 0 && mapped.modelIds == QStringList{"wire-id"}
          && mapped.metadata["wire-id"].toObject()["id"] == "wire-id", "enriched model map lost endpoint-facing identity");
    check(ApiClient::parseModels(json(R"({"error":"not a catalog"})")).errorCode != 0,
          "invalid catalog was accepted as a successful empty list");
    const QJsonObject cache{{providerEndpoint(base, "models").toString(),
        QJsonObject{{"models", QJsonObject{{"local-model", richMetadata}}}}}};
    check(ModelCapabilities::cachedModel(cache, base + '/', "local-model") == richMetadata
          && ModelCapabilities::cachedModel(cache, base, "another").isEmpty()
          && ModelCapabilities::cachedModel(cache, base + "/other", "local-model").isEmpty(),
          "capability cache leaked across endpoint/model boundaries");

    {
        Settings localSettings(Settings::defaultsDict());
        localSettings.setPersistenceEnabled(false);
        localSettings.ai.providers.first().type = "custom";
        localSettings.ai.providers.first().base = base;
        localSettings.ai.providers.first().model = "model-a";
        localSettings.ai.providers.first().manualModels = "model-a,model-b";
        localSettings.ai.providers.first().profiles = QJsonObject{
            {aiModelProfileKey(base, "model-a"), QJsonObject{
                {"ai_reasoning_effort", "high"}, {"ai_thinking_format", "thinking"},
                {"ai_extra_body", "{\"reasoning_effort\":\"max\",\"thinking\":{\"type\":\"enabled\"},\"vendor_flag\":true}"}}},
            {aiModelProfileKey(base, "model-b"), QJsonObject{{"ai_reasoning_effort", "low"}}}
        };
        const auto before = localSettings.ai.providers.first().profiles;
        AiModelSelector selector(&localSettings);
        auto* quickModel = selector.findChild<QComboBox*>("translationModel");
        auto* quickEffort = selector.findChild<QComboBox*>("translationEffort");
        auto* quickThinking = selector.findChild<QComboBox*>("translationThinking");
        check(quickModel && quickEffort && quickThinking, "shared translation AI controls missing");
        if (quickModel && quickEffort && quickThinking) {
            selector.resize(212, 32);
            selector.show();
            settle();
            auto* trigger = selector.findChild<QPushButton*>("translationModelButton");
            auto* list = selector.findChild<QTreeWidget*>("translationModels");
            auto* popup = selector.findChild<QWidget*>("translationModelPopup");
            check(trigger && list && popup && !quickModel->isVisible(), "model menu must start collapsed");
            if (trigger && list && popup) {
                trigger->click();
                settle();
                auto* item = list->currentItem();
                check(list->isVisible() && item && item->text(0) == "model-a", "model list lost current selection");
                popup->grab().save(output + "/model-menu.png");
                check(popup->palette().color(QPalette::Window).alpha() == 255,
                      "model popup needs an opaque background in dark mode");
                if (item) {
                    const QPoint arrow(list->columnViewportPosition(2) + list->columnWidth(2) / 2,
                                       list->visualItemRect(item).center().y());
                    pressAndRelease(list->viewport(), arrow, arrow);
                    settle();
                    check(quickEffort->isVisible() && quickThinking->isVisible(), "model submenu did not open");
                    popup->grab().save(output + "/model-options.png");
                }
                popup->hide();
            }
            selector.hide();
            QString quickError;
            auto body = ApiClient::buildRequestBody(selector.snapshot().toChatParams(messages), false, &quickError);
            check(quickError.isEmpty() && body["reasoning_effort"] == "max"
                  && quickEffort->currentText().contains("max") && quickThinking->currentText().contains("开启"),
                  "advanced JSON differs from inherited values shown by selector");
            quickEffort->setCurrentText("low");
            quickThinking->setCurrentIndex(quickThinking->findData("auto"));
            body = ApiClient::buildRequestBody(selector.snapshot().toChatParams(messages), false, &quickError);
            check(quickError.isEmpty() && body["reasoning_effort"] == "low" && !body.contains("thinking")
                  && body["vendor_flag"].toBool(), "quick choices failed to override only matching advanced fields");
            quickModel->setCurrentText("model-b");
            body = ApiClient::buildRequestBody(selector.snapshot().toChatParams(messages), false, &quickError);
            check(body["model"] == "model-b" && body["reasoning_effort"] == "low" && !body.contains("vendor_flag"),
                  "switching quick model leaked another model's advanced parameters");
            quickModel->setCurrentText("model-a");
            check(selector.snapshot().reasoningEffort == "low", "returning to model lost workspace selection");
            quickModel->setCurrentText("model-b");
            quickEffort->setCurrentText("vendor-deep");
            Settings reloaded(localSettings.toDict());
            reloaded.setPersistenceEnabled(false);
            AiModelSelector restored(&reloaded);
            const auto last = restored.snapshot();
            check(last.model == "model-b" && last.reasoningEffort == "vendor-deep",
                  "model and effort were not restored after settings reload");
            check(reloaded.ai.providers.first().profiles == before
                  && reloaded.ai.providers.first().model == "model-a", "quick choices changed the advanced profile");
            reloaded.ai.providers.first().base += '/';
            check(AiRequestOptions::fromSettings(reloaded).model == "model-b", "trailing slash lost selection");
            reloaded.ai.providers.first().base = "http://other.invalid/v1";
            const auto other = AiRequestOptions::fromSettings(reloaded);
            check(other.model == "model-a" && other.reasoningEffort == "auto", "choice leaked across endpoints");
            reloaded.ai.providers.first().base = base;
            restored.refresh();
            restored.findChild<QComboBox*>("translationModel")->setCurrentText("model-a");
            body = ApiClient::buildRequestBody(restored.snapshot().toChatParams(messages), false, &quickError);
            check(!body.contains("thinking") && body["reasoning_effort"] == "low" && body["vendor_flag"].toBool(),
                  "explicit auto and effort did not survive reload");
            auto* mode = restored.findChild<QComboBox*>("translationThinking");
            mode->setCurrentIndex(mode->findData("json"));
            body = ApiClient::buildRequestBody(restored.snapshot().toChatParams(messages), false, &quickError);
            check(body["thinking"].toObject()["type"] == "enabled" && body["reasoning_effort"] == "low",
                  "failed to reselect advanced JSON thinking independently");
            reloaded.ai.providers.first().metadata = QJsonObject{
                {providerEndpoint(base, "models").toString(), QJsonObject{{"models", QJsonObject{
                    {"model-a", QJsonObject{{"supports_reasoning", false}}}}}}}
            };
            body = ApiClient::buildRequestBody(restored.snapshot().toChatParams(messages), false, &quickError);
            check(!mode->isEnabled() && !body.contains("thinking") && !body.contains("reasoning_effort")
                  && body["vendor_flag"].toBool(), "unsupported thinking leaked through saved options or JSON");

            auto* editor = quickModel->lineEdit();
            editor->selectAll();
            editor->insert("my-");
            editor->insert("model");
            check(TranslationChoices::load(localSettings).model == "model-b",
                  "partial hand-typed model was saved before editing finished");
            QMetaObject::invokeMethod(editor, "editingFinished", Qt::DirectConnection);
            const auto manual = TranslationChoices::load(localSettings);
            check(manual.model == "my-model" && !manual.models.contains("my-")
                  && quickModel->findText("my-model") >= 0, "manual model commit or history is wrong");
            quickModel->clearEditText();
            check(!selector.snapshot().isConfigured(), "clearing the model reused a previous recipient");
        }
    }

    // End-to-end settings discovery: known choices, preserved custom value, failure fallback and saved runtime snapshot.
    if (provider && apiBase && model) {
        window.show(); // Earlier close-to-tray checks intentionally hid the window.
        window.showSettings("ai");
        settle();
        provider->setCurrentIndex(provider->findData("custom"));
        apiBase->setText(base);
        model->setCurrentText("local-model");
        QMetaObject::invokeMethod(window.settingsView(), "onSave", Qt::DirectConnection);
        AiModelSelector selector(&settings);
        auto* selected = selector.findChild<QComboBox*>("translationModel");
        auto* effort = selector.findChild<QComboBox*>("translationEffort");
        auto* thinking = selector.findChild<QComboBox*>("translationThinking");
        payload = QJsonDocument(QJsonObject{{"data", QJsonArray{richMetadata,
            QJsonObject{{"id", "plain"}, {"supports_reasoning", false}}}}}).toJson();
        auto fetch = [&] {
            lastRequest.clear();
            auto* button = window.settingsView()->findChild<QPushButton*>("aiFetchModels");
            check(button != nullptr, "fetch models button missing");
            if (button) button->click();
            settle(350);
            check(lastRequest.startsWith("GET /v1/models"), "settings discovery did not reach the fixture");
            QMetaObject::invokeMethod(window.settingsView(), "onSave", Qt::DirectConnection);
            selector.refresh();
        };
        if (effort && thinking) {
            effort->setCurrentText("custom-retained");
            fetch();
            check(effort->findText("vendor-deep") >= 0 && effort->findText("high") < 0
                  && effort->currentText() == "custom-retained", "discovery failed to update suggestions or replaced explicit effort");
            selected->setCurrentText("plain");
            check(!effort->isEnabled() && effort->currentText() == "自动" && !thinking->isEnabled(),
                  "negative capability did not update suggestions for another model");
            selected->setCurrentText("local-model");
            check(effort->currentText() == "custom-retained", "switching models lost saved custom effort");
            status = 503;
            payload = R"({"error":{"message":"fixture discovery unavailable"}})";
            fetch();
            check(effort->findText("vendor-deep") >= 0 && effort->currentText() == "custom-retained",
                  "failed refresh discarded known capabilities or changed selection");
            status = 200;
            QMetaObject::invokeMethod(window.settingsView(), "onSave", Qt::DirectConnection);
            const auto options = AiRequestOptions::fromSettings(settings);
            check(options.modelMetadata == richMetadata, "runtime did not receive the exact model metadata snapshot");
            for (auto* scroll : window.settingsView()->findChildren<QScrollArea*>()) {
                if (!scroll->isAncestorOf(model)) continue;
                scroll->ensureWidgetVisible(model);
                settle();
                window.grab().save(output + "/ai-capabilities.png");
                break;
            }
            QMetaObject::invokeMethod(window.settingsView(), "onRevert", Qt::DirectConnection);
            selector.refresh();
            check(effort->findText("vendor-deep") >= 0 && effort->currentText() == "custom-retained",
                  "capability cache and explicit effort did not survive settings reload");
        }
    }

    // Optional values: absence differs from explicit zero, across all provider presets.
    for (const QString& pid : {"custom", "openai", "kimi", "glm", "deepseek"}) {
        auto p = makeParams("k", base, pid);
        p.modelMetadata = richMetadata;
        QString error;
        const auto body = ApiClient::buildRequestBody(p, true, &error);
        check(error.isEmpty() && body.size() == 3 && !body.contains("stream_options"),
              "automatic request must contain only model/messages/stream: " + pid);
    }
    auto explicitParams = makeParams({}, base);
    explicitParams.enabledParameters = "temperature,top_p,frequency_penalty,presence_penalty,seed,max_tokens";
    explicitParams.temperature = 0.0;
    explicitParams.topP = 0.0;
    explicitParams.seed = 0;
    explicitParams.reasoningEffort = "vendor-ultra";
    explicitParams.maxTokensField = "max_completion_tokens";
    explicitParams.maxTokens = 90000;
    QString configError;
    auto body = ApiClient::buildRequestBody(explicitParams, false, &configError);
    check(configError.isEmpty() && body.contains("seed") && body["seed"].toInt() == 0
          && body["top_p"].toDouble() == 0.0 && body["frequency_penalty"].toDouble() == 0.0,
          "explicit zero parameters were omitted");
    check(body["reasoning_effort"] == "vendor-ultra" && body["max_completion_tokens"].toInt() == 90000,
          "explicit effort or output budget was silently remapped/clamped");
    explicitParams.extraBody = R"({"temperature":null,"reasoning_effort":"custom","thinking":{"type":"adaptive"}})";
    body = ApiClient::buildRequestBody(explicitParams, true, &configError);
    check(configError.isEmpty() && !body.contains("temperature")
          && body["reasoning_effort"] == "custom"
          && body["thinking"].toObject()["type"] == "adaptive", "JSON override precedence failed");
    payload = R"({"choices":[{"message":{"content":"hello"}}]})";
    api.chatCreate(explicitParams);
    const auto actual = QJsonDocument::fromJson(
        lastRequest.mid(lastRequest.indexOf("\r\n\r\n") + 4)).object();
    check(actual == ApiClient::buildRequestBody(explicitParams, false),
          "actual HTTP request differs from preview");
    for (const QString& invalid : {QString("[]"), QString("{broken"),
            QString(R"({"messages":[]})"), QString(R"({"stream":false})"),
            QString(R"({"model":"other"})"), QString(R"({"max_tokens":10})")}) {
        explicitParams.extraBody = invalid;
        ApiClient::buildRequestBody(explicitParams, true, &configError);
        check(!configError.isEmpty(), "invalid/reserved/conflicting JSON accepted: " + invalid);
    }
    explicitParams.extraBody = "[]";
    lastRequest.clear();
    check(api.chatCreate(explicitParams).errorCode != 0 && lastRequest.isEmpty(),
          "invalid configuration reached the network");
    int configFailures = 0;
    api.chatCreateStream(explicitParams, [&](const QString&, const QString&, bool final, int code, const QString&) {
        if (final && code != 0) ++configFailures;
    });
    check(configFailures == 1 && lastRequest.isEmpty(), "stream configuration failure callback incorrect");
    auto qwen = makeParams({}, base, "qwen");
    qwen.thinking = "off";
    body = ApiClient::buildRequestBody(qwen, false, &configError);
    check(body.contains("enable_thinking") && !body["enable_thinking"].toBool(),
          "explicit Qwen thinking field format incorrect");
    qwen.provider = "custom";
    ApiClient::buildRequestBody(qwen, false, &configError);
    check(!configError.isEmpty(), "unknown thinking format was guessed");
    qwen.thinkingFormat = "thinking";
    body = ApiClient::buildRequestBody(qwen, false, &configError);
    check(configError.isEmpty() && body["thinking"].toObject()["type"] == "disabled",
          "explicit thinking format failed");
    qwen.thinkingFormat = "auto";
    qwen.modelMetadata = richMetadata;
    qwen.enabledParameters = "max_tokens";
    body = ApiClient::buildRequestBody(qwen, false, &configError);
    check(configError.isEmpty() && body["enable_thinking"] == false
          && body.contains("max_completion_tokens") && !body.contains("reasoning_effort"),
          "upstream field suggestions failed or materialized the upstream default effort");
    qwen.thinkingFormat = "thinking";
    qwen.maxTokensField = "max_tokens";
    body = ApiClient::buildRequestBody(qwen, false, &configError);
    check(configError.isEmpty() && body.contains("thinking") && body.contains("max_tokens")
          && !body.contains("enable_thinking") && !body.contains("max_completion_tokens"),
          "upstream metadata overrode explicit field formats");
    const auto metadataResult = ApiClient::parseModels(QJsonDocument::fromJson(
        R"({"data":[{"id":"m","context_length":128000,"supported_parameters":["temperature"]},{"id":"plain"}]})").object());
    check(metadataResult.metadata["m"].toObject()["context_length"].toInt() == 128000
          && !metadataResult.metadata["plain"].toObject().contains("context_length"),
          "model metadata lost or unknown capability fabricated");
    const auto zeroSettings = AiRequestOptions::fromProfile(QJsonObject{{"ai_top_p", 0.0}, {"ai_reasoning_effort", "vendor-ultra"},
                                      {"ai_max_tokens", 2000000}});
    check(zeroSettings.topP == 0 && zeroSettings.reasoningEffort == "vendor-ultra"
          && zeroSettings.maxTokens == 2000000, "settings silently altered explicit model options");
    payload = "data:{\"choices\":[{\"delta\":{\"content\":\"stream\"}}]}\n\ndata: [DONE]\n\n";
    QString stream;
    int partialChunks = 0;
    int finalChunks = 0;
    const int streamCode = api.chatCreateStream(makeParams("fixture-key", base),
        [&](const QString& content, const QString&, bool final, int code, const QString&) {
            if (final) ++finalChunks;
            else ++partialChunks;
            if (final && code == 0) stream = content;
        });
    check(streamCode == 0 && stream == "stream", "SSE data without a space failed");
    check(partialChunks == 1 && finalChunks == 1, "SSE content must emit incremental and one final callback");
    payload = "data: {\"choices\":[{\"delta\":{\"content\":\"tail\"}}]}";
    stream.clear();
    api.chatCreateStream(makeParams({}, base),
        [&](const QString& content, const QString&, bool final, int code, const QString&) {
            if (final && code == 0) stream = content;
        });
    check(stream == "tail", "SSE final line without newline was lost");
    status = 500;
    payload = R"({"error":{"message":"fixture server failure"}})";
    QString streamError;
    api.chatCreateStream(makeParams({}, base),
        [&](const QString&, const QString&, bool final, int code, const QString& error) {
            if (final && code != 0) streamError = error;
        });
    check(streamError.contains("fixture server failure"), "SSE consumed HTTP error details");
    {
        AiRequestOptions ai;
        ai.apiBase = base;
        ai.model = QStringLiteral("fixture-model");
        ai.timeout = 2;
        ai.maxTokens = 128;
        ai.streamThinking = true;
        TranslationRequest request;
        request.parts.append(TranslationRequest::Part{"fixture", {}});
        request.language = "English";
        request.promptTemplate = "{source_text}";
        TranslationService service(request, ai);
        int errors = 0;
        QObject::connect(&service, &TranslationService::error, &window,
                         [&](const QString&) { ++errors; });
        service.start();
        QElapsedTimer deadline;
        deadline.start();
        while (service.isRunning() && deadline.elapsed() < 4000) settle(20);
        service.requestCancel();
        service.wait();
        settle(20);
        check(errors == 1, "streaming translation emitted duplicate error notifications");
    }
    status = 401;
    payload = R"({"error":{"message":"fixture unauthorized"}})";
    check(api.chatCreate(makeParams("fixture-key", base)).errorCode != 0, "HTTP error reported success");
    stall = true;
    std::atomic<int> cancel{1};
    QElapsedTimer cancellation;
    cancellation.start();
    auto cancelled = makeParams("fixture-key", base);
    cancelled.cancelFlag = &cancel;
    check(api.chatCreate(cancelled).errorCode != 0,
          "cancelled request reported success");
    check(cancellation.elapsed() < 1500, "request cancellation did not stop promptly");

    auto* translation = window.findChild<TranslationPage*>();
    settings.ai.providers.first().key = "fixture-key";
    settings.ai.providers.first().base = base;
    settings.ai.providers.first().model = "fixture-model";
    settings.ai.providers.first().timeout = 10;
    settings.close_to_tray = QVariant();
    window.show();
    if (translation) {
        QMetaObject::invokeMethod(translation, "clearWorkspace", Qt::DirectConnection);
        translation->findChild<QTextEdit*>("translationSource")->setPlainText("fixture source");
        QMetaObject::invokeMethod(translation, "onTranslate", Qt::DirectConnection);
        settle(150);
        check(window.isBusy(), "translation fixture did not start");
        cancelTimer.start(30);
        window.close();
        settle(150);
        cancelTimer.stop();
        check(window.isVisible() && window.isBusy(), "cancel close interrupted translation");
        QMetaObject::invokeMethod(translation, "clearWorkspace", Qt::DirectConnection);
        settle(300);
    } else check(false, "translation tool page missing");

    const QString tessdata = OcrEngine::findTessdataDir();
    if (!tessdata.isEmpty() && QFile::exists(LanguagePacks::path(tessdata, "eng"))) {
        // Reproduce default languages with only English installed. Saving must
        // match visible checkboxes, otherwise both screenshot actions are blocked.
        const QString ocrModels = temp.filePath("ocr/tessdata");
        check(QDir().mkpath(ocrModels), "could not create OCR language fixture directory");
        check(QFile::copy(LanguagePacks::path(tessdata, "eng"), ocrModels + "/eng.traineddata"),
              "could not copy English OCR fixture");
        const QString defaults = Settings(Settings::defaultsDict()).ai_ocr_langs;
        OcrLangManager languages(defaults, temp.filePath("ocr"), nullptr);
        check(languages.getSelectedLangs() == "eng",
              "initial OCR selection includes invisible missing languages or ignores tessdata child");
        for (auto* checkbox : languages.findChildren<QCheckBox*>()) checkbox->setChecked(false);
        check(languages.getSelectedLangs().isEmpty(), "empty OCR selection silently enabled English");
        languages.reload(defaults, ocrModels);
        check(languages.getSelectedLangs() == "eng", "reloaded OCR selection includes missing languages");
        languages.reload(defaults, temp.filePath("missing-models"));
        check(languages.getSelectedLangs().isEmpty(), "directory change retained unavailable OCR languages");

        auto* languageList = window.settingsView()->findChild<OcrLangManager*>();
        check(languageList != nullptr, "OCR language settings control missing");
        if (languageList) {
            languageList->reload(defaults, ocrModels);
            QMetaObject::invokeMethod(window.settingsView(), "onSave", Qt::DirectConnection);
            check(settings.ai_ocr_langs == "eng", "settings save retained hidden default OCR languages");
            Settings restored(settings.toDict());
            check(restored.ai_ocr_langs == "eng", "OCR selection did not survive settings serialization");
        }
        OcrEngine engine;
        check(engine.init({}, defaults), "in-memory default OCR packs failed to load");
        check(engine.init(ocrModels, settings.ai_ocr_langs), "saved OCR language selection failed to initialize");
        QImage sample(640, 120, QImage::Format_RGB888);
        sample.fill(Qt::white);
        { QPainter painter(&sample); QFont font("Arial"); font.setPixelSize(50);
          painter.setFont(font); painter.setPen(Qt::black); painter.drawText(20, 80, "HELLO WORLD"); }
        const QString recognized = engine.extractText(sample.constBits(), sample.width(), sample.height(), 3, sample.bytesPerLine());
        check(recognized.contains("HELLO", Qt::CaseInsensitive), "OCR could not recognize generated fixture");
        QImage empty(240, 100, QImage::Format_RGB888);
        empty.fill(Qt::white);
        check(!recognizeImage(empty, "eng", {}).error.isEmpty(), "empty OCR text reported success");
        check(!engine.init(ocrModels, "eng+kor"), "partially installed language set accepted");
        check(!engine.init(temp.filePath("missing-models"), "eng"), "OCR reused a different model directory");
    } else failures << "bundled English OCR data missing";

    window.show();
    SnapUi::applyThemeMode(SnapUi::ThemeMode::Light);
    window.resize(900, 600);
    window.navigation(window.property("tool.translate").toString());
    settle(800);
    if (translation) {
        QPixmap sample(560, 150);
        sample.fill(Qt::white);
        {
            QPainter painter(&sample);
            QFont font("Arial");
            font.setPixelSize(52);
            painter.setFont(font);
            painter.drawText(sample.rect(), Qt::AlignCenter, "Offline mode");
        }
        translation->input()->setImage(sample);
        QElapsedTimer wait;
        wait.start();
        while (translation->isBusy() && wait.elapsed() < 10000) settle(20);
        window.grab().save(output + "/image-translation-small.png");
        auto* switchLayout = translation->findChild<QPushButton*>("translationLayout");
        switchLayout->click();
        settle();
        window.grab().save(output + "/translation-bottom-small.png");
        auto* thumbnail = translation->findChild<QToolButton*>("translationThumbnail");
        check(thumbnail && !thumbnail->visibleRegion().isEmpty(),
              "small bottom layout left no room for a screenshot");
        switchLayout->click();
        QMetaObject::invokeMethod(translation, "clearWorkspace", Qt::DirectConnection);
    }
    window.showSettings("ai");
    settle(450);
    window.grab().save(output + "/settings-small-light.png");
    window.navigation(window.property("tool.translate").toString());
    settle(450);
    window.grab().save(output + "/translate-small-light.png");
    check(translation && translation->findChild<AiModelSelector*>(), "text translation did not embed shared AI controls");
    {
        QPixmap sample(640, 200);
        sample.fill(Qt::white);
        { QPainter painter(&sample); painter.setPen(Qt::black);
          painter.drawText(sample.rect(), Qt::AlignCenter, "Screenshot translation preview"); }
        TranslateWindow screenshot(sample, &settings, false, &notify);
        screenshot.resize(900, 620);
        screenshot.show();
        settle(600);
        auto* screenshotControls = screenshot.findChild<AiModelSelector*>();
        check(screenshotControls && screenshotControls->isVisible(), "screenshot translation controls are missing or hidden behind an empty page");
        check(!screenshot.isBusy(), "screenshot quick controls did not finish local OCR");
        screenshot.grab().save(output + "/screenshot-translate-small-light.png");
        screenshot.hide();
    }
    if (!failures.isEmpty()) qCritical().noquote() << failures.join('\n');
    else qInfo() << "Regression checks passed: close lifecycle and active translation, settings, capture, PNG/JPG/BMP, Qt-Leptonica JPEG interoperability, OCR, JSON/SSE/HTTP/cancellation.";
    QFile report(output + "/results.txt");
    if (report.open(QIODevice::WriteOnly)) report.write(failures.isEmpty() ? QByteArray("PASS\n") : failures.join('\n').toUtf8());
    window.hide();
    Q_UNUSED(app);
    return failures.isEmpty() ? 0 : 1;
}
