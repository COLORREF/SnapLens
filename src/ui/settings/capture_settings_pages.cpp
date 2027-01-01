#include "capture_settings_pages.h"
#include "settings.h"
#include "ui/snapkit.h"
#include "ui/widgets/color_picker.h"
#include <QKeySequenceEdit>

using namespace SnapUi;

namespace {
SettingsCard* colorRow(SettingsPage* page, const QString& title, const QString& desc,
                       const QString& hex, ColorPickerButton** out)
{
    auto* picker = new ColorPickerButton(hex, page);
    auto* card = row(title, desc, picker, page);
    page->addBlock(card);
    *out = picker;
    return card;
}

QList<QWidget*> labelColorRows(SettingsPage* page, const QString& label, const QString& color, int alpha,
                                ColorPickerButton** picker, QSlider** slider)
{
    auto* colorCard = colorRow(page, label + "颜色", {}, color, picker);
    auto* alphaCard = sliderRow(label + "不透明度", {}, alpha, 10, 100, "%", slider, page);
    page->addBlock(alphaCard);
    return {colorCard, alphaCard};
}

void setRowsVisible(const QList<QWidget*>& rows, bool visible)
{
    for (auto* row : rows) row->setVisible(visible);
}
}

CaptureSettingsPage::CaptureSettingsPage(const Settings& s)
    : SettingsPage("截图", "设置截图快捷键、确认操作和辅助线。")
{
    addSection("快捷键与工具条");
    m_hotkeyEdit = new ShortcutEdit(s.hotkey, this);
    addBlock(row("截图快捷键", "任意程序前台时均可触发", m_hotkeyEdit, this));
    addBlock(sliderRow("工具条不透明度", "浮动工具条的不透明度",
                             s.toolbar_opacity, 1, 100, "%",
                             &m_toolbarOpacity, this));

    addSection("确认截图后", "点击主按钮、按回车或双击选区时生效。下拉菜单可临时改选，文件位置和格式在「存储」中设置。");
    addBlock(comboRowData("普通截图", "从桌面、其他应用或托盘截图时执行",
        {{"复制到剪贴板", "copy"}, {"保存到文件", "save"}, {"复制并保存", "both"}},
        0, &m_captureOutput, this, ElaIconType::CameraViewfinder));
    auto pageOutputs = [](const QString& only) -> QList<QPair<QString, QVariant>> {
        return {{only, "none"}, {"跟随普通截图", "inherit"}, {"同时复制", "copy"},
                {"同时保存", "save"}, {"同时复制并保存", "both"}};
    };
    addBlock(comboRowData("OCR 识别页", "在本页识别，可额外复制或保存截图",
        pageOutputs("仅在本页识别"), 0, &m_ocrCaptureOutput, this, ElaIconType::Text));
    addBlock(comboRowData("AI 翻译页", "插入当前草稿，可额外复制或保存截图",
        pageOutputs("仅插入草稿"), 0, &m_translationCaptureOutput, this, ElaIconType::Language));
    m_captureOutput->setObjectName("captureOutput");
    m_ocrCaptureOutput->setObjectName("ocrCaptureOutput");
    m_translationCaptureOutput->setObjectName("translationCaptureOutput");
    loadCaptureOutputs(s);

    addSection("全屏十字准星", "拖动截图时贯穿整屏的辅助线，用于对齐。");
    auto* crosshairSwitch = toggleRow("显示全屏十字线", "关闭后只显示鼠标",
                                      s.crosshair_enabled,
                                      &m_crosshairEnabled, this);
    addBlock(crosshairSwitch);

    // 控制项先于从属项，显隐切换时保持从上到下的依赖顺序。
    auto* invertCard = toggleRow("反色十字线",
                                 "用差值混合绘制，深浅背景都清晰",
                                 s.crosshair_invert, &m_crosshairInvert, this);
    addBlock(invertCard);

    auto* crosshairColorCard = colorRow(this, "十字线颜色", "深色背景下建议用亮色",
                                        s.crosshair_color, &m_crosshairColor);
    auto* alphaCard = sliderRow("不透明度", "越低越不遮挡画面",
                                s.crosshair_alpha, 10, 100, "%",
                                &m_crosshairAlpha, this);
    addBlock(alphaCard);
    auto* thicknessCard = sliderRow("线条粗细", "线条宽度（物理像素）",
                                    s.crosshair_thickness, 1, 10, " px",
                                    &m_crosshairThickness, this);
    addBlock(thicknessCard);

    m_screenshotCrosshairRows = {crosshairColorCard, alphaCard, thicknessCard, invertCard};
    m_screenshotCrosshairColorRows = {crosshairColorCard, alphaCard};
    for (auto* toggle : {m_crosshairEnabled, m_crosshairInvert})
        connect(toggle, &ElaToggleSwitch::toggled, this, &CaptureSettingsPage::refreshRows);
    refreshRows();

    addSection("鼠标光标");
    addBlock(toggleRow("键盘微调准星", "每次按下移动 1 个屏幕物理像素，长按不连发",
        s.cursor_keyboard_enabled, &m_cursorKeyboardEnabled, this));
    addBlock(comboRowData("准星移动按键", "不按住 Ctrl、Shift 或 Alt 时生效",
        {{"方向键", "arrows"}, {"WASD", "wasd"}, {"方向键和 WASD", "both"}}, 0,
        &m_cursorKeyboardMode, this));
    m_cursorKeyboardEnabled->setObjectName("cursorKeyboardEnabled");
    m_cursorKeyboardMode->setObjectName("cursorKeyboardMode");
    m_cursorKeyboardMode->setCurrentIndex(m_cursorKeyboardMode->findData(s.cursor_keyboard_mode));
    m_cursorKeyboardMode->setEnabled(s.cursor_keyboard_enabled);
    connect(m_cursorKeyboardEnabled, &ElaToggleSwitch::toggled, m_cursorKeyboardMode, &QWidget::setEnabled);
    addBlock(toggleRow("使用系统十字光标",
                             "关闭后截图时隐藏光标，仅由十字准星定位",
                             s.cursor_enabled, &m_cursorEnabled, this));
}

