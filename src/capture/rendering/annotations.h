#pragma once

#include "capture/capture_destination.h"
#include <QPixmap>

class QPainter;
struct ScreenShot;
namespace Capture {
class Editor;

struct Images {
    QPixmap recognition; // OCR 和翻译，已合成遮挡
    QPixmap output;      // 复制、保存和钉图，已合成所有标注
    bool redacted = false;
};

// 标注在遮罩之前以本屏物理像素合成，手柄在遮罩和选区描边之后绘制。
void drawAnnotationLayer(QPainter& painter, const Editor& editor, const ScreenShot& shot, const QRect& frame);
void drawEditorGrips(QPainter& painter, const Editor& editor, const ScreenShot& shot, bool selecting);
Images renderImages(const Editor& editor, const ScreenShot& shot, Actions actions);
} // namespace Capture
