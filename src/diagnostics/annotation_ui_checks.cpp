#include "regression_checks.h"
#include "capture/edit_bar.h"
#include "capture/overlay.h"
#include "capture/toolbar.h"

#include <QApplication>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPointer>
#include <QPushButton>
#include <QToolButton>

void checkAnnotationToolbar(QStringList& failures)
{
    ScreenShot shot;
    shot.geometry = {0, 0, 1100, 760};
    shot.pixmap = QPixmap(shot.geometry.size());
    shot.pixmap.fill(Qt::white);
    SnipOverlay overlay(shot, {}, nullptr, nullptr);
    overlay.show();
    const QRect crop(120, 60, 780, 300);
    overlay.restoreSelection(crop);
    QPointer<SnipToolbar> bar = overlay.findChild<SnipToolbar*>();
    if (!bar) { failures << "Missing annotation toolbar"; return; }
    auto key = [&](int code) {
        QKeyEvent event(QEvent::KeyPress, code, Qt::NoModifier);
        QApplication::sendEvent(&overlay, &event);
    };
    auto mouse = [&](QEvent::Type type, QPoint at) {
        QMouseEvent event(type, at, overlay.mapToGlobal(at), type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton,
                          type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(&overlay, &event);
    };

    // 按实际键盘顺序核对快捷键、当前工具、效果按钮和可访问名称。
    const QString keys = QStringLiteral("VROLAPHTNMBGW");
    for (const auto& def : Capture::annotationTools) {
        const auto shortcut = keys.mid(int(def.tool), 1);
        if (shortcut.isEmpty()) { failures << "Missing annotation shortcut expectation"; continue; }
        key(shortcut.at(0).unicode());
        auto* button = bar->findChild<QToolButton*>(def.buttonName);
        if (bar->editBar()->tool() != def.tool || !button || !button->isChecked()
            || !button->accessibleName().contains(QStringLiteral("（%1）").arg(shortcut)))
            failures << "Annotation shortcut and button disagree: " + shortcut;
    }
    overlay.dismissMenu();

    // 不经手柄移动工具栏，用位置探测内容刷新是否错误地触发自动定位。
    const auto original = bar->pos();
    const auto offset = original + QPoint(24, 0);
    bar->move(offset);
    bar->editBar()->activate(Capture::Tool::Pen);
    auto* blue = overlay.findChild<QToolButton*>("style_3297ff");
    if (!blue) { failures << "Missing pen swatch"; return; }
    blue->click();
    if (bar->pos() != offset) failures << "Changing color repositioned the toolbar";
    overlay.dismissMenu();
    key(Qt::Key_Right);
    if (overlay.selectionPixels() != crop.translated(1, 0) || bar->pos() != original + QPoint(1, 0))
        failures << "Toolbar did not follow the nudged selection";
    mouse(QEvent::MouseButtonPress, {200, 175});
    mouse(QEvent::MouseMove, {340, 175});
    if (bar->isVisible()) failures << "Toolbar stayed visible during a stroke";
    mouse(QEvent::MouseButtonRelease, {340, 175});
    if (!bar->isVisible()) failures << "Toolbar did not return after a stroke";

    // 旧工具栏仍等待 deleteLater 时，其命令和确认信号不可作用于新一轮框选。
    overlay.clearSelection();
    overlay.restoreSelection(crop);
    key(Qt::Key_Right);
    int confirmed = 0;
    QObject::connect(&overlay, &SnipOverlay::actionChosen, &overlay, [&] { ++confirmed; });
    if (bar) {
        bar->editBar()->command(Capture::Command::Undo);
        if (auto* confirm = bar->findChild<QPushButton*>("confirmCapture")) confirm->click();
    }
    if (confirmed || overlay.selectionPixels() != crop.translated(1, 0))
        failures << "Retired toolbar changed the new selection";
}
