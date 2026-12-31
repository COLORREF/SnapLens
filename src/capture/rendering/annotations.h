#pragma once

#include <QPixmap>

class QPainter;
struct ScreenShot;
namespace Capture {
class Editor;
class LayerStack;
struct Mark;

// 样式面板与截图共用箭头和编号的绘制逻辑。
void drawArrow(QPainter& painter, const Mark& mark, qreal scale);
void drawNumber(QPainter& painter, const Mark& mark, qreal scale);

// 标注在遮罩之前以本屏物理像素合成，手柄在遮罩和选区描边之后绘制。
void drawEditorScene(QPainter& painter, const LayerStack& layers, const ScreenShot& shot, const QRect& frame);
void drawEditorGrips(QPainter& painter, const Editor& editor, const ScreenShot& shot, bool selecting);
QPixmap renderImage(const Editor& editor, const ScreenShot& shot);
} // namespace Capture