void CaptureSettingsPage::loadCaptureOutputs(const Settings& s)
{
    m_captureOutput->setCurrentIndex(m_captureOutput->findData(s.capture_output));
    m_ocrCaptureOutput->setCurrentIndex(m_ocrCaptureOutput->findData(s.ocr_capture_output));
    m_translationCaptureOutput->setCurrentIndex(m_translationCaptureOutput->findData(s.translation_capture_output));
}

void CaptureSettingsPage::load(const Settings& s)
{
    m_hotkeyEdit->setKeySequence(QKeySequence(s.hotkey));
    m_toolbarOpacity->setValue(s.toolbar_opacity);
    loadCaptureOutputs(s);
    m_crosshairColor->setColor(s.crosshair_color);
    m_crosshairAlpha->setValue(s.crosshair_alpha);
    m_crosshairThickness->setValue(s.crosshair_thickness);
    setToggle(m_crosshairInvert, s.crosshair_invert);
    setToggle(m_crosshairEnabled, s.crosshair_enabled);
    setToggle(m_cursorEnabled, s.cursor_enabled);
    setToggle(m_cursorKeyboardEnabled, s.cursor_keyboard_enabled);
    m_cursorKeyboardMode->setEnabled(s.cursor_keyboard_enabled);
    m_cursorKeyboardMode->setCurrentIndex(m_cursorKeyboardMode->findData(s.cursor_keyboard_mode));
    refreshRows();
}

void CaptureSettingsPage::collect(Settings& draft) const
{
    draft.hotkey = m_hotkeyEdit->keySequence().toString(QKeySequence::PortableText);
    draft.toolbar_opacity = m_toolbarOpacity->value();
    draft.capture_output = m_captureOutput->currentData().toString();
    draft.ocr_capture_output = m_ocrCaptureOutput->currentData().toString();
    draft.translation_capture_output = m_translationCaptureOutput->currentData().toString();
    draft.crosshair_color = m_crosshairColor->color();
    draft.crosshair_alpha = m_crosshairAlpha->value();
    draft.crosshair_thickness = m_crosshairThickness->value();
    draft.crosshair_invert = m_crosshairInvert->getIsToggled();
    draft.crosshair_enabled = m_crosshairEnabled->getIsToggled();
    draft.cursor_enabled = m_cursorEnabled->getIsToggled();
    draft.cursor_keyboard_enabled = m_cursorKeyboardEnabled->getIsToggled();
    draft.cursor_keyboard_mode = m_cursorKeyboardMode->currentData().toString();
}

QString CaptureSettingsPage::validationError() const
{
    if (m_hotkeyEdit->keySequence().isEmpty()) return "请先录入截图快捷键。";
    return {};
}

