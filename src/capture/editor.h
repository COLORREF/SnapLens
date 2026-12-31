#pragma once

#include <QColor>
#include <QFont>
#include <QLineF>
#include <QList>
#include <QPainterPath>
#include <QPolygon>
#include <QRegion>
#include <QString>
#include <optional>

namespace Capture {

enum class Tool { Select, Rectangle, Ellipse, Line, Arrow, Pen, Marker, Text, Number, Mosaic, Highlight, Watermark };
enum class ArrowStyle { Standard, Tapered };
enum class Layer { Highlight, Annotation, Mosaic, Fill };

constexpr bool isAreaShape(Tool tool) { return tool == Tool::Rectangle || tool == Tool::Ellipse; }
constexpr bool isBoxTool(Tool tool) { return isAreaShape(tool) || tool == Tool::Mosaic || tool == Tool::Highlight; }
constexpr bool canFill(Tool tool) { return isAreaShape(tool) || tool == Tool::Number; }

struct Style {
    QColor color{239, 68, 68};
    int size = 0; // 高亮使用 0–100 的遮罩不透明度，其余工具使用逻辑像素（0 取默认值）
    ArrowStyle arrow = ArrowStyle::Standard;
    bool filled = false;
    bool ellipse = false;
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

    Layer layer() const {
        if (tool == Tool::Highlight) return Layer::Highlight;
        if (tool == Tool::Mosaic) return Layer::Mosaic;
        return isAreaShape(tool) && style.filled ? Layer::Fill : Layer::Annotation;
    }
    bool box() const { return isBoxTool(tool); }
    QRegion fillRegion() const;
    QPainterPath highlightPath() const;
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
    bool hit(QPoint point, qreal scale) const;
    void translate(QPoint delta);
};

// 整个当前屏幕是标注画布，坐标使用本屏物理像素。选区只决定成图范围。
class Editor {
public:
    Editor(QSize pixels, qreal scale);
    QRect crop() const { return m_scene.crop; }
    const QList<Mark>& marks() const { return m_previewMarks.isEmpty() ? m_scene.marks : m_previewMarks; }
    const Watermark* watermark() const;
    const Mark* selected() const;
    int selection() const { return m_selected; }
    bool hasPrivacy() const;
    int highlightOpacity() const; // 没有亮区时返回 -1，保留工具栏中下次绘制的设置
    bool busy() const { return m_gesture != Gesture::None; }
    bool adjustingCrop() const { return m_gesture == Gesture::MoveCrop || m_gesture == Gesture::ResizeCrop; }
    bool adjustingSegment() const;
    bool canUndo() const { return !m_undo.isEmpty(); }
    bool canRedo() const { return !m_redo.isEmpty(); }
    void clear();
    void setCrop(QRect rect);
    void deselect() { m_previewMarks.clear(); m_selected = -1; }
    Qt::CursorShape cursor(QPoint point, Tool tool) const;
    bool press(QPoint point, Tool tool, Style style);
    bool setDrawingMove(bool enabled, QPoint pointer);
    void drag(QPoint point, bool constrain);
    void release(QPoint point, bool constrain);
    void cancel();
    void nudge(QPoint delta);
    void previewSize(int size, Tool active = Tool::Select);
    void setStyle(Style style, Tool active = Tool::Select);
    void setText(QPoint point, const QString& text, Style style, bool replace);
    void previewWatermark(const Watermark& value);
    void cancelWatermarkPreview() { m_previewWatermark.reset(); }
    void setWatermark(const Watermark& value);
    void removeWatermark();
    void remove();
    void clearMarks();
    void undo();
    void redo();

private:
    struct Scene { QRect crop; QList<Mark> marks; std::optional<Watermark> watermark; };
    enum class Gesture { None, MoveCrop, ResizeCrop, Draw, MoveMark, ResizeMark, MoveStart, MoveEnd };
    void remember(const Scene& before);
    int hit(QPoint point) const;
    Gesture endpointAt(QPoint point) const;
    bool movingEndpoint() const { return m_gesture == Gesture::MoveStart || m_gesture == Gesture::MoveEnd; }
    int moveTarget(QPoint point, Tool tool) const;
    Qt::Edges markEdges(QPoint point) const;
    void moveMark(QPoint delta);
    void applyStyle(Mark& mark, Style style) const;
    void previewHighlight(int opacity);

    const QRect m_screen;
    const qreal m_scale;
    Scene m_scene, m_before;
    QList<Mark> m_previewMarks;
    std::optional<Watermark> m_previewWatermark;
    QList<Scene> m_undo, m_redo;
    int m_selected = -1;
    Gesture m_gesture = Gesture::None;
    QPoint m_origin;
    bool m_movingDraft = false;
    QPoint m_drawOffset;
    QPoint m_directionOrigin;
    Qt::CursorShape m_endpointCursor = Qt::SizeHorCursor;
    Qt::Edges m_edges;
};

QList<QPoint> handles(const QRect& rect);

} // namespace Capture
