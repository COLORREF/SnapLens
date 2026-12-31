#include "ui/dialogs/close_dialog.h"
#include "visual_checks.h"
#include "settings.h"
#include "notify/notify_manager.h"
#include "ui/main_window.h"
#include "ui/capture_options.h"
#include "ui/image_input.h"
#include "ocr/language_packs.h"
#include "ocr/ocr_window.h"
#include "ui/settings/ocr_lang_manager.h"
#include "translate/translation_page.h"
#include "translate/translate_window.h"
#include "translate/translation_composer.h"
#include <QClipboard>
#include <QTextEdit>
#include <QSplitter>
#include "ui/settings/settings_view.h"
#include "ui/setup_wizard.h"
#include "ui/snapkit.h"
#include "capture/toolbar.h"
#include "ui/ela_widgets.h"

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QKeyEvent>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QPlainTextEdit>
#include <QScreen>
#include <QTemporaryDir>
#include <QScrollArea>
#include <QScrollBar>
#include <QSystemTrayIcon>
#include <QThread>
#include <QTimer>

namespace {

/// 让界面稳定并推进动画：ElaWindow 的页面切换是时间驱动的过渡动画，
/// 只跑 processEvents 不消耗真实时间会永远停在旧页面，因此这里按毫秒等待。
void settle(QWidget* widget, int millis = 120)
{
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < millis) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        QThread::msleep(5);
        if (widget) widget->repaint();
    }
}

// 使用真实语言包按钮打开弹窗，只检查选择和链接激活，不修改剪贴板或启动浏览器。
void checkDownloadDialog(QWidget* modal, const QString& path, QStringList& failures)
{
    const bool dark = eTheme->getThemeMode() == ElaThemeType::Dark;
    modal->grab().save(dark ? "regression/download-dark.png" : "regression/download-light.png");
    if (modal->findChild<QScrollArea*>() || modal->width() > modal->screen()->availableGeometry().width())
        failures << "下载确认框出现滚动区或超出屏幕";

    const QString url = "https://cdn.jsdelivr.net/gh/tesseract-ocr/tessdata_fast@main/chi_tra.traineddata";
    const auto fields = modal->findChildren<ElaLineEdit*>();
    if (fields.size() != 2) failures << "下载地址和保存位置未分行展示";
    for (auto* field : fields) {
        const auto expected = field->accessibleName() == "下载地址" ? url : path;
        QKeyEvent select(QEvent::KeyPress, Qt::Key_Right, Qt::ShiftModifier);
        QApplication::sendEvent(field, &select);
        if (!field->isReadOnly() || field->text() != expected || field->selectedText() != expected.left(1))
            failures << "地址或路径不完整，或不能手动选取部分文字";
        QKeyEvent end(QEvent::KeyPress, Qt::Key_End, Qt::NoModifier);
        QApplication::sendEvent(field, &end);
        if (field->cursorPosition() != expected.size()) failures << "无法横向查看末尾";
    }

    const QString repo = "https://github.com/tesseract-ocr/tessdata_fast";
    QString activated;
    for (auto* link : modal->findChildren<SnapUi::TextLabel*>()) {
        if (!link->openExternalLinks()) continue;
        link->setOpenExternalLinks(false);
        const auto connection = QObject::connect(link, &QLabel::linkActivated, link,
            [&](const QString& address) { activated = address; });
        const QPoint pos(14, link->height() / 2);
        for (auto type : {QEvent::MouseButtonPress, QEvent::MouseButtonRelease}) {
            QMouseEvent event(type, pos, link->mapToGlobal(pos), Qt::LeftButton,
                              type == QEvent::MouseButtonPress ? Qt::LeftButton : Qt::NoButton, Qt::NoModifier);
            QApplication::sendEvent(link, &event);
        }
        QObject::disconnect(connection);
        link->setSelection(0, repo.size());
        if (!link->textInteractionFlags().testFlag(Qt::TextSelectableByMouse) || link->selectedText() != repo)
            failures << "源仓库未显示完整可选地址";
    }
    if (activated != repo) failures << "GitHub 仓库链接未指向语言包源仓库";
}

