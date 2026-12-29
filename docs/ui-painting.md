# 界面控件与绘制

SnapLens 使用 Qt Widgets。页面负责布局和业务信号，控件通过 QPainter、调色板和 QProxyStyle 表达外观。避免在父控件上使用样式表，弹窗和子控件容易继承到不相关的字体、宽度和间距。

## 修改入口

| 需要修改的内容 | 位置 |
| --- | --- |
| 主题模式、跟随系统、语义色和调色板 | [theme](../src/ui/theme/theme.cpp) |
| 间距、圆角、字号、控件尺寸 | [metrics.h](../src/ui/theme/metrics.h) |
| 工具提示、分隔手柄 | [ApplicationStyle](../src/ui/styles/application_style.cpp) |
| 文本、卡片、按钮、输入框、滑块和导航 | [widgets](../src/ui/widgets/) |
| 设置页布局、设置行、AI 参数和 OCR 语言包 | [settings](../src/ui/settings/) |
| 关闭确认、色盘输入 | [dialogs](../src/ui/dialogs/) |
| 页面共用的创建函数和头文件入口 | [snapkit.h](../src/ui/snapkit.h) |

## 新增控件

- 保留 Qt 控件原有的键盘、焦点、无障碍及点击行为。局部外观可继承对应控件并实现 paintEvent。圆角面板使用 paintPanel，描边位于控件边界以内。
- 需要改变点击区域或布局尺寸时，保证绘制和命中测试使用相同的几何规则。可参考 SettingsSlider 对轨道和手柄的处理。
- 页面使用 TextLabel 的语义颜色。主题变化由 bindTheme 绑定到控件生命周期。色值按钮的等宽字体只作用于当前画笔，超链接使用 QLabel 的文本交互。
- 常规界面尺寸使用逻辑像素。截图中的十字线宽度按物理像素计算，拖动时剪裁掉选区及其描边。色盘首尾均为红色，右端对应色相 0°，亮度变化时保留指示圈所在的一侧。

## 升级与验证

静态构建在构建目录的 ela 子目录生成上游副本。[构建适配](../cmake/ElaNativePainting.cmake) 保留 Ela 原有绘制方式，把背景填充、滚动视口和输入框边距改用局部属性。更新 Ela 时检查这些规则和色盘内边距，不必修改 SDK 原文件。

启用 SNAPLENS_BUILD_TESTS 后运行 CTest。ui_painting 检查应用源码和 Ela 构建副本中的样式表调用。regression 检查实际弹窗按钮、色盘四角、亮度、截图边界和多档缩放下的十字线。dialogs 和 snapshots 检查对话框交互并生成界面快照。
