#include "image_filter.h"
#include <QGraphicsBlurEffect>
#include <QGraphicsPixmapItem>
#include <QGraphicsScene>
#include <QPainter>

namespace Capture {
namespace {

QRgb averageColor(const QImage& source)
{
    // 极细的笔迹可能只占取样矩形的千分之一。先累加预乘分量，最后再除以总权重。
    const auto image = source.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    quint64 red = 0, green = 0, blue = 0, alpha = 0;
    for (int y = 0; y < image.height(); ++y) {
        const auto* line = reinterpret_cast<const QRgb*>(image.constScanLine(y));
        for (int x = 0; x < image.width(); ++x) {
            red += qRed(line[x]);
            green += qGreen(line[x]);
            blue += qBlue(line[x]);
            alpha += qAlpha(line[x]);
        }
    }
    if (!alpha) return qRgb(0, 0, 0);
    const auto channel = [alpha](quint64 sum) { return int((255 * sum + alpha / 2) / alpha); };
    return qRgb(channel(red), channel(green), channel(blue));
}

QImage blur(const QImage& source, int radius)
{
    QGraphicsScene scene;
    auto* effect = new QGraphicsBlurEffect;
    // Qt 在半径不超过 1 时原样绘制，最小档也应有可见的平滑效果。
    effect->setBlurRadius(qMax(1.5, qreal(radius)));
    effect->setBlurHints(QGraphicsBlurEffect::QualityHint);
    scene.addPixmap(QPixmap::fromImage(source))->setGraphicsEffect(effect);

    QImage result(source.size(), QImage::Format_ARGB32_Premultiplied);
    result.fill(Qt::transparent);
    QPainter painter(&result);
    scene.render(&painter, result.rect(), source.rect());
    painter.end();

    // 大半径作用于细笔迹时，8 位预乘分量可能被舍入到零。只对有效笔迹中权重
    // 极低的像素用同一遮罩内的均色兜底，绝不回填未处理的截图像素。
    QRgb fallback = 0;
    for (int y = 0; y < result.height(); ++y) {
        auto* line = reinterpret_cast<QRgb*>(result.scanLine(y));
        for (int x = 0; x < result.width(); ++x) {
            if (qAlpha(line[x]) >= 24 || !qAlpha(source.pixel(x, y))) continue;
            if (!fallback) fallback = averageColor(source);
            line[x] = fallback;
        }
    }
    return result;
}

} // namespace

void drawImageFilter(QPainter& painter, const QImage& source, const QRect& target, Tool tool, int strength)
{
    Q_ASSERT(isFilterTool(tool) && strength > 0 && source.size() == target.size());
    if (source.isNull()) return;
    QImage filtered;
    if (tool == Tool::Mosaic) {
        const QSize cells(qMax(1, source.width() / strength), qMax(1, source.height() / strength));
        // 透明遮罩边缘的单个色块可能只覆盖几个像素。缩小和去预乘前保留 16 位权重。
        auto sample = source;
        if (source.hasAlphaChannel() && cells != source.size())
            sample.convertTo(QImage::Format_RGBA64_Premultiplied);
        filtered = sample.scaled(cells, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        if (filtered.format() == QImage::Format_RGBA64_Premultiplied)
            filtered.convertTo(QImage::Format_RGBA64);
    } else {
        filtered = blur(source, strength);
    }
    // 对预乘颜色按有效权重归一化。包括屏幕边缘，滤镜覆盖处必须完全不透明。
    if (filtered.hasAlphaChannel()) filtered.convertTo(QImage::Format_RGB32);
    painter.save();
    painter.setRenderHint(QPainter::SmoothPixmapTransform, false);
    painter.drawImage(target, filtered, filtered.rect());
    painter.restore();
}

} // namespace Capture
