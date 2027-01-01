#include "ui/dialogs/close_dialog.h"
#include "visual_checks.h"
#include "regression_checks.h"
#include "settings.h"
#include "notify/notify_manager.h"
#include "ui/main_window.h"
#include "ui/capture_options.h"
#include "ui/capture_results.h"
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
#include "capture/overlay.h"
#include "capture/snip_session.h"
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
#include <QPointer>
#include <QScreen>
#include <QTcpServer>
#include <QTcpSocket>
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

// 在合成屏幕上走实际的选区、按钮和快捷键路径，不注册全局热键或读取桌面。
int checkCaptureMenu()
{
    if (QGuiApplication::platformName() != "offscreen") return 1;
    Settings settings(Settings::defaultsDict());
    settings.setPersistenceEnabled(false);
    settings.copy_color_key = "Ctrl+C";
    ScreenShot shot;
    shot.geometry = QRect(0, 0, 640, 360);
    shot.pixmap = QPixmap(shot.geometry.size());
    shot.pixmap.fill(Qt::darkGray);
    using Capture::Destination;
    QWidget host;
    ImageInput ocr(&host, ImageInput::Mode::Single);
    ImageInput translation(&host, ImageInput::Mode::Multiple);
    if (ocr.captureDestination() != Destination::OcrPage
        || translation.captureDestination() != Destination::TranslationPage) return 1;
    ocr.setImage(shot.pixmap);
    if (ocr.captureDestination() != Destination::ReplaceOcr) return 1;
    for (auto* input : {&ocr, &translation}) {
        input->setBusy(true);
        if (input->captureDestination() != Destination::Standard) return 1;
    }
    using Capture::Action;
    using Capture::Actions;
    const auto both = Action::Copy | Action::Save;
    QTemporaryDir files;
    if (!files.isValid()) return 1;
    auto* clipboard = QGuiApplication::clipboard();
    const auto source = shot.pixmap.toImage().convertToFormat(QImage::Format_RGB32);
    const auto suggested = Capture::suggestFileName(files.path(), "png");
    if (!QFileInfo(suggested).fileName().startsWith("SnapLens_")
        || !Capture::saveImage(shot.pixmap, suggested)
        || QImage(suggested).convertToFormat(QImage::Format_RGB32) != source
        || Capture::suggestFileName(files.path(), "png") == suggested
        || Capture::saveImage(shot.pixmap, files.filePath("bad.unknown"))) return 1;
    const QList<Actions> outputs{Action::Pick, Action::Copy, Action::Save, Action::SaveAs,
                                 both, Action::Pick | both};
    for (auto actions : outputs) {
        const QString path = files.filePath(QString("截图/%1.png").arg(actions.toInt()));
        clipboard->setText("keep");
        if (!Capture::writeOutput(shot.pixmap, actions, path)) return 1;
        const bool saved = actions.testFlag(Action::Save) || actions == Action::SaveAs;
        if (QFileInfo::exists(path) != saved
            || (saved && QImage(path).convertToFormat(QImage::Format_RGB32) != source)) return 1;
        if (actions.testFlag(Action::Copy)) {
            if (clipboard->image().convertToFormat(QImage::Format_RGB32) != source) return 1;
        } else if (clipboard->text() != "keep") return 1;
    }
    clipboard->setText("keep");
    if (Capture::writeOutput(shot.pixmap, both, files.filePath("invalid.xyz"))
        || clipboard->image().convertToFormat(QImage::Format_RGB32) != source) return 1;
    if (settings.capture_output != "copy" || settings.ocr_capture_output != "none"
        || settings.translation_capture_output != "none") return 1;
    QDir().mkpath("regression");
    {
        SettingsView view(&settings, nullptr);
        view.resize(1080, 790);
        view.show();
        view.selectCategory("screenshot");
        settle(&view, 250);
        auto* standard = view.findChild<QComboBox*>("captureOutput");
        auto* ocrSetting = view.findChild<QComboBox*>("ocrCaptureOutput");
        auto* translationSetting = view.findChild<QComboBox*>("translationCaptureOutput");
        if (!standard || !ocrSetting || !translationSetting || !standard->isVisible()) return 1;
        standard->setCurrentIndex(standard->findData("both"));
        ocrSetting->setCurrentIndex(ocrSetting->findData("inherit"));
        translationSetting->setCurrentIndex(translationSetting->findData("none"));
        settle(&view, 100);
        view.grab().save("regression/capture-settings.png");
        if (settings.capture_output != "copy" || !QMetaObject::invokeMethod(&view, "onSave")) return 1;
        const Settings saved(settings.toDict());
        if (saved.capture_output != "both" || saved.ocr_capture_output != "inherit"
            || saved.translation_capture_output != "none") return 1;
        standard->setCurrentIndex(0);
        if (!QMetaObject::invokeMethod(&view, "onRevert") || standard->currentData() != "both") return 1;
    }
    struct Case {
        Destination destination;
        QString preference;
        Actions expected;
        QString name;
    };
    const QList<Case> cases{
        {Destination::Standard, "copy", Action::Copy, "copy"},
        {Destination::Standard, "save", Action::Save, "save"},
        {Destination::Standard, "both", both, "both"},
        {Destination::OcrPage, "none", Action::Pick, "ocr"},
        {Destination::ReplaceOcr, "inherit", Action::Pick | both, "replace"},
        {Destination::TranslationPage, "copy", Action::Pick | Action::Copy, "translate-copy"},
        {Destination::TranslationPage, "save", Action::Pick | Action::Save, "translate-save"},
        {Destination::TranslationPage, "none", Action::Pick, "translate"}};
    for (const auto& [destination, preference, confirm, name] : cases) {
        if (destination == Destination::Standard) settings.capture_output = preference;
        else if (destination == Destination::TranslationPage) settings.translation_capture_output = preference;
        else settings.ocr_capture_output = preference;
        const auto plan = Capture::Plan::fromSettings(destination, settings);
        if (plan.confirm != confirm) return 1;
        SnipOverlay overlay(shot, {}, nullptr, &settings);
        overlay.setPlan(plan);
        QList<Actions> actions;
        int colors = 0;
        QObject::connect(&overlay, &SnipOverlay::actionChosen, &overlay,
                         [&](Actions action) { actions << action; });
        QObject::connect(&overlay, &SnipOverlay::copyColorRequested, &overlay,
                         [&](const QString&) { ++colors; });
        QObject::connect(&overlay, &SnipOverlay::cancelled, &overlay, [&] { actions << Action::Cancel; });
        auto mouse = [&](QEvent::Type type, QPoint pos) {
            QMouseEvent event(type, pos, pos, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
            QApplication::sendEvent(&overlay, &event);
        };
        auto key = [&](Qt::Key code, Qt::KeyboardModifiers modifiers = Qt::NoModifier) {
            QKeyEvent event(QEvent::KeyPress, code, modifiers);
            QApplication::sendEvent(&overlay, &event);
        };
        overlay.show();
        key(Qt::Key_C, Qt::ControlModifier);
        const bool top = destination == Destination::Standard || destination == Destination::OcrPage;
        const QRect region = top ? QRect(520, 8, 110, 48) : QRect(8, 305, 103, 50);
        mouse(QEvent::MouseButtonPress, region.topLeft());
        mouse(QEvent::MouseButtonRelease, region.bottomRight());
        auto* toolbar = overlay.findChild<SnipToolbar*>();
        if (!toolbar || !toolbar->isVisible() || !overlay.rect().contains(toolbar->geometry())) {
            qCritical("Capture toolbar missing or clipped for a small selection near the edge");
            return 1;
        }
        auto* primary = toolbar->findChild<QPushButton*>("confirmCapture");
        auto* arrow = toolbar->findChild<QPushButton*>("captureMenuArrow");
        if (!primary || !arrow || primary->accessibleName() != plan.description()) return 1;
        primary->click();
        arrow->click();
        auto* menu = overlay.findChild<QWidget*>("captureActionMenu");
        if (!menu || !menu->isVisible() || !overlay.rect().contains(menu->geometry())
            || toolbar->geometry().intersects(menu->geometry()) || actions != QList<Actions>{confirm}) return 1;
        settle(toolbar, 100);
        const auto bounds = menu->geometry().united(toolbar->geometry());
        overlay.grab(bounds).save("regression/capture-" + name + ".png");
        key(Qt::Key_Down, Qt::AltModifier);
        if (menu->isVisible() || actions.size() != 1) return 1;
        arrow->click();
        const QPoint outside = top ? QPoint(10, 10) : QPoint(600, 20);
        mouse(QEvent::MouseButtonPress, outside);
        mouse(QEvent::MouseButtonRelease, outside);
        if (menu->isVisible() || !toolbar->isVisible() || actions.size() != 1) return 1;
        QList<Actions> expected{confirm};
        if (!confirm.testFlag(Action::Copy)) expected << Action::Copy;
        if (!confirm.testFlag(Action::Save)) expected << Action::Save;
        expected << Action::Pin << Action::Translate << Action::Ocr << Action::Cancel;
        for (auto* button : toolbar->findChildren<ElaIconButton*>()) {
            if (!button->isVisible() || !button->isEnabled() || button->toolTip().isEmpty()) return 1;
            button->click();
        }
        QList<Actions> once{confirm};
        if (confirm.testFlag(Action::Pick) && confirm != Action::Pick) once << Action::Pick;
        if (confirm != Action::Copy) once << Action::Copy;
        if (confirm != Action::Save) once << Action::Save;
        once << Action::SaveAs;
        for (auto* item : menu->findChildren<QPushButton*>()) {
            arrow->click();
            item->click();
            if (menu->isVisible()) return 1;
        }
        expected.append(once);
        key(Qt::Key_Down, Qt::AltModifier);
        key(Qt::Key_Down);
        key(Qt::Key_Return);
        expected << once[1];
        key(Qt::Key_C, Qt::ControlModifier);
        key(Qt::Key_S, Qt::ControlModifier);
        key(Qt::Key_S, Qt::ControlModifier | Qt::ShiftModifier);
        key(Qt::Key_Return);
        key(Qt::Key_Enter, Qt::KeypadModifier);
        mouse(QEvent::MouseButtonDblClick, region.center());
        key(Qt::Key_Down, Qt::AltModifier);
        if (!menu->isVisible()) return 1;
        key(Qt::Key_Escape);
        expected << Action::Copy << Action::Save << Action::SaveAs << confirm << confirm << confirm << Action::Cancel;
        if (actions != expected || colors != 1) {
            qCritical() << "Unexpected capture actions" << actions << "expected" << expected;
            return 1;
        }
    }
    return 0;
}

// 通过截图工具栏所用的入口创建结果，使用本机模拟服务控制翻译完成的顺序。
int checkCaptureResults()
{
    auto fail = [](const char* message) {
        qCritical("%s", message);
        return 1;
    };
    if (QGuiApplication::platformName() != "offscreen") return fail("Capture check requires offscreen");
    auto waitFor = [](auto ready) {
        QElapsedTimer timer;
        timer.start();
        while (!ready() && timer.elapsed() < 5000) settle(nullptr, 15);
        return ready();
    };
    auto screenshot = [](const QString& text) {
        QPixmap image(540, 120);
        image.fill(Qt::white);
        QPainter painter(&image);
        QFont font("Arial");
        font.setPixelSize(50);
        painter.setFont(font);
        painter.drawText(20, 80, text);
        painter.end();
        return image;
    };
    const auto first = screenshot("HELLO WORLD");
    const auto second = screenshot("SECOND IMAGE");
    QTcpServer server;
    if (!server.listen(QHostAddress::LocalHost)) return fail("Cannot listen for local test translations");
    Settings settings(Settings::defaultsDict());
    settings.setPersistenceEnabled(false);
    settings.ai_ocr_langs = "eng";
    settings.ai_prefer_image = false;
    settings.ai_confirm_before_translate = false;
    settings.ai.providers.first().type = "custom";
    settings.ai.providers.first().base = QString("http://127.0.0.1:%1/v1").arg(server.serverPort());
    settings.ai.providers.first().model.clear();
    CaptureResults results(&settings, nullptr);
    results.showTranslation(first);
    results.showTranslation(second);
    if (!results.windows().isEmpty()) return fail("Unconfigured translation opened prematurely");
    results.showOcr(first);
    results.showOcr(second);
    if (results.windows().size() != 2 || !results.isBusy()) return fail("Concurrent OCR windows not tracked");
    QPointer<QWidget> ocrA = results.windows().first();
    QPointer<QWidget> ocrB = results.windows().last();
    if (!ocrA->isVisible() || !ocrB->isVisible() || ocrA->windowTitle() == ocrB->windowTitle())
        return fail("Previous OCR result was hidden or reused");
    settings.ai.providers.first().model = "fixture";
    // 模型选择器可以先于设置页写入配置，保存时已无字段差异。
    const auto unchanged = settings.changesSince(settings);
    results.refreshSettings(unchanged);
    results.showOcr(first);
    QPointer<QWidget> dismissed = results.windows().last();
    dismissed->close();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    if (dismissed) return fail("Closing a busy OCR result did not release its window");
    if (results.windows().size() != 4 || !waitFor([&] { return !results.isBusy(); }))
        return fail("Waiting screenshots were overwritten or resumed automatically");
    if (server.hasPendingConnections()) return fail("Resuming a screenshot sent it without confirmation");
    auto* textA = ocrA->findChild<QPlainTextEdit*>();
    auto* textB = ocrB->findChild<QPlainTextEdit*>();
    if (!textA || !textA->toPlainText().contains("HELLO") || !textB || !textB->toPlainText().contains("SECOND"))
        return fail("Wrong OCR text after concurrent captures");
    QPointer<QWidget> a = results.windows().at(2);
    QPointer<QWidget> b = results.windows().at(3);
    auto* draftA = a->findChild<TranslationPage*>();
    auto* draftB = b->findChild<TranslationPage*>();
    if (!a->isVisible() || !b->isVisible() || a->windowTitle() == b->windowTitle() || !draftA || !draftB
        || draftA->input()->image().cacheKey() != first.cacheKey()
        || draftB->input()->image().cacheKey() != second.cacheKey())
        return fail("Restored screenshots do not match the original translations");

    auto receive = [&](const QByteArray& expected) -> QTcpSocket* {
        if (!waitFor([&] { return server.hasPendingConnections(); })) return nullptr;
        auto* socket = server.nextPendingConnection();
        QByteArray request;
        if (!waitFor([&] { request += socket->readAll(); return request.trimmed().endsWith('}'); })
            || !request.contains(expected)) return nullptr;
        return socket;
    };
    auto send = [&](QWidget* window, const QByteArray& expected) -> QTcpSocket* {
        auto* button = window->findChild<QPushButton*>("startTranslation");
        if (!button || !button->isEnabled()) return nullptr;
        button->click();
        return receive(expected);
    };
    auto reply = [](QTcpSocket* socket, const QByteArray& text) {
        const QByteArray body = "{\"choices\":[{\"message\":{\"content\":\"" + text + "\"}}]}";
        socket->write("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: "
                      + QByteArray::number(body.size()) + "\r\nConnection: close\r\n\r\n" + body);
        socket->disconnectFromHost();
    };
    auto* slow = send(a, "HELLO");
    auto* fast = send(b, "SECOND");
    if (!slow || !fast) return fail("Did not receive two independent translation requests");
    settings.ai_confirm_before_translate = true;
    results.showTranslation(first);
    if (results.windows().size() != 5 || !draftA->isBusy() || !draftB->isBusy())
        return fail("Another capture interrupted a translation");
    QPointer<QWidget> newest = results.windows().last();
    // 只执行截图前后的窗口处理，不抓取真实桌面或注册系统快捷键。
    ocrB->showMinimized();
    for (bool hide : {true, false}) {
        settings.hide_main_on_capture = hide;
        SnipSession session(&settings);
        session.prepareWindows(nullptr, results.windows());
        if (a->isVisible() == hide || b->isVisible() == hide || ocrA->isVisible() == hide
            || newest->isVisible() == hide || !ocrB->isMinimized())
            return fail("Wrong result visibility during a new capture");
        session.close();
        if (!a->isVisible() || !b->isVisible() || !ocrA->isVisible() || !newest->isVisible()
            || !ocrB->isMinimized() || !draftA->isBusy() || !draftB->isBusy())
            return fail("Capture cancellation changed windows or their active translations");
    }
    reply(fast, "second result");
    auto* targetB = b->findChild<QTextEdit*>("translationResult");
    if (!waitFor([&] { return !draftB->isBusy(); }) || !targetB || targetB->toPlainText() != "second result"
        || !draftA->isBusy()) return fail("Out-of-order translation reached another window");
    settings.ai_target_lang = "日语";
    results.refreshSettings();
    b->close();
    ocrA->close();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    if (ocrA || b || !ocrB || !a || !newest || results.windows().size() != 3 || !results.isBusy())
        return fail("Closing one result disrupted another window");
    reply(slow, "first result");
    auto* targetA = a->findChild<QTextEdit*>("translationResult");
    if (!waitFor([&] { return !results.isBusy(); }) || !targetA || targetA->toPlainText() != "first result")
        return fail("Older translation was lost after closing a newer result");
    for (auto* window : {a.data(), newest.data()}) {
        auto* language = window->findChild<QComboBox*>("translationLanguage");
        if (!language || language->currentText() != settings.ai_target_lang)
            return fail("Settings not applied to all remaining results");
    }
    results.closeAll();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    if (ocrB || a || newest || !results.windows().isEmpty()) return fail("Shutdown leaked a result window");
    settings.ai_confirm_before_translate = false;
    results.showTranslation(first, true);
    if (results.windows().size() != 1 || results.windows().first()->windowTitle().contains("已保留遮挡")
        || !waitFor([&] { return server.hasPendingConnections() || !results.isBusy(); }) || server.hasPendingConnections())
        return fail("Redacted translation skipped manual review");
    results.closeAll();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);

    // 缺包期间同时保留待打开的 OCR 截图、空白翻译原文和已经手动补全的翻译原文。
    QTemporaryDir packs;
    if (!packs.isValid()) return fail("Cannot create temporary language pack directory");
    settings.ocr_tessdata_dir = packs.path();
    results.showOcr(first);
    results.showTranslation(first);
    results.showTranslation(second);
    results.refreshSettings(unchanged);
    if (results.windows().size() != 2 || results.isBusy()) return fail("Missing packs started OCR prematurely");
    auto* waiting = results.windows().first()->findChild<QTextEdit*>("translationOcrText");
    auto* edited = results.windows().last()->findChild<QTextEdit*>("translationOcrText");
    auto* composer = results.windows().first()->findChild<TranslationComposer*>();
    if (!waiting || !edited || !composer) return fail("Missing OCR drafts");
    edited->setPlainText("manual correction");
    int completed = 0;
    QObject::connect(composer, &TranslationComposer::recognitionFinished, composer, [&completed] { ++completed; });
    if (!QFile::copy(LanguagePacks::path(LanguagePacks::directory(), "eng"), packs.filePath("eng.traineddata")))
        return fail("Cannot install test language pack");
    results.refreshSettings(unchanged);
    results.refreshSettings(unchanged);
    if (results.windows().size() != 3 || !waitFor([&] { return !results.isBusy(); }))
        return fail("Installing packs in place did not resume pending captures once");
    auto* restored = results.windows().last()->findChild<QPlainTextEdit*>();
    if (!restored || !restored->toPlainText().contains("HELLO") || !waiting->toPlainText().contains("HELLO")
        || completed != 1 || edited->toPlainText() != "manual correction" || server.hasPendingConnections())
        return fail("Restoring OCR repeated work, changed manual text or submitted an unconfirmed draft");
    results.closeAll();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);

    // 新截图已获自动翻译许可，OCR 期间保存与翻译无关的设置不能取消本次任务。
    results.showTranslation(second);
    const auto before = settings;
    settings.log_debug_enabled = !settings.log_debug_enabled;
    results.refreshSettings(settings.changesSince(before));
    auto* automatic = receive("SECOND");
    if (!automatic) return fail("Unrelated settings cancelled automatic translation during OCR");
    reply(automatic, "automatic result");
    if (!waitFor([&] { return !results.isBusy(); }) || server.hasPendingConnections())
        return fail("Unrelated settings restarted automatic translation");
    results.closeAll();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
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

    QTemporaryDir files;
    const auto a = files.filePath("first.png"), b = files.filePath("second.png");
    if (!files.isValid() || !image.scaledToWidth(10).save(a) || !image.scaledToWidth(20).save(b))
        return fail("Cannot prepare mixed clipboard data");
    auto* mixed = new QMimeData;
    mixed->setUrls({QUrl::fromLocalFile(a), QUrl::fromLocalFile(b)});
    mixed->setImageData(image.scaledToWidth(5));
    QGuiApplication::clipboard()->setMimeData(mixed);
    last->setFocus();
    paste(last);
    const auto parts = composer.parts();
    if (composer.imageCount() != 4 || parts.size() != 5 || parts.at(3).image.width() != 10
        || parts.at(4).image.width() != 20 || parts.at(1).text != "between")
        return fail("Multiple local images lost their order or were replaced by a preview");
    return 0;
}

} // namespace

std::optional<int> runUiChecks(QApplication& app)
{
    if (app.arguments().contains("--ui-smoke-capture-editor")) return checkCaptureEditor();
    if (app.arguments().contains("--ui-smoke-capture-menu")) return checkCaptureMenu();
    if (app.arguments().contains("--ui-smoke-capture-results")) return checkCaptureResults();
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