void CaptureSettingsPage::refreshRows()
{
    const bool master = m_crosshairEnabled->getIsToggled();
    const bool invert = m_crosshairInvert->getIsToggled();
    setRowsVisible(m_screenshotCrosshairRows, master);
    // 反色仍使用线宽，但不使用自定义颜色和不透明度。
    setRowsVisible(m_screenshotCrosshairColorRows, master && !invert);
}

MagnifierSettingsPage::MagnifierSettingsPage(const Settings& s)
    : SettingsPage("放大镜", "截图时跟随光标的像素级放大镜。")
{
    QList<QWidget*> rows;   // 总开关关闭时隐藏从属卡片与分区标题。

    addSection("基本");
    auto* enableCard = toggleRow("启用像素放大镜",
                                 "关闭后在光标旁改为显示坐标与色值标签",
                                 s.magnifier_enabled, &m_magnifierEnabled, this);
    addBlock(enableCard);

    auto* wheelZoomCard = toggleRow("允许滚轮实时调节倍率",
                                    "截图过程中滚动滚轮即可缩放放大镜",
                                    s.magnifier_wheel_zoom, &m_magnifierWheelZoom, this);
    addBlock(wheelZoomCard);
    rows << wheelZoomCard;

    auto* defaultZoomCard = decimalSliderRow(
        "默认放大倍率", "开启滚轮调节时使用的初始倍率",
        s.magnifier_zoom, 4.0, 20.0, 1, "×", &m_magnifierZoom, this);
    addBlock(defaultZoomCard);
    rows << defaultZoomCard;

    auto* fixedZoomCard = decimalSliderRow(
        "固定放大镜倍率", "滚轮调节关闭时使用的倍率",
        s.magnifier_fixed_zoom, 4.0, 20.0, 1, "×", &m_magnifierFixedZoom, this);
    addBlock(fixedZoomCard);
    rows << fixedZoomCard;

    auto* sizeCard = sliderRow("源区域半径",
                               "从光标处向四周取样的像素范围；半径越大视野越广、倍率越低",
                               s.magnifier_size, 5, 30, " px",
                               &m_magnifierSize, this);
    addBlock(sizeCard);
    rows << sizeCard;

    rows << addSection("放大镜十字线", "标记放大区域正中心的像素。");
    auto* magCrossInvertCard = toggleRow("反色十字线", {},
                                         s.magnifier_cross_invert,
                                         &m_magCrossInvert, this);
    addBlock(magCrossInvertCard);
    auto* magCrossColorCard = colorRow(this, "十字线颜色", {},
                                       s.magnifier_cross_color, &m_magCrossColor);
    auto* magCrossAlphaCard = sliderRow("不透明度", {},
                                        s.magnifier_cross_alpha, 30, 100, "%",
                                        &m_magCrossAlpha, this);
    addBlock(magCrossAlphaCard);
    auto* magCrossThicknessCard = sliderRow("线条粗细", {},
                                            s.magnifier_cross_thickness, 1, 10, " px",
                                            &m_magCrossThickness, this);
    addBlock(magCrossThicknessCard);
    m_magCrossColorRows = {magCrossColorCard, magCrossAlphaCard};
    rows << magCrossColorCard << magCrossAlphaCard << magCrossThicknessCard << magCrossInvertCard;

    rows << addSection("像素网格", "在放大镜上覆盖网格线，便于逐像素取色。");
    auto* gridCard = toggleRow("绘制像素网格线", {},
                               s.grid_enabled, &m_gridEnabled, this);
    addBlock(gridCard);
    auto* gridColorCard = colorRow(this, "网格线颜色", {},
                                   s.grid_color, &m_gridColor);
    auto* gridAlphaCard = sliderRow("网格线不透明度", {},
                                    s.grid_alpha, 1, 100, "%",
                                    &m_gridAlpha, this);
    addBlock(gridAlphaCard);
    m_gridRows = {gridColorCard, gridAlphaCard};
    rows << gridCard << gridColorCard << gridAlphaCard;

    rows << addSection("屏幕边缘策略", "光标贴近屏幕边缘时如何填充放大镜。");
    auto* edgeModeCard = comboRow("边缘处理", "裁剪：只显示屏幕内区域；填充：保持固定大小并补色",
                                 {"裁剪到屏幕边缘", "保持固定大小（填充边缘）"},
                                 s.edge_mode == "crop" ? 0 : 1,
                                 &m_edgeModeCombo, this);
    addBlock(edgeModeCard);
    rows << edgeModeCard;
    auto* edgeColorCard = colorRow(this, "填充颜色", "边缘填充时使用的底色",
                                   s.edge_color, &m_edgeColor);
    m_edgeColorRows = {edgeColorCard};
    rows << edgeColorCard;

    rows << addSection("倍率标签", "显示当前放大倍率的提示气泡。");
    auto* zoomLabelCard = toggleRow("显示放大倍率标签", {},
                                    s.zoom_label_enabled,
                                    &m_zoomLabelEnabled, this);
    addBlock(zoomLabelCard);
    m_zoomLabelRows = labelColorRows(this, "文本", s.zoom_label_text_color, s.zoom_label_text_alpha,
                                     &m_zoomLabelTextColor, &m_zoomLabelTextAlpha);
    m_zoomLabelRows += labelColorRows(this, "背景", s.zoom_label_bg_color, s.zoom_label_bg_alpha,
                                      &m_zoomLabelBgColor, &m_zoomLabelBgAlpha);
    rows << zoomLabelCard;
    rows += m_zoomLabelRows;

    // 滚轮调节开启时显示默认倍率，否则显示固定倍率。
    m_wheelZoomRows = {defaultZoomCard};
    m_fixedZoomRows = {fixedZoomCard};
    m_magnifierRows = rows;

    for (auto* toggle : {m_magnifierEnabled, m_magnifierWheelZoom, m_gridEnabled, m_zoomLabelEnabled, m_magCrossInvert})
        connect(toggle, &ElaToggleSwitch::toggled, this, &MagnifierSettingsPage::refreshRows);
    connect(m_edgeModeCombo, &QComboBox::currentIndexChanged, this, &MagnifierSettingsPage::refreshRows);
    refreshRows();
}

