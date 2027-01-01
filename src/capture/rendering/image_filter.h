#pragma once

#include "capture/mark.h"

class QImage;
class QPainter;

namespace Capture {

// 输入与目标等大，DPR 为 1，透明处不参与取样。强度为物理像素，结果不透出底图。
void drawImageFilter(QPainter& painter, const QImage& source, const QRect& target, Tool tool, int strength);

} // namespace Capture
