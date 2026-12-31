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

enum class Tool { Select, Rectangle, Ellipse, Line, Arrow, Pen, Marker, Text, Number, Mosaic };
enum class ArrowStyle { Standard, Tapered };
enum class Layer { Annotation, Mosaic, Fill };

constexpr bool isAreaShape(Tool tool) { return tool == Tool::Rectangle || tool == Tool::Ellipse; }
constexpr bool canFill(Tool tool) { return isAreaShape(tool) || tool == Tool::Number; }

struct Style {
    QColor color{239, 68, 68};
    int size = 0; // 逻辑像素，0 使用工具默认值
    ArrowStyle arrow = ArrowStyle::Standard;
    bool filled = false;
};

struct SizeRange { int minimum, initial, maximum; };
SizeRange sizeRange(Tool tool);

struct Mark {
    Tool tool = Tool::Select;
    Style style;
    QPoint start, end;
    QPolygon points;
    QString text;
    int number = 0;
    QRect paintClip; // 标注创建时的画布，重框不会让原本落在画布外的笔迹显现

    Layer layer() const {
        if (tool == Tool::Mosaic) return Layer::Mosaic;
        return isAreaShape(tool) && style.filled ? Layer::Fill : Layer::Annotation;
    }
    bool box() const { return isAreaShape(tool) || tool == Tool::Mosaic; }
    QRegion fillRegion() const;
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

// 只保存本屏物理像素坐标。选区移动时，遮挡和其他标注保持对准原来的屏幕内容。
class Editor {
public:
    Editor(QSize pixels, qreal scale);
    QRect crop() const { return m_scene.crop; }
    const QList<Mark>& marks() const { return m_previewMarks.isEmpty() ? m_scene.marks : m_previewMarks; }
    const Mark* selected() const;
    int selection() const { return m_selected; }
    bool hasPrivacy() const;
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
    void drag(QPoint point, bool constrain);
    void release(QPoint point, bool constrain);
    void cancel();
    void nudge(QPoint delta);
    void previewSize(int size);
    void setStyle(Style style);
    void setText(QPoint point, const QString& text, Style style, bool replace);
    void remove();
    void clearMarks();
    void undo();
    void redo();

private:
    struct Scene { QRect crop; QList<Mark> marks; };
    enum class Gesture { None, MoveCrop, ResizeCrop, Draw, MoveMark, ResizeMark, MoveStart, MoveEnd };
    void remember(const Scene& before);
    int hit(QPoint point) const;
    Gesture endpointAt(QPoint point) const;
    bool movingEndpoint() const { return m_gesture == Gesture::MoveStart || m_gesture == Gesture::MoveEnd; }
    bool onSelectedSegment(QPoint point, Tool tool) const;
    Qt::Edges markEdges(QPoint point) const;
    void moveMark(QPoint delta);
    void applyStyle(Mark& mark, Style style) const;

    const QRect m_screen;
    const qreal m_scale;
    Scene m_scene, m_before;
    QList<Mark> m_previewMarks;
    QList<Scene> m_undo, m_redo;
    int m_selected = -1;
    Gesture m_gesture = Gesture::None;
    QPoint m_origin;
    QPoint m_directionOrigin;
    Qt::CursorShape m_endpointCursor = Qt::SizeHorCursor;
    Qt::Edges m_edges;
};

QList<QPoint> handles(const QRect& rect);

} // namespace Capture
