#pragma once

#include "capture/layer_stack.h"
#include <QImage>
#include <QPixmap>

class QPainter;
struct ScreenShot;
namespace Capture {
class Editor;

// 每个覆盖层只保留最后一张马赛克合成图，选区遮罩、十字线和手柄始终单独绘制。
class SceneCache {
public:
    bool prepareMosaic(const LayerStack& layers, const ScreenShot& shot, const QRect& frame);
    const QImage& image() const { return m_image; }

private:
    QImage m_image;
    LayerStack m_layers;
    QRect m_frame;
    qint64 m_sourceKey = 0;
    qreal m_scale = 0;
};

// 样式面板与截图共用箭头和编号的绘制逻辑。
void drawArrow(QPainter& painter, const Mark& mark, qreal scale);
void drawNumber(QPainter& painter, const Mark& mark, qreal scale);

// 标注在遮罩之前以本屏物理像素合成，手柄在遮罩和选区描边之后绘制。
void drawEditorScene(QPainter& painter, const LayerStack& layers, const ScreenShot& shot, const QRect& frame,
                     SceneCache* cache = nullptr);
void drawEditorGrips(QPainter& painter, const Editor& editor, const ScreenShot& shot, bool selecting);
QPixmap renderImage(const Editor& editor, const ScreenShot& shot);
} // namespace Capture
