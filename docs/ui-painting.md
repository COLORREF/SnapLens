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

- [选区几何](../src/capture/rendering/selection_geometry.cpp) 在本屏物理像素中计算包含拖动起点和终点的矩形。拖动预览、尺寸标签和最终裁剪使用同一范围，十字线的粗细不影响截图尺寸。
- [标注编辑器](../src/capture/editor.cpp) 在整个当前屏幕上绘制、移动和调整标注。绘图时只保留可见蓝框和白色选区手柄的操作范围，选择模式下扩大边框热区，在框外空白处拖动可重框。
- [旋转框](../src/capture/rotation_frame.cpp) 统一处理文字、矩形、椭圆、马赛克框、模糊框和高亮的手柄位置、旋转角度和缩放方向。调整大小时先把鼠标位移转换到图形自身的坐标系，再固定对边。旋转后的马赛克和模糊用同一个像素区域限制取样和回写，避免影响斜框外的内容。
- [文字框](../src/capture/text_frame.cpp) 在未旋转的物理像素坐标中排版，按框宽自动换行，实际高度取内容高度与手动设置的最小高度中的较大值。预览、导出和手柄使用相同的旋转变换，鼠标位置经逆变换后命中正文或边框。
- [文字输入](../src/capture/text_input.cpp) 由 Qt 文本控件接收输入法、键盘和剪贴板操作。输入草稿沿用文字标注的层级，光标、文字选择和手柄只画在编辑界面。完成后整次编辑只记一步撤销。
- [标注几何](../src/capture/mark.cpp) 计算每条标注的轮廓、填充区域与鼠标命中范围。[图层栈](../src/capture/layer_stack.cpp) 记录标注和水印的创建顺序。渲染从底向上遍历，选择从顶向下查找并跳过水印。编辑属性保留原层级，撤销和重做恢复整个图层栈。
- [标注渲染](../src/capture/rendering/annotations.cpp) 在选区内最后一个有效亮区的位置合成一次共享高亮遮罩。每层马赛克或模糊读取已合成的下层像素，采样时排除上层实心遮挡的区域，避免底图或填充色扩散到遮挡范围以外。跨边界的滤镜在框内独立采样，框外预览统一压暗。OCR、翻译、钉图和导出共用选区内的成图。
- [绘制模块](../src/capture/rendering/selection_renderer.cpp) 在选区外侧用整数像素绘制蓝框，屏幕外部分自然裁掉。编辑虚线、控制点和线段端点可跨框显示，绘制时避开蓝框，最后绘制白色选区手柄。十字线的横线包含交点，竖线分上下两段绘制，避免交点重复反色或叠加透明度。

## 标注与预览的职责

- [工具定义](../src/capture/annotation_tools.h) 为按钮、效果菜单和快捷键提供名称、图标、按键和对象名。[EditorInteraction](../src/capture/editor_interaction.cpp) 把按键和工具栏动作交给编辑器。浮层共用 [AnnotationPopup](../src/capture/annotation_popup.cpp) 的锚点与屏幕内定位。样式内容更新与工具栏重排分开处理。
- [Magnifier](../src/capture/rendering/magnifier.cpp) 负责放大区、缩放和翻转动画。[PixelInfo](../src/capture/rendering/pixel_info.cpp) 负责坐标、颜色标签和复制格式。两个绘制对象共用覆盖层的截图和像素位置。
- `Editor` 统一判断手柄、标注和空白位置。每次拖动保留起始快照，样式和水印在确认后进入历史。文字可以跨多个手势编辑，整次输入只提交一次。共享高亮透明度随 `LayerStack` 一起撤销或恢复。
- [样式预览](../src/capture/style_preview.cpp) 和画布使用同一套[滤镜处理](../src/capture/rendering/image_filter.cpp)。框选展示固定样图与处理结果，画笔先绘制完整原图，再沿与涂鸦共用的 S 形曲线覆盖处理结果，两层使用相同的坐标和缩放。只调笔宽时复用已处理的样图。马赛克先平滑缩小，再按最近邻放大。模糊采用 Qt 的 `QGraphicsBlurEffect`。两种效果都只取有效区域的像素，回写时保持不透明。
- 滤镜框使用旋转框的几何。滤镜画笔把采集到的点连接成圆头、圆角的路径，命中、隐私判断与渲染使用同一个物理像素区域。强度与笔宽独立保存，按设备缩放系数分别换算。
- 每个覆盖层只缓存一张合成图。绘制马赛克或模糊时复用落笔前的图层合成结果，每帧只处理当前笔画或矩形。底图、缩放、选区或图层快照变化会使缓存失效。手柄、文字插入光标和准星单独绘制。导出独立合成选区，不读取预览缓存。

## 升级与验证

静态构建在构建目录的 ela 子目录生成上游副本。[构建适配](../cmake/ElaNativePainting.cmake) 保留 Ela 原有绘制方式，把背景填充、滚动视口和输入框边距改用局部属性。更新 Ela 时检查这些规则和色盘内边距，不必修改 SDK 原文件。

启用 SNAPLENS_BUILD_TESTS 后运行 CTest。ui_painting 检查应用源码和 Ela 构建副本中的样式表调用。regression 检查实际弹窗按钮、色盘四角、亮度和截图边界。[选区绘制回归](../src/diagnostics/selection_checks.cpp) 覆盖 100% 到 200% 的五档缩放、1 到 10 像素线宽、四个拖动方向、屏幕四角和快速反向拖动。dialogs 和 snapshots 检查对话框交互并生成界面快照。