int checkOcrPaste()
{
    auto fail = [](const char* message) {
        qCritical("%s", message);
        return 1;
    };
    if (QGuiApplication::platformName() != "offscreen") return fail("OCR paste requires an isolated clipboard");
    auto waitFor = [](auto ready, int timeout = 2000) {
        QElapsedTimer deadline;
        deadline.start();
        while (!ready() && deadline.elapsed() < timeout) settle(nullptr, 15);
        return ready();
    };
    Settings settings(Settings::defaultsDict());
    settings.setPersistenceEnabled(false);
    settings.ocr_tessdata_dir.clear();
    settings.ai_ocr_langs = "eng";
    const auto models = LanguagePacks::directory(settings.ocr_tessdata_dir);
    if (models != QDir(QCoreApplication::applicationDirPath()).filePath("tessdata")
        || !LanguagePacks::ready(models, "chi_sim+eng+jpn+kor"))
        return fail("Default OCR directory or bundled languages missing");
    NotifyManager notify;
    notify.setSettings(&settings);
    MainWindow window(&settings, &notify);
    window.resize(900, 600);
    window.show();
    window.activateWindow();
    settle(&window);
    auto* page = window.findChild<OcrPage*>();
    if (!page) return fail("Missing OCR page");
    auto* paste = page->findChild<QPushButton*>("pasteImage");
    auto* result = page->findChild<QPlainTextEdit*>();
    if (!paste || !result) return fail("Missing OCR paste button or result");

    QImage image(540, 120, QImage::Format_RGB32);
    image.fill(Qt::white);
    {
        QPainter painter(&image);
        QFont font("Arial");
        font.setPixelSize(50);
        painter.setFont(font);
        painter.drawText(20, 80, "HELLO WORLD");
    }
    auto* clipboard = QGuiApplication::clipboard();
    clipboard->setImage(image);
    auto pressPaste = [](QWidget* target) {
        QKeyEvent key(QEvent::KeyPress, Qt::Key_V, Qt::ControlModifier);
        QApplication::sendEvent(target, &key);
    };
    pressPaste(&window);
    if (!page->input()->image().isNull()) return fail("Hidden OCR page intercepted paste");
    window.navigation(window.property("tool.ocr").toString());
    if (!waitFor([&] { return paste->isVisible() && window.isActiveWindow(); }))
        return fail("OCR paste button is hidden or window is inactive");
    QDir().mkpath("regression");
    page->grab().save("regression/ocr-empty.png");
    result->setFocus();
    pressPaste(result);
    if (!page->isBusy() || paste->isEnabled() || page->input()->image().size() != image.size())
        return fail("Ctrl+V in OCR result did not start recognition");
    const auto original = page->input()->image().cacheKey();
    clipboard->setImage(image.scaledToWidth(120));
    pressPaste(result);
    paste->click();
    if (page->input()->image().cacheKey() != original) return fail("Busy OCR accepted another image");
    if (!waitFor([&] { return !page->isBusy(); }, 10000)) return fail("Pasted image recognition timed out");
    const auto recognized = result->toPlainText();
    if (!paste->isEnabled() || !recognized.contains("HELLO")) return fail("Pasted image was not recognized");
    page->grab().save("regression/ocr-pasted.png");

    clipboard->setText("plain text");
    paste->click();
    QTemporaryDir files;
    const auto path = files.filePath("picture.png");
    if (!files.isValid() || !image.save(path)) return fail("Cannot create local paste fixture");
    const auto file = QUrl::fromLocalFile(path);
    auto* multiple = new QMimeData;
    multiple->setUrls({file, file});
    multiple->setImageData(image.scaledToWidth(120));
    clipboard->setMimeData(multiple);
    paste->click();
    if (page->input()->image().cacheKey() != original || result->toPlainText() != recognized)
        return fail("Invalid paste replaced the OCR result");
    settings.ocr_tessdata_dir = files.path();
    if (LanguagePacks::ready(LanguagePacks::directory(files.path()), "eng"))
        return fail("Custom OCR directory unexpectedly inherited bundled English");
    auto* single = new QMimeData;
    single->setUrls({file});
    clipboard->setMimeData(single);
    paste->click();
    if (page->input()->image().cacheKey() == original || page->isBusy() || !result->toPlainText().isEmpty())
        return fail("Local file paste did not replace the image or clear stale text");

    settings.ocr_tessdata_dir.clear();
    const auto source = QPixmap::fromImage(image);
    OcrWindow popup(source, &settings);
    auto* copy = popup.findChild<QPushButton*>("copyImage");
    if (!copy || !copy->isEnabled() || popup.findChild<QPushButton*>("pasteImage"))
        return fail("Screenshot OCR must offer copy instead of paste during recognition");
    popup.show();
    popup.activateWindow();
    auto* popupPage = popup.findChild<OcrPage*>();
    if (!popupPage || !waitFor([&] { return popupPage->isVisible() && popup.isActiveWindow(); }))
        return fail("OCR popup did not become visible and active");
    if (!waitFor([&] { return !popup.isBusy(); }, 10000)) return fail("Screenshot OCR timed out");
    auto* popupText = popupPage->findChild<QPlainTextEdit*>();
    if (!popupText || !popupText->toPlainText().contains("HELLO")) return fail("Screenshot OCR lost text");
    popupPage->grab().save("regression/ocr-screenshot.png");
    clipboard->setImage(image.scaledToWidth(320));
    pressPaste(&popup);
    if (popupPage->input()->image().cacheKey() != source.cacheKey() || page->input()->image().width() != image.width()
        || popupPage->input()->accepts(clipboard->mimeData()))
        return fail("Paste reached a screenshot or an inactive OCR page");
    copy->click();
    if (clipboard->image().convertToFormat(image.format()) != image || popup.isBusy())
        return fail("Screenshot OCR did not copy original pixels");
    popupText->selectAll();
    QKeyEvent copyText(QEvent::KeyPress, Qt::Key_C, Qt::ControlModifier);
    QApplication::sendEvent(popupText, &copyText);
    if (clipboard->text() != popupText->toPlainText()) return fail("Ctrl+C no longer copies selected OCR text");
    popup.hide();

    settings.ai_prefer_image = true;
    TranslateWindow translation(source, &settings, false);
    translation.show();
    translation.activateWindow();
    auto* composer = translation.findChild<TranslationComposer*>();
    auto* originalImage = translation.findChild<QPushButton*>("copyImage");
    auto* route = translation.findChild<QComboBox*>("screenshotInput");
    auto* editor = translation.findChild<QTextEdit*>("translationSource");
    if (!composer || !originalImage || !editor || !route ||
        !waitFor([&] { return originalImage->isVisible() && translation.isActiveWindow(); }))
        return fail("Screenshot translation has no copy action");
    if (composer->acceptDrops() || composer->findChild<QToolButton*>("chooseImage")
        || composer->findChild<QToolButton*>("removeTranslationImage") || !composer->sendsImage())
        return fail("Screenshot translation exposes image replacement actions");
    clipboard->setImage(image.scaledToWidth(320));
    pressPaste(editor);
    if (composer->imageCount() != 1 || composer->input()->image().cacheKey() != source.cacheKey())
        return fail("Translation paste replaced or appended a screenshot");
    clipboard->setText("before");
    pressPaste(editor);
    originalImage->click();
    if (editor->toPlainText() != "before" || clipboard->image().convertToFormat(image.format()) != image)
        return fail("Translation lost text paste or failed to copy original pixels");
    route->setCurrentIndex(0);
    if (!waitFor([&] { return !translation.isBusy(); }, 10000)) return fail("Translation OCR timed out");
    auto* corrected = translation.findChild<QTextEdit*>("translationOcrText");
    if (!corrected || !corrected->toPlainText().contains("HELLO")) return fail("Missing editable OCR source");
    corrected->selectAll();
    clipboard->setText("HELLO WORLD");
    pressPaste(corrected);
    originalImage->click();
    if (corrected->toPlainText() != "HELLO WORLD" || clipboard->image().convertToFormat(image.format()) != image)
        return fail("Copying the screenshot changed the OCR correction or copied a thumbnail");
    composer->grab().save("regression/translation-screenshot.png");
    return 0;
}

