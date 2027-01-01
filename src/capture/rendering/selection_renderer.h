#pragma once

#include <QColor>
#include <QRect>

class QPainter;
struct ScreenShot;

namespace Capture {

class Editor;
class SceneCache;

struct CrosshairStyle {
    QColor color = Qt::white;
    bool invert = true;
    int thickness = 1;
};

// 绘制时使用物理像素，返回后恢复调用方的逻辑坐标系。
void drawSelection(QPainter& painter, const ScreenShot& shot, const Editor& editor, const QRect& frame,
                   const QRect& cross, const CrosshairStyle& style, SceneCache* cache = nullptr);
void drawMagnifierGuides(QPainter& painter, qreal scale, const QRect& bounds,
                         QPoint center, const CrosshairStyle& style);
void drawColorSwatch(QPainter& painter, qreal scale, QPointF origin, qreal side,
                     const QColor& sample, const QColor& border);

} // namespace Capture
