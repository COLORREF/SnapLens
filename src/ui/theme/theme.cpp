#include "theme.h"
#include "ui/ela_widgets.h"
#include <QApplication>
#include <QStyleHints>

namespace SnapUi {

static ElaThemeType::ThemeMode mode()
{
    return eTheme->getThemeMode();
}

QColor colorPrimary()      { return ElaThemeColor(mode(), PrimaryNormal); }
QColor colorPrimaryHover() { return ElaThemeColor(mode(), PrimaryHover); }
QColor colorText()         { return ElaThemeColor(mode(), BasicText); }
QColor colorTextSecondary(){ return ElaThemeColor(mode(), BasicTextNoFocus); }
QColor colorTextTertiary() { return ElaThemeColor(mode(), BasicTextNoFocus); }
QColor colorBorder()       { return ElaThemeColor(mode(), BasicBorder); }
QColor colorSurface()      { return ElaThemeColor(mode(), BasicBase); }
QColor colorAccentText()   { return ElaThemeColor(mode(), BasicTextInvert); }

QColor colorRail()
{
    // 侧栏用"分层色"：深色主题取弹层底色（比页面亮一档），
    // 浅色主题取窗口底色（比页面暗一档）。
    return (mode() == ElaThemeType::Dark) ? ElaThemeColor(mode(), PopupBase)
                                          : ElaThemeColor(mode(), WindowBase);
}

void bindTheme(QWidget* widget, const std::function<void()>& apply)
{
    if (!widget || !apply) return;
    apply();
    // 以 widget 作为 context 对象：widget 析构时连接自动断开，无需登记表。
    QObject::connect(eTheme, &ElaTheme::themeModeChanged, widget,
                     [apply](ElaThemeType::ThemeMode) { apply(); });
}

QColor colorError() { return mode() == ElaThemeType::Dark ? QColor(0xff, 0x99, 0xa4) : QColor(0xc4, 0x2b, 0x1c); }
QColor colorHint() { return mode() == ElaThemeType::Dark ? QColor(0x9d, 0xa5, 0xb2) : QColor(0x5a, 0x5f, 0x6a); }
QColor colorIndicator() { return ElaThemeColor(mode(), BasicIndicator); }
QColor colorSolid() { return ElaThemeColor(mode(), BasicSolid); }

bool systemPrefersDark()
{
    return QGuiApplication::styleHints()->colorScheme() == Qt::ColorScheme::Dark;
}

namespace {

ThemeMode g_themeMode = ThemeMode::System;
bool      g_themeWatcherInstalled = false;
/// 置位期间说明这次 ElaTheme 变化是本模块自己发起的，用于区分
/// 「标题栏主题按钮直接改 ElaTheme」这种外部切换。
bool      g_applyingTheme = false;

void resolveAndApplyTheme()
{
    ElaThemeType::ThemeMode mode = ElaThemeType::Light;
    switch (g_themeMode) {
    case ThemeMode::Dark:
        mode = ElaThemeType::Dark;
        break;
    case ThemeMode::Light:
        mode = ElaThemeType::Light;
        break;
    case ThemeMode::System:
        mode = systemPrefersDark() ? ElaThemeType::Dark : ElaThemeType::Light;
        break;
    }
    g_applyingTheme = true;
    eTheme->setThemeMode(mode);
    g_applyingTheme = false;
    // 广播给关心外观的界面（设置页的主题下拉、向导的汇总等）
    ThemeNotifier::instance()->themeModeChanged(g_themeMode);
}

} // namespace

ThemeNotifier* ThemeNotifier::instance()
{
    static ThemeNotifier notifier;
    return &notifier;
}

ThemeMode themeModeFromString(const QString& value)
{
    if (value == QLatin1String("light")) return ThemeMode::Light;
    if (value == QLatin1String("dark"))  return ThemeMode::Dark;
    return ThemeMode::System;
}

QString themeModeToString(ThemeMode mode)
{
    switch (mode) {
    case ThemeMode::Light: return QStringLiteral("light");
    case ThemeMode::Dark:  return QStringLiteral("dark");
    case ThemeMode::System:
    default:               return QStringLiteral("system");
    }
}

ThemeMode currentThemeMode()
{
    return g_themeMode;
}

void applyThemeMode(ThemeMode mode)
{
    g_themeMode = mode;
    if (!g_themeWatcherInstalled) {
        g_themeWatcherInstalled = true;
        // Qt 原生控件的全局调色板跟随 ElaTheme（详见 applyAppPalette 注释）
        applyAppPalette();
        // 系统深浅色切换时，仅在「跟随系统」模式下重新解析
        QObject::connect(QGuiApplication::styleHints(), &QStyleHints::colorSchemeChanged,
                         qApp, [](Qt::ColorScheme) {
                             if (g_themeMode == ThemeMode::System)
                                 resolveAndApplyTheme();
                         });
        // ElaAppBar 自带的标题栏主题按钮会直接调用 ElaTheme::setThemeMode()，
        // 绕过本模块。捕获这种外部切换并把它记为「显式浅色/深色」，
        // 这样设置页的「主题」下拉不会和实际外观脱节。
        QObject::connect(eTheme, &ElaTheme::themeModeChanged, qApp,
                         [](ElaThemeType::ThemeMode changed) {
                             if (g_applyingTheme) return;
                             g_themeMode = (changed == ElaThemeType::Dark) ? ThemeMode::Dark
                                                                           : ThemeMode::Light;
                             ThemeNotifier::instance()->themeModeChanged(g_themeMode);
                         });
    }
    resolveAndApplyTheme();
}

void applyAppPalette()
{
    auto paint = [] {
        QPalette pal = qApp->palette();
        pal.setColor(QPalette::Window, colorSurface());
        pal.setColor(QPalette::WindowText, colorText());
        pal.setColor(QPalette::Base, colorSurface());
        pal.setColor(QPalette::AlternateBase, colorSurface());
        pal.setColor(QPalette::ToolTipBase, colorSurface());
        pal.setColor(QPalette::ToolTipText, colorText());
        pal.setColor(QPalette::Text, colorText());
        pal.setColor(QPalette::PlaceholderText, colorTextTertiary());
        pal.setColor(QPalette::Button, colorSurface());
        pal.setColor(QPalette::ButtonText, colorText());
        pal.setColor(QPalette::BrightText, QColor(Qt::red));
        pal.setColor(QPalette::Highlight, colorPrimary());
        pal.setColor(QPalette::HighlightedText, colorAccentText());

        // 禁用态：与 ElaTheme 的 BasicTextDisable 观感保持一致
        QColor disabled = colorText();
        disabled.setAlphaF(0.45f);
        pal.setColor(QPalette::Disabled, QPalette::Text, disabled);
        pal.setColor(QPalette::Disabled, QPalette::WindowText, disabled);
        pal.setColor(QPalette::Disabled, QPalette::ButtonText, disabled);
        qApp->setPalette(pal);
    };

    paint();
    QObject::connect(eTheme, &ElaTheme::themeModeChanged, qApp,
                     [paint](ElaThemeType::ThemeMode) { paint(); });
}

} // namespace SnapUi
