#pragma once

#include <QColor>
#include <QFont>
#include <QLineF>
#include <QList>
#include <QPainterPath>
#include <QPolygon>
#include <QRegion>
#include <QString>

namespace Capture {

enum class Tool { Select, Rectangle, Ellipse, Line, Arrow, Pen, Marker, Text, Number, Mosaic, Highlight, Watermark };
enum class ArrowStyle { Standard, Tapered };
// 图层类型只决定如何绘制。叠放位置由 LayerStack 统一管理。
enum class LayerKind { Annotation, Mosaic, Fill, Highlight, Watermark };

constexpr bool isAreaShape(Tool tool) { return tool == Tool::Rectangle || tool == Tool::Ellipse; }
constexpr bool isBoxTool(Tool tool) { return isAreaShape(tool) || tool == Tool::Mosaic || tool == Tool::Highlight; }
constexpr bool canFill(Tool tool) { return isAreaShape(tool) || tool == Tool::Number; }

struct Style {
    QColor color{239, 68, 68};
    int size = 0; // 逻辑像素，0 取默认值。高亮工具用此字段输入不透明度，入栈后由图层栈统一保存
    ArrowStyle arrow = ArrowStyle::Standard;
    bool filled = false;
    bool ellipse = false;
    int angle = 0; // 文字和框形标注围绕各自中心顺时针旋转，单位为度
};

struct SizeRange { int minimum, initial, maximum; };
SizeRange sizeRange(Tool tool);

// 水印随选区平铺，不参与普通标注的命中测试。字号和间距使用逻辑像素。
struct Watermark {
    static constexpr int MaxTextLength = 80;
    static constexpr SizeRange FontSize{8, 24, 96};
    static constexpr SizeRange Opacity{0, 30, 100};
    static constexpr SizeRange Angle{-180, -30, 180};
    static constexpr SizeRange Spacing{0, 80, 300};

    QString text = QStringLiteral("仅供参考");
    QColor color{128, 128, 128};
    int fontSize = FontSize.initial;
    int opacity = Opacity.initial;
    int angle = Angle.initial;
    int spacing = Spacing.initial;

    bool operator==(const Watermark& other) const {
        return text == other.text && color == other.color && fontSize == other.fontSize
            && opacity == other.opacity && angle == other.angle && spacing == other.spacing;
    }
};

struct Mark {
    Tool tool = Tool::Select;
    Style style;
    QPoint start, end;
    QPolygon points;
    QString text;
    int number = 0;
    QSize textBox{0, 0}; // 未旋转的物理宽度与手动最小高度，0 表示按内容计算

    LayerKind kind() const {
        if (tool == Tool::Highlight) return LayerKind::Highlight;
        if (tool == Tool::Mosaic) return LayerKind::Mosaic;
        return isAreaShape(tool) && style.filled ? LayerKind::Fill : LayerKind::Annotation;
    }
    bool box() const { return isBoxTool(tool); }
    QPainterPath boxPath() const; // 旋转后在屏幕物理像素坐标中的轮廓
    QRegion fillRegion() const;
    QPainterPath highlightPath() const { return boxPath(); }
    bool segment() const { return tool == Tool::Line || tool == Tool::Arrow; }
    int width(qreal scale) const;
    QFont font(qreal scale) const;
    QRect bounds(qreal scale) const;
    struct ArrowShape {
        QLineF shaft; // 渐粗箭头的箭身包含在 fill 中，无需单独描线
        QPolygonF fill;
        QRectF bounds(qreal width) const;
    };
    ArrowShape arrowShape(qreal scale) const;
    QPainterPath strokePath() const;
    bool insideOutline(QPoint point) const;
    bool hit(QPoint point, qreal scale) const;
    void translate(QPoint delta);
};

} // namespace Capture
