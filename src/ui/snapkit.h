#pragma once

#include "ui/theme/theme.h"
#include "ui/theme/metrics.h"
#include "ui/widgets/text_label.h"
#include "ui/widgets/cards.h"
#include "ui/widgets/navigation.h"
#include "ui/widgets/surfaces.h"
#include "ui/widgets/shortcut_edit.h"
#include "ui/settings/settings_rows.h"
#include "ui/settings/settings_page.h"
#include <QPixmap>

namespace SnapUi {

/// 大标题 + 说明文字的页头块。
QWidget* pageHeader(const QString& title, const QString& subtitle,
                    QWidget* parent = nullptr);
// ---------------------------------------------------------------------------
// 控件工厂
// ---------------------------------------------------------------------------
ElaPushButton* primaryButton(const QString& text, QWidget* parent = nullptr);
ElaPushButton* secondaryButton(const QString& text, QWidget* parent = nullptr);
ElaPushButton* subtleButton(const QString& text, QWidget* parent = nullptr);

/// 图标按钮（无文字，带 tooltip）。用于面板标题、工具条等位置。
ElaToolButton* iconButton(ElaIconType::IconName icon, const QString& tooltip,
                          QWidget* parent = nullptr);

/// 可用键盘聚焦的透明操作按钮，名称同时用于工具提示和辅助功能。
QToolButton* actionIcon(ElaIconType::IconName glyph, const QString& name, QWidget* parent);

/// 应用内统一的开关控件（已按初始值静默设置，不会误触发 toggled）。
ElaToggleSwitch* toggleSwitch(bool checked, QWidget* parent = nullptr);


/// 把 QKeySequence 转成人可读的本地化文本（用于热键展示）。
QString hotkeyText(const QString& keySequence);

/// 生成应用图标（圆角渐变 + 取景框 + 「文」字）。
QPixmap makeAppIcon(int size = 96);

} // namespace SnapUi