// Ctrl+V 的按键处理结束时旧编辑框可能重新绘制插入光标，仅检查焦点不足以发现。
int checkTranslationPaste()
{
    auto fail = [](const char* message) {
        qCritical("%s", message);
        return 1;
    };
    if (QGuiApplication::platformName() != "offscreen") return fail("Paste test requires an isolated clipboard");
    QApplication::setCursorFlashTime(0);
    Settings settings(Settings::defaultsDict());
    settings.setPersistenceEnabled(false);
    settings.ai_prefer_image = true;
    CaptureOptions options(&settings, nullptr);
    TranslationComposer composer(&settings, &options, nullptr);
    composer.resize(480, 600);
    composer.show();
    composer.activateWindow();
    auto* first = composer.findChild<QTextEdit*>("translationSource");
    if (!first) return fail("Missing translation editor");
    first->setFocus();
    settle(&composer, 50);

    QImage image(180, 50, QImage::Format_RGB32);
    image.fill(Qt::white);
    QGuiApplication::clipboard()->setImage(image);
    auto paste = [&](QTextEdit* edit) {
        QKeyEvent key(QEvent::KeyPress, Qt::Key_V, Qt::ControlModifier);
        QApplication::sendEvent(edit, &key);
        settle(&composer, 30);
        return qobject_cast<QTextEdit*>(QApplication::focusWidget());
    };
    auto* middle = paste(first);
    if (!middle || middle == first || composer.imageCount() != 1)
        return fail("First paste did not focus a new editor");
    auto* last = paste(middle);
    if (!last || last == middle || last == first || composer.imageCount() != 2)
        return fail("Second paste did not focus the final editor");
    auto render = [middle] { return middle->viewport()->grab().toImage(); };
    const auto afterPaste = render();
    first->setFocus();
    const auto afterSwitch = render();
    middle->setFocus();
    const auto focused = render();
    first->setFocus();
    const auto blurred = render();
    if (focused == blurred) return fail("Focused and inactive editor carets are indistinguishable");
    if (afterPaste != blurred || afterSwitch != blurred)
        return fail("Inactive editor between images retained its caret after Ctrl+V");

    middle->setFocus();
    QGuiApplication::clipboard()->setText("between");
    if (paste(middle) != middle || middle->toPlainText() != "between" || composer.imageCount() != 2)
        return fail("Text paste changed focus or lost the text between images");
    return 0;
}

} // namespace

