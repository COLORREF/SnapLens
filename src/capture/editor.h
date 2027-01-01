#pragma once

#include "layer_stack.h"
#include <optional>

namespace Capture {

// 整个当前屏幕是标注画布，坐标使用本屏物理像素。选区只决定成图范围。
class Editor {
public:
    Editor(QSize pixels, qreal scale);
    QRect crop() const { return m_scene.crop; }
    const LayerStack& layers() const { return m_previewLayers ? *m_previewLayers : m_scene.layers; }
    const QList<Mark>& marks() const { return layers().marks(); }
    const Watermark* watermark() const { return layers().watermark(); }
    const Mark* selected() const;
    int selection() const { return m_selected; }
    bool hasPrivacy() const { return layers().hasPrivacy(crop(), m_scale); }
    int highlightOpacity() const { return layers().highlightOpacity(); }
    bool busy() const { return m_gesture != Gesture::None; }
    bool adjustingCrop() const { return m_gesture == Gesture::MoveCrop || m_gesture == Gesture::ResizeCrop; }
    bool adjustingSegment() const;
    bool adjustingBox() const;
    bool canUndo() const { return !m_undo.isEmpty(); }
    bool canRedo() const { return !m_redo.isEmpty(); }
    void clear();
    void setCrop(QRect rect);
    void deselect();
    Qt::CursorShape cursor(QPoint point, Tool tool) const;
    bool emptyCropHit(QPoint point) const;
    bool press(QPoint point, Tool tool, Style style);
    bool setDrawingMove(bool enabled, QPoint pointer);
    void drag(QPoint point, bool constrain);
    void release(QPoint point, bool constrain);
    void cancel();
    void nudge(QPoint delta);
    void previewSize(int size, Tool active = Tool::Select);
    void previewAngle(int angle);
    void setStyle(Style style, Tool active = Tool::Select);
    bool editingText() const { return m_textBefore.has_value(); }
    bool textControlHit(QPoint point) const;
    void beginText(QPoint point, Style style, bool replace, int logicalWidth = 220);
    void updateText(const QString& text);
    void finishText(bool commit);
    void setText(QPoint point, const QString& text, Style style, bool replace);
    void previewWatermark(const Watermark& value);
    void cancelWatermarkPreview() { m_previewLayers.reset(); }
    void setWatermark(const Watermark& value);
    void removeWatermark();
    void remove();
    void clearMarks();
    void undo();
    void redo();

private:
    struct Scene { QRect crop; LayerStack layers; };
    enum class Gesture { None, MoveCrop, ResizeCrop, Draw, MoveMark, ResizeMark, MoveStart, MoveEnd, RotateMark };
    struct Control {
        Gesture gesture = Gesture::None;
        Qt::CursorShape cursor = Qt::ArrowCursor;
        Qt::Edges edges;
        int target = -1;
    };
    Control hitAt(QPoint point, Tool tool) const;
    Control controlAt(QPoint point, Tool tool) const;
    void remember(const Scene& before);
    Gesture endpointAt(QPoint point) const;
    bool movingEndpoint() const { return m_gesture == Gesture::MoveStart || m_gesture == Gesture::MoveEnd; }
    int moveTarget(QPoint point, Tool tool) const;
    void moveMark(QPoint delta);
    void applyStyle(Mark& mark, Style style) const;
    LayerStack& previewLayers();
    void previewStyle(Style style);
    void previewHighlight(int opacity);

    const QRect m_screen;
    const qreal m_scale;
    Scene m_scene, m_before;
    std::optional<Scene> m_textBefore;
    std::optional<LayerStack> m_previewLayers;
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

} // namespace Capture
