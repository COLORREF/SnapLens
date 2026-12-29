#include "ui/dialogs/close_dialog.h"
#include "regression_checks.h"
#include "capture/overlay.h"
#include "capture/snip_session.h"
#include "capture/toolbar.h"
#include "platform/hotkey.h"
#include "settings.h"
#include "ui/widgets/color_picker.h"
#include "ui/main_window.h"
#include "ui/settings/settings_view.h"

#include <ElaColorPicker.h>
#include <QApplication>
#include <QMouseEvent>
#include <QComboBox>
#include <QEventLoop>
#include <QFileDialog>
#include <QTimer>
#include <QSlider>

namespace {
void waitForUi(int ms)
{
    QEventLoop loop;
    QTimer::singleShot(ms, &loop, &QEventLoop::quit);
    loop.exec();
}

// 直接给 QWidget 发送鼠标事件会绕过原生窗口的模态输入过滤。
void clickOverlay(SnipOverlay* overlay, QPoint point)
{
    const HWND hwnd = reinterpret_cast<HWND>(overlay->winId());
    const auto pixel = point * overlay->m_shot.dpr();
    const LPARAM pos = MAKELPARAM(pixel.x(), pixel.y());
    PostMessageW(hwnd, WM_LBUTTONDOWN, MK_LBUTTON, pos);
    PostMessageW(hwnd, WM_LBUTTONUP, 0, pos);
    waitForUi(80);
}

void postCaptureKey(const Win32HotkeyProvider& hotkey)
{
    PostMessageW(hotkey.registrationWindow(), WM_HOTKEY, hotkey.registrationId(),
                 MAKELPARAM(MOD_CONTROL | MOD_ALT | MOD_SHIFT, VK_F23));
}

// 后台跑回归时也让测试窗口位于其他应用之上，保留真实的窗口命中顺序。
void setTopmost(QWidget& widget, bool enabled)
{
    SetWindowPos(reinterpret_cast<HWND>(widget.winId()), enabled ? HWND_TOPMOST : HWND_NOTOPMOST,
                 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}
}

void checkPopupCapture(MainWindow& window, QStringList& failures)
{
    Win32HotkeyProvider hotkey;
    if (!hotkey.start("Ctrl+Alt+Shift+F23")) {
        failures << "popup capture hotkey unavailable";
        return;
    }
    Settings settings(Settings::defaultsDict());
    auto capture = [&](QWidget& target, bool hideMain, bool copy) {
        const auto name = QString::fromLatin1(target.metaObject()->className());
        const auto fail = [&](const QString& why) { failures << name + ": " + why; };
        auto* files = qobject_cast<QFileDialog*>(&target);
        const bool main = &target == &window;
        QWidget* modal = files ? files : QApplication::activeModalWidget();
        const auto handle = files ? 0 : static_cast<qintptr>(target.winId());
        settings.hide_main_on_capture = hideMain;
        QRect selected;
        QPixmap copied;
        int finished = 0;
        SnipSession session(&settings);
        QObject::connect(&session, &SnipSession::copyRequested, &session, [&](const QPixmap& image) { copied = image; });
        QObject::connect(&session, &SnipSession::finished, &session, [&] { ++finished; });
        QObject::connect(&hotkey, &IHotkeyProvider::triggered, &session,
                         [&] { session.start(false, &window); }, Qt::QueuedConnection);

        auto checkSelection = [&] {
            const auto* provider = session.findChild<IWindowProvider*>();
            if (!provider) return fail("hotkey did not start a capture");
            // 原生文件对话框的 HWND 与 Qt 代理控件不同，通过测试标题查找其真实边界。
            QRect frame;
            for (const auto& item : provider->items()) {
                if (files ? item.title == files->windowTitle() : item.handle == handle) {
                    frame = item.rect;
                    break;
                }
            }
            if (frame.isEmpty()) return fail("target missing from window list");
            SnipOverlay* overlay = nullptr;
            for (auto* top : QApplication::topLevelWidgets()) {
                auto* item = qobject_cast<SnipOverlay*>(top);
                if (!item || !item->isVisible()) continue;
                if (!IsWindowEnabled(reinterpret_cast<HWND>(item->winId()))) fail("capture input blocked");
                const auto& shot = item->m_shot;
                if (QRect(shot.geometry.topLeft(), shot.pixmap.size()).contains(frame.center())) overlay = item;
            }
            if (!overlay) return fail("hotkey did not open a capture overlay");
            if (window.isVisible() == hideMain) fail("wrong main window visibility");
            QObject::connect(overlay, &SnipOverlay::regionSelected, &session,
                             [&](SnipOverlay*, QRect rect) { selected = rect; });
            const auto& shot = overlay->m_shot;
            const auto local = frame.translated(-shot.geometry.topLeft());
            const auto expected = QRectF(QPointF(local.topLeft()) / shot.dpr(), QSizeF(local.size()) / shot.dpr())
                                      .toAlignedRect().intersected(overlay->rect());
            // 主窗口中央被颜色弹窗覆盖，点击露出的左上区域。
            clickOverlay(overlay, main ? expected.topLeft() + QPoint(40, 40) : expected.center());
            if (selected != expected) fail("click missed the target window bounds");
            auto* toolbar = overlay->findChild<SnipToolbar*>();
            if (!toolbar || !toolbar->isVisible()) return fail("missing capture toolbar");

            if (copy) {
                const auto pixels = overlay->m_shot.pixelRect(selected).size();
                for (auto* action : toolbar->findChildren<ElaIconButton*>()) {
                    if (action->toolTip().startsWith("复制")) {
                        clickOverlay(overlay, action->mapTo(overlay, action->rect().center()));
                        break;
                    }
                }
                if (copied.isNull() || copied.size() != pixels) fail("toolbar did not copy the selection");
            } else {
                const auto* esc = session.findChild<Win32HotkeyProvider*>();
                PostMessageW(esc->registrationWindow(), WM_HOTKEY, esc->registrationId(), MAKELPARAM(0, VK_ESCAPE));
                waitForUi(80);
                if (!copied.isNull()) fail("Esc copied the selection");
            }
            if (finished != 1 || !window.isVisible() || QApplication::activeModalWidget() != modal)
                fail("capture did not return to the original window");
        };

        if (files) {
            // 在文件选择器自己的消息循环中投递热键，不让 Qt 的嵌套事件循环代为分发。
            QTimer::singleShot(500, &session, [&] { postCaptureKey(hotkey); });
            QTimer::singleShot(1000, &session, [&] {
                checkSelection();
                files->reject();
            });
            files->exec();
            if (!finished) fail("file picker closed before capture finished");
        } else {
            postCaptureKey(hotkey);
            waitForUi(220);
            checkSelection();
        }
    };

    setTopmost(window, true);
    auto checkDialog = [&](auto open) {
        QTimer timer;
        timer.setSingleShot(true);
        QObject::connect(&timer, &QTimer::timeout, &window, [&] {
            auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
            if (!dialog) {
                failures << "expected an active modal dialog";
                return;
            }
            setTopmost(*dialog, true);
            if (qobject_cast<ElaColorDialog*>(dialog)) {
                capture(window, false, false);
                capture(*dialog, false, true);
                capture(*dialog, true, false);
                auto* formats = dialog->findChild<QComboBox*>();
                formats->showPopup();
                waitForUi(250);
                if (auto* popup = QApplication::activePopupWidget()) capture(*popup, false, false);
                else failures << "color format dropdown did not open";
            } else {
                capture(*dialog, false, false);
            }
            dialog->reject();
        });
        timer.start(300);
        open();
        if (timer.isActive()) failures << "dialog closed before capture";
    };
    auto* view = window.settingsView();
    view->selectCategory("labels");
    ColorPickerButton* picker = nullptr;
    for (auto* button : view->findChildren<ColorPickerButton*>()) {
        if (button->isVisibleTo(view) && button->isEnabled()) {
            picker = button;
            break;
        }
    }
    if (picker) {
        const auto previous = picker->color();
        checkDialog([&] { picker->click(); });
        if (picker->color() != previous) failures << "capture changed the selected color";
    } else {
        failures << "color picker unavailable";
    }
    checkDialog([&] { CloseDialog::ask(&window); });
    checkDialog([&] { window.confirmExit(); });

    if (auto* menu = window.findChild<ElaMenu*>("captureMenu")) {
        menu->popup(window.geometry().center());
        waitForUi(250);
        capture(*menu, false, false);
    } else {
        failures << "capture menu unavailable";
    }
    QFileDialog files(&window, QString("SnapLens file test %1").arg(GetCurrentProcessId()));
    capture(files, false, false);
    setTopmost(window, false);
}
