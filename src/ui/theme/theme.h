#pragma once

#include <QColor>
#include <QObject>
#include <QString>
#include <QWidget>
#include <functional>

namespace SnapUi {

QColor colorPrimary();
QColor colorPrimaryHover();
QColor colorText();
QColor colorTextSecondary();
QColor colorTextTertiary();
QColor colorBorder();
QColor colorSurface();
QColor colorAccentText();
/// 侧栏底色（比页面底色深/浅一层的"表面"），用于设置分类栏与向导步骤栏。
QColor colorRail();

/// 在 widget 存活期间同步主题色：立刻调用一次 apply，并在主题切换时再次调用。
void bindTheme(QWidget* widget, const std::function<void()>& apply);

QColor colorError();
QColor colorHint();
QColor colorIndicator();
QColor colorSolid();

// 叠在截图上的按钮需要稳定对比度，使用独立于应用深浅模式的颜色。
namespace OverlayColor {
inline const QColor selection(0, 120, 215);
inline const QColor mask(0, 0, 0, 110);
inline const QColor panel(32, 32, 32, 236);
inline const QColor border(255, 255, 255, 30);
inline const QColor separator(255, 255, 255, 40);
inline const QColor hover(255, 255, 255, 32);
inline const QColor accent(0, 103, 192);
inline const QColor pinClose(32, 32, 32, 150);
inline const QColor pinHover(196, 43, 28, 235);
inline const QColor pinPressed(160, 32, 20, 245);
}
/// 应用外观：跟随系统 / 强制浅色 / 强制深色。
enum class ThemeMode { System, Light, Dark };

ThemeMode themeModeFromString(const QString& value);
QString   themeModeToString(ThemeMode mode);

/// 系统当前是否偏好深色（读 Qt 的 colorScheme，Unknown 视为浅色）。
bool systemPrefersDark();

/// 应用外观设置。System 会跟随系统深浅色，并在系统切换时自动更新；
/// 同时刷新 ElaTheme（影响所有 Ela 组件）与 Qt 原生控件的全局调色板。
void applyThemeMode(ThemeMode mode);

ThemeMode currentThemeMode();

/// 把 Qt 原生控件的全局调色板对齐到 ElaTheme 主题色。
///
/// 纯 Qt 控件（QKeySequenceEdit / QFileDialog / QMessageBox 等）会跟随系统
/// 调色板 —— Windows 深色模式下即为深色底，与应用主题割裂。
/// `applyThemeMode()` 会自动调用本函数，通常无需单独调用。
void applyAppPalette();
/// 主题变化广播器。
///
/// ElaAppBar 自带的标题栏主题按钮会直接调用 `ElaTheme::setThemeMode()`，
/// 绕过 `applyThemeMode()`。订阅本信号即可在那种情况下同步自己的状态
/// （例如把「跟随系统」改判为显式浅色/深色），或用 QObject 连接自动解绑。
class ThemeNotifier : public QObject
{
    Q_OBJECT
public:
    static ThemeNotifier* instance();

signals:
    /// 当前生效的外观模式发生变化（含标题栏按钮触发的显式切换）。
    void themeModeChanged(SnapUi::ThemeMode mode);

private:
    using QObject::QObject;
    friend void applyThemeMode(ThemeMode);
};

} // namespace SnapUi