void MagnifierSettingsPage::load(const Settings& s)
{
    setToggle(m_magnifierEnabled, s.magnifier_enabled);
    m_magnifierZoom->setValue(qRound(s.magnifier_zoom * 10));
    m_magnifierFixedZoom->setValue(qRound(s.magnifier_fixed_zoom * 10));
    setToggle(m_magnifierWheelZoom, s.magnifier_wheel_zoom);
    m_magnifierSize->setValue(s.magnifier_size);
    m_magCrossColor->setColor(s.magnifier_cross_color);
    m_magCrossAlpha->setValue(s.magnifier_cross_alpha);
    m_magCrossThickness->setValue(s.magnifier_cross_thickness);
    setToggle(m_magCrossInvert, s.magnifier_cross_invert);
    setToggle(m_gridEnabled, s.grid_enabled);
    m_gridColor->setColor(s.grid_color);
    m_gridAlpha->setValue(s.grid_alpha);
    m_edgeModeCombo->setCurrentIndex(s.edge_mode == "crop" ? 0 : 1);
    m_edgeColor->setColor(s.edge_color);
    setToggle(m_zoomLabelEnabled, s.zoom_label_enabled);
    m_zoomLabelTextColor->setColor(s.zoom_label_text_color);
    m_zoomLabelTextAlpha->setValue(s.zoom_label_text_alpha);
    m_zoomLabelBgColor->setColor(s.zoom_label_bg_color);
    m_zoomLabelBgAlpha->setValue(s.zoom_label_bg_alpha);
    refreshRows();
}

void MagnifierSettingsPage::collect(Settings& draft) const
{
    draft.magnifier_enabled = m_magnifierEnabled->getIsToggled();
    draft.magnifier_zoom = m_magnifierZoom->value() / 10.0;
    draft.magnifier_fixed_zoom = m_magnifierFixedZoom->value() / 10.0;
    draft.magnifier_wheel_zoom = m_magnifierWheelZoom->getIsToggled();
    draft.magnifier_size = m_magnifierSize->value();
    draft.magnifier_cross_color = m_magCrossColor->color();
    draft.magnifier_cross_alpha = m_magCrossAlpha->value();
    draft.magnifier_cross_thickness = m_magCrossThickness->value();
    draft.magnifier_cross_invert = m_magCrossInvert->getIsToggled();
    draft.grid_enabled = m_gridEnabled->getIsToggled();
    draft.grid_color = m_gridColor->color();
    draft.grid_alpha = m_gridAlpha->value();
    draft.edge_mode = m_edgeModeCombo->currentIndex() == 0 ? "crop" : "pad";
    draft.edge_color = m_edgeColor->color();
    draft.zoom_label_enabled = m_zoomLabelEnabled->getIsToggled();
    draft.zoom_label_text_color = m_zoomLabelTextColor->color();
    draft.zoom_label_text_alpha = m_zoomLabelTextAlpha->value();
    draft.zoom_label_bg_color = m_zoomLabelBgColor->color();
    draft.zoom_label_bg_alpha = m_zoomLabelBgAlpha->value();
}

