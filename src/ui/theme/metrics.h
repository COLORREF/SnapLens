#pragma once

// 窗口和控件的尺寸以 Qt 逻辑像素计。截图采样与十字线宽度单独按物理像素处理。
namespace SnapUi::Dim {
constexpr int PageHMargin   = 32;   // 页面左右留白
constexpr int PageVMargin   = 20;   // 页面上下留白
constexpr int SectionGap    = 24;   // 分区之间的垂直间距
constexpr int RowGap        = 4;    // 同类设置行之间的间距
constexpr int ContentGap    = 12;   // 通用控件间距
constexpr int RowPadH       = 16;   // 设置行内左右内边距
constexpr int RowPadV       = 10;   // 设置行内上下内边距
constexpr int RowMinHeight  = 56;   // 设置行最小高度（WinUI3 SettingsCard 标准）
constexpr int RowRadius     = 4;    // 设置行圆角（WinUI3 卡片标准 4px）
constexpr int RowIconSize   = 28;   // 须大于 iconGlyph(15) 的 27px 固定尺寸，避免裁切
constexpr int CardRadius    = 6;    // 内容卡片圆角
constexpr int CardPad       = 16;   // 内容卡片内边距
constexpr int LabelWidth    = 320;  // 设置行左侧文字列参考宽度

constexpr int InputHeight = 32;
constexpr int InputRadius = 5;
constexpr int ShortcutWidth = 240;
constexpr int SwatchWidth = 102;
constexpr int SwatchHeight = 26;
constexpr int FocusWidth = 2;
constexpr int FrameWidth = 1;
constexpr int MenuArrowWidth = 28;
constexpr int ToolbarIcon = 19;
constexpr int ToolbarButton = 34;
constexpr int ToolbarRadius = 8;
constexpr double SelectionBorder = 1.5;
constexpr int SplitterWidth = 10;
constexpr int TooltipMargin = 6;
constexpr int ToolCardWidth = 260;
constexpr int ToolCardHeight = 176;
constexpr int ToolCardRadius = 9;
constexpr int RailWidth = 244;
constexpr int PinCloseSize = 24;
constexpr int SliderHandle = 21;
constexpr int SliderHeight = 28;
constexpr int SliderTrack = 5;
constexpr int PageTitle = 26;
constexpr int CategoryTitle = 20;
constexpr int SectionTitle = 16;
constexpr int CardTitle = 14;
constexpr int Body = 13;
constexpr int Caption = 12;
} // namespace SnapUi::Dim
