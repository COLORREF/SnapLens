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

void drawEditor(QPainter& painter, const Editor& editor, const ScreenShot& shot, bool showGrips);
Images renderImages(const Editor& editor, const ScreenShot& shot, Actions actions);
} // namespace Capture
