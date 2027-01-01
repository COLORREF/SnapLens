#pragma once

#include "mark.h"
#include <ElaWidgetToolsDef.h>
#include <QKeySequence>
#include <iterator>

namespace Capture {

// 按钮、效果菜单和快捷键共用工具定义。效果工具共用一个按钮，菜单顺序与表中一致。
struct AnnotationTool {
    Tool tool;
    Qt::Key key;
    ElaIconType::IconName icon;
    const char* buttonName;
    const char* label;
    const char* hint = nullptr;
    const char* menuName = nullptr;

    bool isEffect() const { return menuName != nullptr; }
    QString shortcut() const { return QKeySequence(QKeyCombination(key)).toString(); }
    QString title() const {
        auto text = QStringLiteral("%1（%2）").arg(QString::fromUtf8(label), shortcut());
        if (hint) text += QStringLiteral(" · ") + QString::fromUtf8(hint);
        return text;
    }
};

inline constexpr AnnotationTool annotationTools[] = {
    {Tool::Select, Qt::Key_V, ElaIconType::ArrowPointer, "mark_select", "选择 / 移动", "拖边框移动 · 拖白色手柄缩放"},
    {Tool::Rectangle, Qt::Key_R, ElaIconType::Rectangle, "mark_rectangle", "矩形", "描边或填充，Shift 画正方形"},
    {Tool::Ellipse, Qt::Key_O, ElaIconType::Circle, "mark_ellipse", "椭圆", "描边或填充，Shift 画正圆"},
    {Tool::Line, Qt::Key_L, ElaIconType::Minus, "mark_line", "直线", "拖动端点调整，拖动线身移动，Shift 限制角度"},
    {Tool::Arrow, Qt::Key_A, ElaIconType::ArrowUpRight, "mark_arrow", "箭头", "拖动端点调整，拖动箭身移动，Shift 限制角度"},
    {Tool::Pen, Qt::Key_P, ElaIconType::Pen, "mark_pen", "画笔"},
    {Tool::Marker, Qt::Key_H, ElaIconType::Highlighter, "mark_marker", "荧光笔"},
    {Tool::Text, Qt::Key_T, ElaIconType::T, "mark_text", "文字", "点击输入，拖动边框移动，拖动圆形手柄旋转"},
    {Tool::Number, Qt::Key_N, ElaIconType::Circle1, "mark_number", "自动编号", "点击递增，可选空心或填充"},
    {Tool::Mosaic, Qt::Key_M, ElaIconType::None, "mark_mosaic", "马赛克", "框选或画笔 · 色块大小", "effectMosaic"},
    {Tool::Blur, Qt::Key_B, ElaIconType::None, "mark_blur", "模糊", "框选或画笔 · 模糊半径", "effectBlur"},
    {Tool::Highlight, Qt::Key_G, ElaIconType::None, "mark_highlight", "高亮", "形状和遮罩不透明度", "effectHighlight"},
    {Tool::Watermark, Qt::Key_W, ElaIconType::None, "mark_watermark", "水印", "在选区内平铺文字", "effectWatermark"}
};

// 工具定义和每个工具的样式都用 Tool 作下标。
static_assert([] {
    for (int i = 0; i < int(std::size(annotationTools)); ++i)
        if (int(annotationTools[i].tool) != i) return false;
    return true;
}());

} // namespace Capture