void MagnifierSettingsPage::refreshRows()
{
    const bool master = m_magnifierEnabled->getIsToggled();
    setRowsVisible(m_magnifierRows, master);

    // 倍率行互斥：滚轮调节开启时用「默认倍率」，否则用「固定倍率」
    const bool wheel = m_magnifierWheelZoom->getIsToggled();
    setRowsVisible(m_wheelZoomRows, master && wheel);
    setRowsVisible(m_fixedZoomRows, master && !wheel);

    // 子分组的从属行
    setRowsVisible(m_gridRows, master && m_gridEnabled->getIsToggled());
    setRowsVisible(m_zoomLabelRows, master && m_zoomLabelEnabled->getIsToggled());
    setRowsVisible(m_magCrossColorRows, master && !m_magCrossInvert->getIsToggled());

    // 边缘填充色仅在选择「填充」策略时才有意义
    const bool pad = (m_edgeModeCombo->currentIndex() == 1);
    setRowsVisible(m_edgeColorRows, master && pad);
}

ColorSettingsPage::ColorSettingsPage(const Settings& s)
    : SettingsPage("坐标与颜色", "光标旁的坐标标签、像素色值标签与取色复制规则。")
{
    addSection("屏幕坐标标签");
    auto* coordCard = toggleRow("显示屏幕坐标标签", "显示光标的物理屏幕坐标",
                                s.coord_label_enabled, &m_coordLabelEnabled, this);
    addBlock(coordCard);
    m_coordLabelRows = labelColorRows(this, "文字", s.coord_label_text_color, s.coord_label_text_alpha,
                                      &m_coordTextColor, &m_coordTextAlpha);
    m_coordLabelRows += labelColorRows(this, "背景", s.coord_label_bg_color, s.coord_label_bg_alpha,
                                       &m_coordBgColor, &m_coordBgAlpha);

    addSection("像素颜色标签");
    auto* colorCard = toggleRow("显示像素颜色标签", "显示光标所在像素的颜色",
                                s.color_label_enabled, &m_colorLabelEnabled, this);
    addBlock(colorCard);
    m_colorLabelRows = labelColorRows(this, "文字", s.color_label_text_color, s.color_label_text_alpha,
                                      &m_colorTextColor, &m_colorTextAlpha);
    m_colorLabelRows += labelColorRows(this, "背景", s.color_label_bg_color, s.color_label_bg_alpha,
                                       &m_colorBgColor, &m_colorBgAlpha);
    auto* formatCard = comboRow("颜色显示格式", "默认表示法；截图时可用下方设置的快捷键临时切换",
                                {"RGB", "十六进制 (Hex)"},
                                s.color_format == "rgb" ? 0 : 1,
                                &m_colorFormatCombo, this);
    addBlock(formatCard);
    addBlock(toggleRow("显示颜色方块", "色值左侧显示当前像素颜色，方块始终不透明",
                             s.color_swatch_enabled, &m_colorSwatchEnabled, this));
    // 颜色格式同时决定「复制取色」的文本形式，因此始终显示。
    for (auto* toggle : {m_coordLabelEnabled, m_colorLabelEnabled})
        connect(toggle, &ElaToggleSwitch::toggled, this, &ColorSettingsPage::refreshRows);

    addSection("取色复制", "截图状态下按快捷键即可把光标下的颜色放进剪贴板。");
    m_copyColorKeyEdit = new ShortcutEdit(s.copy_color_key, this);
    addBlock(row("复制颜色快捷键", {}, m_copyColorKeyEdit, this));
    addBlock(comboRow("切换颜色格式快捷键", "同步切换标签与复制格式（RGB / Hex）",
        {"Shift（单独按下）", "自定义快捷键"}, s.color_format_key == "Shift" ? 0 : 1,
        &m_colorFormatKeyMode, this));
    m_colorFormatKeyEdit = new ShortcutEdit(
        s.color_format_key == "Shift" ? QString() : s.color_format_key, this);
    auto* formatKeyRow = row("自定义切换快捷键", {}, m_colorFormatKeyEdit, this);
    m_colorFormatKeyEdit->setObjectName("colorFormatKeyEdit");
    m_colorFormatKeyMode->setObjectName("colorFormatKeyMode");
    addBlock(formatKeyRow);
    formatKeyRow->setVisible(m_colorFormatKeyMode->currentIndex() == 1);
    connect(m_colorFormatKeyMode, &QComboBox::currentIndexChanged, formatKeyRow,
        [formatKeyRow](int index) { formatKeyRow->setVisible(index == 1); });
    addBlock(toggleRow("Hex 复制时带 # 号", "例如 #1A2B3C",
                             s.copy_hex_prefix, &m_copyHexPrefix, this));
    addBlock(toggleRow("RGB 复制时带 rgb() 包裹", "例如 rgb(26, 43, 60)",
                             s.copy_rgb_prefix, &m_copyRgbPrefix, this));

    refreshRows();
}