std::optional<int> runUiChecks(QApplication& app)
{
    if (app.arguments().contains("--ui-smoke-ocr-paste")) return checkOcrPaste();
    if (app.arguments().contains("--ui-smoke-translation-paste")) return checkTranslationPaste();

    // 非持久化的对话框回归检查：自动点击确认/取消及本页重置。
    // 它不调用“恢复全部默认”，因此不会改写用户实际配置。
    if (app.arguments().contains(QStringLiteral("--ui-smoke-dialogs"))) {
        auto* testSettings = new Settings(Settings::defaultsDict());
        testSettings->setPersistenceEnabled(false);
        auto* testNotify = new NotifyManager();
        testNotify->setSettings(testSettings);
        auto* window = new MainWindow(testSettings, testNotify);
        window->show();
        auto* wizard = new SetupWizard(testNotify);
        wizard->show();

        QTimer::singleShot(200, &app, [=, &app] {
            bool ok = true;
            int failureCode = 0;
            QStringList failures;
            const auto initialTheme = eTheme->getThemeMode();
            QMetaObject::invokeMethod(wizard, "themeChangeButtonClicked");
            if (eTheme->getThemeMode() == initialTheme) {
                ok = false; failureCode |= 1; failures << "向导主题按钮未切换";
            }
            auto* layoutButton = window->findChild<QPushButton*>("translationLayout");
            auto* splitter = window->findChild<QSplitter*>("translationSplitter");
            if (layoutButton && splitter) {
                const auto orientation = splitter->orientation();
                layoutButton->click();
                if (splitter->orientation() == orientation) {
                    ok = false; failures << "翻译布局未切换";
                }
                layoutButton->click();
            } else {
                ok = false; failures << "缺少翻译布局控件";
            }
            QDir().mkpath("regression");
            auto clickModal = [&app, &ok, &failures](const QString& choice, bool remember = false, QString path = {}) {
                QTimer::singleShot(90, &app, [choice, remember, path, &ok, &failures] {
                    auto* modal = QApplication::activeModalWidget();
                    if (!modal) { ok = false; failures << "没有活动确认弹窗"; return; }
                    if (auto* close = qobject_cast<CloseDialog*>(modal)) {
                        close->grab().save("regression/close-choice.png");
                        if (auto* box = close->findChild<ElaCheckBox*>(); remember && box) box->click();
                    } else if (!qobject_cast<ElaContentDialog*>(modal)) {
                        ok = false; failures << "确认弹窗未使用 ElaContentDialog";
                    } else if (modal->windowTitle() == QStringLiteral("退出 SnapLens？")) {
                        if (modal->width() > 340 || modal->height() > 156 || modal->findChild<QScrollArea*>()) {
                            ok = false; failures << "短退出提示尺寸过大或包含多余滚动区";
                        }
                        const bool dark = eTheme->getThemeMode() == ElaThemeType::Dark;
                        modal->grab().save(dark ? "regression/exit-dark.png" : "regression/exit-light.png");
                    } else if (!path.isEmpty()) {
                        checkDownloadDialog(modal, path, failures);
                        if (!failures.isEmpty()) ok = false;
                    } else if (modal->windowTitle() == QStringLiteral("长提示")) {
                        auto* scroll = modal->findChild<QScrollArea*>();
                        if (!scroll || scroll->verticalScrollBar()->maximum() == 0) {
                            ok = false; failures << "长提示文字没有可滚动区域";
                        }
                        modal->grab().save("regression/long-confirm.png");
                    }
                    for (auto* button : modal->findChildren<ElaPushButton*>()) {
                        if (button->text() == choice && button->isVisible() && button->isEnabled()) {
                            button->click();
                            return;
                        }
                    }
                    ok = false;
                    failures << QString("未找到按钮：%1").arg(choice);
                    modal->close();
                });
            };

            clickModal("取消");
            wizard->reject();
            if (!wizard->isVisible()) { ok = false; failureCode |= 2; failures << "取消后向导关闭"; }
            clickModal("确定");
            wizard->reject();
            if (wizard->isVisible()) { ok = false; failureCode |= 4; failures << "确认后向导仍可见"; }

            clickModal("退出程序", true);
            const auto [toTray, remember] = CloseDialog::ask(window);
            if (!toTray.isValid() || toTray.toBool() || !remember) {
                ok = false; failures << "关闭窗口未返回退出并记住选择";
            }
            if (QSystemTrayIcon::isSystemTrayAvailable()) {
                clickModal("后台运行");
                const auto [background, persist] = CloseDialog::ask(window);
                if (!background.toBool() || persist) {
                    ok = false; failures << "关闭窗口未返回仅本次后台运行";
                }
            }
            clickModal("退出程序");
            if (!window->confirmExit()) {
                ok = false; failures << "退出确认返回取消";
            }

            SnapUi::applyThemeMode(SnapUi::ThemeMode::System);
            clickModal("取消");
            if (window->confirmExit()) {
                ok = false; failures << "取消托盘退出返回确定";
            }

            window->showSettings();
            settle(window, 450);
            auto* settings = window->settingsView();
            settings->selectPage(0);
            bool foundReset = false;
            for (auto* widget : QApplication::allWidgets()) {
                auto* button = qobject_cast<ElaPushButton*>(widget);
                if (!button || button->text() != QStringLiteral("恢复本页默认")) continue;
                clickModal("确定");
                button->click();
                foundReset = true;
                break;
            }
            if (!foundReset) { ok = false; failureCode |= 8; failures << "未找到本页重置按钮"; }

            QTemporaryDir temp;
            for (const auto theme : {SnapUi::ThemeMode::Dark, SnapUi::ThemeMode::Light}) {
                SnapUi::applyThemeMode(theme);
                const auto dir = theme == SnapUi::ThemeMode::Dark ? temp.filePath("tessdata")
                    : temp.filePath(QStringLiteral("扩展目录/").repeated(16) + "tessdata");
                OcrLangManager languages({}, dir, testNotify, window);
                bool opened = false;
                for (auto* button : languages.findChildren<ElaPushButton*>()) {
                    if (button->accessibleName() != "下载中文繁体语言包") continue;
                    clickModal("取消", false, QDir::toNativeSeparators(dir + "/chi_tra.traineddata"));
                    button->click();
                    opened = true;
                    break;
                }
                if (!opened || QDir(dir).exists()) {
                    ok = false; failures << "未找到语言包按钮或取消后仍创建了下载目录";
                }
            }

            // 其他通用长消息仍然需要滚动兜底。
            const auto longMessage = QStringLiteral("需要完整展示的长提示文字。\n").repeated(24);
            clickModal("取消");
            if (testNotify->confirm("长提示", longMessage, window)) {
                ok = false; failures << "长提示取消返回确定";
                failureCode |= 16;
            }
            clickModal("确定");
            if (!testNotify->confirm("长提示", longMessage, window)) {
                ok = false; failures << "长提示确定返回取消";
                failureCode |= 32;
            }
            if (!failures.isEmpty()) qWarning().noquote() << failures.join("; ");
            app.exit(ok ? 0 : 64 + failureCode);
        });
        return app.exec();
    }

    // 开发者用的视觉回归工具：绕过持久化设置，渲染主窗口、窗口内设置页的
    // 每一页、以及首次运行引导的每一步，随后直接退出，不修改用户数据。
    const QString snapshotPrefix = QStringLiteral("--ui-snapshot-dir=");
    for (const QString& arg : app.arguments()) {
        if (!arg.startsWith(snapshotPrefix)) continue;
        const QString outputDir = QDir::cleanPath(arg.mid(snapshotPrefix.size()));
        QDir().mkpath(outputDir);

        auto* previewSettings = new Settings(Settings::defaultsDict());
        previewSettings->setPersistenceEnabled(false);
        auto* previewNotify = new NotifyManager();
        previewNotify->setSettings(previewSettings);

        auto* previewWindow = new MainWindow(previewSettings, previewNotify);
        previewWindow->show();

        QTimer::singleShot(900, previewWindow, [=] {
            settle(previewWindow, 300);
            previewWindow->grab().save(QDir(outputDir).filePath("main-window.png"));

            // 设置页已是窗口内的一页：切过去后逐页抓图
            previewWindow->showSettings();
            settle(previewWindow, 600);   // 等页面切换动画结束
            auto* nav = previewWindow->settingsView();
            const int pageCount = nav ? nav->pageCount() : 0;
            for (int i = 0; i < pageCount; ++i) {
                if (nav) nav->selectPage(i);
                settle(previewWindow);
                previewWindow->grab().save(
                    QDir(outputDir).filePath(QString("settings-%1.png").arg(i)));
            }

            auto* wizard = new SetupWizard(previewNotify);
            wizard->show();
            settle(wizard, 400);
            const int steps = wizard->stepCount();
            for (int i = 0; i < steps; ++i) {
                wizard->selectStep(i);
                settle(wizard, 250);
                wizard->grab().save(
                    QDir(outputDir).filePath(QString("wizard-%1.png").arg(i)));
            }

            // 再抓一组浅色主题的关键画面，用于核对主题切换
            SnapUi::applyThemeMode(SnapUi::ThemeMode::Light);
            settle(wizard, 300);
            wizard->selectStep(0);
            settle(wizard, 300);
            wizard->grab().save(QDir(outputDir).filePath("wizard-0-light.png"));
            wizard->hide();

            SnipToolbar toolbar(1.0);
            toolbar.show();
            settle(&toolbar, 120);
            toolbar.grab().save(QDir(outputDir).filePath("snip-toolbar.png"));
            toolbar.hide();

            if (nav) nav->selectPage(0);
            settle(previewWindow, 300);
            previewWindow->grab().save(QDir(outputDir).filePath("settings-0-light.png"));

            SnapUi::applyThemeMode(SnapUi::ThemeMode::System);
            previewWindow->hide();
            QCoreApplication::exit(0);
        });
        return app.exec();
    }

    return std::nullopt;
}
