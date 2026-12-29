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
| 截图选区、准星和放大镜描边 | [capture/rendering](../src/capture/rendering/) |
| 页面共用的创建函数和头文件入口 | [snapkit.h](../src/ui/snapkit.h) |

## 新增控件

- 保留 Qt 控件原有的键盘、焦点、无障碍及点击行为。局部外观可继承对应控件并实现 paintEvent。圆角面板使用 paintPanel，描边位于控件边界以内。
- 需要改变点击区域或布局尺寸时，保证绘制和命中测试使用相同的几何规则。可参考 SettingsSlider 对轨道和手柄的处理。
- 页面使用 TextLabel 的语义颜色。主题变化由 bindTheme 绑定到控件生命周期。色值按钮的等宽字体只作用于当前画笔，超链接使用 QLabel 的文本交互。
- 常规界面尺寸使用逻辑像素。色盘首尾均为红色，右端对应色相 0°，亮度变化时保留指示圈所在的一侧。

## 截图选区与准星

[SnipOverlay](../src/capture/overlay.cpp) 在处理输入时记录相对本屏的物理像素位置。绘制期间，十字线、放大镜、坐标和取色共用这次采样。松开鼠标时以释放事件的位置为准，即使系统合并了最后几次移动也能选到终点。

- [选区几何](../src/capture/rendering/selection_geometry.cpp) 保留拖动两端的像素。尺寸标签和最终截图都使用 `ScreenShot::pixelRect` 换算的真实范围。
- 拖动预览只把跟随鼠标的两条边收至十字线外沿。反向拖动时收边方向随之改变。起点落在准星线宽内时，暂时只显示准星和尺寸，松开后按实际选区绘制。关闭十字线时无需收边。
- [绘制模块](../src/capture/rendering/selection_renderer.cpp) 将边框宽度按当前屏幕缩放比例取整，用整数矩形向内填充。十字线使用设置中的物理像素宽度，横线包含交点，竖线分上下两段绘制，避免交点重复反色或叠加透明度。

## 升级与验证

静态构建在构建目录的 ela 子目录生成上游副本。[构建适配](../cmake/ElaNativePainting.cmake) 保留 Ela 原有绘制方式，把背景填充、滚动视口和输入框边距改用局部属性。更新 Ela 时检查这些规则和色盘内边距，不必修改 SDK 原文件。

启用 SNAPLENS_BUILD_TESTS 后运行 CTest。ui_painting 检查应用源码和 Ela 构建副本中的样式表调用。regression 检查实际弹窗按钮、色盘四角、亮度和截图边界。[选区绘制回归](../src/diagnostics/selection_checks.cpp) 覆盖 100% 到 200% 的五档缩放、1 到 10 像素线宽、四个拖动方向、屏幕四角和快速反向拖动。dialogs 和 snapshots 检查对话框交互并生成界面快照。