void ColorSettingsPage::load(const Settings& s)
{
    setToggle(m_coordLabelEnabled, s.coord_label_enabled);
    m_coordTextColor->setColor(s.coord_label_text_color);
    m_coordTextAlpha->setValue(s.coord_label_text_alpha);
    m_coordBgColor->setColor(s.coord_label_bg_color);
    m_coordBgAlpha->setValue(s.coord_label_bg_alpha);
    setToggle(m_colorLabelEnabled, s.color_label_enabled);
    m_colorTextColor->setColor(s.color_label_text_color);
    m_colorTextAlpha->setValue(s.color_label_text_alpha);
    m_colorBgColor->setColor(s.color_label_bg_color);
    m_colorBgAlpha->setValue(s.color_label_bg_alpha);
    m_colorFormatCombo->setCurrentIndex(s.color_format == "rgb" ? 0 : 1);
    m_copyColorKeyEdit->setKeySequence(QKeySequence(s.copy_color_key));
    m_colorFormatKeyMode->setCurrentIndex(s.color_format_key == "Shift" ? 0 : 1);
    m_colorFormatKeyEdit->setKeySequence(s.color_format_key == "Shift" ? QKeySequence() : QKeySequence(s.color_format_key));
    setToggle(m_colorSwatchEnabled, s.color_swatch_enabled);
    setToggle(m_copyHexPrefix, s.copy_hex_prefix);
    setToggle(m_copyRgbPrefix, s.copy_rgb_prefix);
    refreshRows();
}

void ColorSettingsPage::collect(Settings& draft) const
{
    draft.coord_label_enabled = m_coordLabelEnabled->getIsToggled();
    draft.coord_label_text_color = m_coordTextColor->color();
    draft.coord_label_text_alpha = m_coordTextAlpha->value();
    draft.coord_label_bg_color = m_coordBgColor->color();
    draft.coord_label_bg_alpha = m_coordBgAlpha->value();
    draft.color_label_enabled = m_colorLabelEnabled->getIsToggled();
    draft.color_label_text_color = m_colorTextColor->color();
    draft.color_label_text_alpha = m_colorTextAlpha->value();
    draft.color_label_bg_color = m_colorBgColor->color();
    draft.color_label_bg_alpha = m_colorBgAlpha->value();
    draft.color_format = m_colorFormatCombo->currentIndex() == 0 ? "rgb" : "hex";
    draft.copy_color_key = m_copyColorKeyEdit->keySequence().toString(QKeySequence::PortableText);
    draft.color_format_key = formatKey();
    draft.color_swatch_enabled = m_colorSwatchEnabled->getIsToggled();
    draft.copy_hex_prefix = m_copyHexPrefix->getIsToggled();
    draft.copy_rgb_prefix = m_copyRgbPrefix->getIsToggled();
}

QString ColorSettingsPage::formatKey() const
{
    return m_colorFormatKeyMode->currentIndex() == 0 ? QStringLiteral("Shift")
        : m_colorFormatKeyEdit->keySequence().toString(QKeySequence::PortableText);
}

QString ColorSettingsPage::validationError() const
{
    const QString key = formatKey();
    if (key.isEmpty() || key == "Esc" || (key != "Shift" && QKeySequence(key) == m_copyColorKeyEdit->keySequence()))
        return "请选择颜色格式切换快捷键，且不能与复制颜色或 Esc 取消键相同。";
    return {};
}

void ColorSettingsPage::refreshRows()
{
    setRowsVisible(m_coordLabelRows, m_coordLabelEnabled->getIsToggled());
    setRowsVisible(m_colorLabelRows, m_colorLabelEnabled->getIsToggled());
}
