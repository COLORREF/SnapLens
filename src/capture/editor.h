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
    bool busy() const { return m_active.has_value(); }
    // 新滤镜总是最上层，绘制过程中底下的图层保持不变。
    const LayerStack* filterUnderlay() const {
        return gesture() == Gesture::Draw && isFilterTool(selected()->tool) ? &m_active->before.layers : nullptr;
    }
    bool adjustingCrop() const { return gesture() == Gesture::MoveCrop || gesture() == Gesture::ResizeCrop; }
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
    void previewBrushWidth(int width, Tool active = Tool::Select);
    void previewAngle(int angle);
    void setStyle(Style style, Tool active = Tool::Select);
    bool editingText() const { return m_textBefore.has_value(); }
    bool textControlHit(QPoint point) const;
    void beginText(QPoint point, Style style, bool replace, int logicalWidth = 220);
    void updateText(const QString& text);
    void finishText(bool commit);
    void setText(QPoint point, const QString& text, Style style, bool replace);
    void previewWatermark(const Watermark& value);
    void cancelPreview() { m_previewLayers.reset(); }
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
    // 按下时捕获手势和快照，松手或取消时一并释放。文字编辑可跨越多次手势。
    struct ActiveGesture {
        Control hit;
        Scene before;
        QPoint origin;
        QPoint directionOrigin;
        QPoint drawOffset;
        bool movingDraft = false;
    };
    Gesture gesture() const { return m_active ? m_active->hit.gesture : Gesture::None; }
    Control hitAt(QPoint point, Tool tool) const;
    Control controlAt(QPoint point, Tool tool) const;
    void remember(const Scene& before);
    Gesture endpointAt(QPoint point) const;
    bool movingEndpoint() const { return gesture() == Gesture::MoveStart || gesture() == Gesture::MoveEnd; }
    int moveTarget(QPoint point, Tool tool) const;
    void dragCrop(QPoint point);
    void dragDraft(QPoint point, bool constrain);
    void dragEndpoint(Mark& mark, QPoint point, bool constrain);
    void dragFrame(Mark& mark, QPoint point, bool constrain);
    void moveMark(QPoint delta);
    void previewStyle(Style style, Tool active);
    void commitPreview();

    const QRect m_screen;
    const qreal m_scale;
    Scene m_scene;
    std::optional<ActiveGesture> m_active;
    std::optional<Scene> m_textBefore;
    std::optional<LayerStack> m_previewLayers;
    QList<Scene> m_undo, m_redo;
    int m_selected = -1;
};

} // namespace Capture
