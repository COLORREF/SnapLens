#include "regression_checks.h"
#include "capture/editor.h"
#include "capture/rendering/annotations.h"
#include "capture/rendering/image_filter.h"
#include "capture/rendering/selection_renderer.h"
#include "capture/rotation_frame.h"
#include "capture/screen_capture.h"

#include <QPainter>

namespace {
using namespace Capture;

void checkBlurPixels(QStringList& failures)
{
    const auto blur = [](const QImage& source, int radius) {
        QImage output(source.size(), QImage::Format_ARGB32_Premultiplied);
        output.fill(Qt::transparent);
        QPainter p(&output);
        drawImageFilter(p, source, output.rect(), Tool::Blur, radius);
        p.end();
        return output;
    };

    QImage edge(192, 128, QImage::Format_RGB32);
    edge.fill(Qt::white);
    QPainter paint(&edge);
    paint.fillRect(0, 0, 96, 128, Qt::black);
    paint.end();
    const auto soft = blur(edge, 12);
    int transitions = 0;
    for (int x = 84; x < 108; ++x) {
        if (qRed(soft.pixel(x, 64)) < qRed(soft.pixel(x + 1, 64))) ++transitions;
    }
    if (transitions < 16 || !qRed(blur(edge, 1).pixel(95, 64))
        || qRed(blur(edge, 24).pixel(88, 64)) <= qRed(soft.pixel(88, 64)))
        failures << "Blur did not smooth an edge progressively at different radii";
    edge.fill(Qt::white);
    if (blur(edge, 48).convertToFormat(edge.format()) != edge)
        failures << "Blur darkened the screen edges";

    // 最小笔点和最长半径组合时，即使 Qt 的 8 位采样权重舍入为零，也不能露底或变黑。
    const QColor ink("#7942eb");
    for (int length : {4, 160}) {
        QImage stroke(length, 4, QImage::Format_ARGB32_Premultiplied);
        stroke.fill(Qt::transparent);
        QPainter line(&stroke);
        line.setClipRegion(QRegion(stroke.rect(), QRegion::Ellipse));
        line.fillRect(stroke.rect(), ink);
        line.end();
        const auto thin = blur(stroke, 48);
        if (thin.pixelColor(length / 2, 2) != ink)
            failures << "A small blur stroke turned transparent or lost its color";
    }
}

void checkThinMosaic(QStringList& failures)
{
    // 笔迹斜穿大色块时，一个色块里可能只有极少数有效像素。纯色画面不应出现黑点。
    const QColor ink("#7942eb");
    QImage stroke(240, 192, QImage::Format_ARGB32_Premultiplied);
    stroke.fill(Qt::transparent);
    QPainter line(&stroke);
    line.setPen(QPen(ink, 4, Qt::SolidLine, Qt::RoundCap));
    line.drawLine(2, 2, 237, 189);
    line.end();

    QImage result(stroke.size(), QImage::Format_RGB32);
    QPainter p(&result);
    drawImageFilter(p, stroke, result.rect(), Tool::Mosaic, 48);
    p.end();
    for (int y = 0; y < stroke.height(); ++y) {
        for (int x = 0; x < stroke.width(); ++x) {
            if (!qAlpha(stroke.pixel(x, y))) continue;
            const QColor pixel = result.pixelColor(x, y);
            if (qAbs(pixel.red() - ink.red()) > 2 || qAbs(pixel.green() - ink.green()) > 2
                || qAbs(pixel.blue() - ink.blue()) > 2) {
                failures << "Thin mosaic stroke changed a uniform color to " + pixel.name();
                return;
            }
        }
    }
}

QImage filterSample()
{
    QImage image(500, 300, QImage::Format_RGB32);
    image.fill(QColor("#eef5fb"));
    QPainter p(&image);
    for (int i = 0; i < 62; ++i) {
        const int height = 60 + (i * 7) % 90;
        p.fillRect(8 * i, 226 - height, 5, height, QColor(i % 3 ? "#78b5ef" : "#30ae9f"));
    }
    p.setPen(QColor("#102954"));
    QFont font;
    font.setPixelSize(38);
    font.setBold(true);
    p.setFont(font);
    p.drawText(image.rect(), Qt::AlignCenter, "SnapLens  1072  5638");
    return image;
}

void checkFilterLayers(QStringList& failures, Tool tool, qreal scale)
{
    const QString name = tool == Tool::Blur ? "blur" : "mosaic";
    const QString context = QString(" (%1, %2x)").arg(name).arg(scale);
    const auto source = filterSample();
    const auto screen = [scale](const QImage& image) {
        ScreenShot shot;
        shot.devicePixelRatio = scale;
        shot.pixmap = QPixmap::fromImage(image);
        shot.pixmap.setDevicePixelRatio(scale);
        return shot;
    };
    const auto shot = screen(source);
    const QRect crop(66, 30, 376, 240);
    Editor editor(source.size(), scale);
    editor.setCrop(crop);
    SceneCache cache;
    const auto preview = [&] {
        auto image = shot.pixmap.toImage();
        QPainter p(&image);
        drawSelection(p, shot, editor, crop, {}, {}, &cache);
        p.end();
        return image.copy(crop);
    };
    const auto output = [&] { return renderImage(editor, shot).toImage(); };

    // 旋转框与自由笔迹分别越过选区左右两边，检验两种掩码及不同的物理缩放。
    editor.press({28, 94}, tool, {});
    editor.release({242, 196}, false);
    const RotationFrame box(*editor.selected(), scale);
    const auto knob = box.rotationHandle();
    const auto center = box.rect().center();
    editor.press(knob, tool, {});
    editor.release((center + QTransform().rotate(-15).map(knob - center)).toPoint(), true);
    if (!editor.selected() || editor.selected()->style.angle != -15)
        failures << "Failed to rotate a filter box" + context;
    editor.deselect();
    Style brush;
    brush.brush = true;
    brush.brushWidth = 48;
    const auto basePixels = preview();
    const auto baseKey = cache.image().cacheKey();
    editor.press({285, 98}, tool, brush);
    for (QPoint point : {QPoint(374, 205), QPoint(475, 107)}) {
        editor.drag(point, false);
        const auto live = preview();
        if (live == basePixels || live != output() || cache.image().cacheKey() != baseKey)
            failures << "Live filter changed the cached underlay or differed from export" + context;
    }
    editor.release({475, 107}, false);
    if (!editor.hasPrivacy() || editor.marks().size() != 2 || !editor.marks().last().brush()) {
        failures << "Missing box or brush filter" + context;
        return;
    }
    const auto image = output();
    if (scale == 1.) {
        image.save("regression/filter-" + name + ".png");
        if (tool == Tool::Blur) source.copy(crop).save("regression/filter-source.png");
    }
    if (preview() != image || cache.image().isNull()) failures << "Filter preview differs from export" + context;
    const auto key = cache.image().cacheKey();
    if (preview() != image || cache.image().cacheKey() != key)
        failures << "Unchanged filter did not reuse its cached image" + context;
    editor.previewBrushWidth(12);
    if (preview() == image || cache.image().cacheKey() == key || preview() != output())
        failures << "Brush width did not refresh filter pixels" + context;
    editor.cancelPreview();
    editor.previewSize(4);
    if (preview() == image || preview() != output()) failures << "Filter strength preview was stale" + context;
    editor.cancelPreview();
    if (preview() != image) failures << "Cancelling a filter preview left stale pixels" + context;

    const auto region = editor.marks().first().fillRegion(scale) + editor.marks().last().fillRegion(scale);
    auto changed = source;
    QPainter paint(&changed);
    paint.setClipRegion(QRegion(source.rect()).subtracted(region.intersected(crop)));
    paint.fillRect(changed.rect(), Qt::magenta);
    paint.end();
    const auto alternate = renderImage(editor, screen(changed)).toImage();
    for (int y = crop.top(); y <= crop.bottom(); ++y) {
        for (int x = crop.left(); x <= crop.right(); ++x) {
            const QPoint at(x, y);
            const auto local = at - crop.topLeft();
            const auto expected = region.contains(at) ? alternate.pixel(local) : source.pixel(at);
            if (image.pixel(local) != expected) {
                failures << "Filter sampled or painted outside its mask or crop" + context;
                return;
            }
        }
    }

    // 先画滤镜再遮挡时，被遮挡的原图不能影响任何成图像素。
    const QRect hidden(123, 137, 273, 32);
    Style cover{Qt::black, 1};
    cover.filled = true;
    editor.press(hidden.topLeft(), Tool::Rectangle, cover);
    editor.release(hidden.bottomRight(), false);
    changed = source;
    paint.begin(&changed);
    paint.fillRect(hidden, Qt::red);
    paint.end();
    if (output() != renderImage(editor, screen(changed)).toImage())
        failures << "A later opaque fill leaked through a filter" + context;
    editor.undo();
    editor.deselect();
    editor.press({85, 90}, Tool::Mosaic, {Qt::black, 1});
    editor.release({409, 211}, false);
    if (scale == 1. && output() != image) failures << "Stacking filters restored unfiltered pixels" + context;
}
} // namespace

void checkSceneCache(QStringList& failures)
{
    using namespace Capture;
    checkBlurPixels(failures);
    checkThinMosaic(failures);
    for (auto tool : {Tool::Mosaic, Tool::Blur})
        for (qreal scale : {1., 1.5}) checkFilterLayers(failures, tool, scale);
    ScreenShot shot;
    shot.pixmap = QPixmap(320, 216);
    shot.pixmap.fill(Qt::white);
    {
        QPainter stripes(&shot.pixmap);
        for (int x = 0; x < shot.pixmap.width(); x += 7)
            stripes.fillRect(x, 0, 3, shot.pixmap.height(), Qt::darkBlue);
    }

    Editor editor(shot.pixmap.size(), shot.dpr());
    QRect frame(32, 24, 231, 161);
    editor.setCrop(frame);
    SceneCache cache;
    const auto paint = [&](SceneCache* target, QRect cross = {}) {
        auto image = shot.pixmap.toImage();
        image.setDevicePixelRatio(shot.dpr());
        QPainter painter(&image);
        drawSelection(painter, shot, editor, frame, cross, {}, target);
        painter.end();
        return image;
    };
    const auto refresh = [&](const char* change) {
        const auto previous = cache.image().cacheKey();
        const auto preview = paint(&cache);
        if (cache.image().isNull() || cache.image().cacheKey() == previous || preview != paint(nullptr))
            failures << QString("Mosaic preview failed to refresh after %1").arg(QString::fromLatin1(change));
        return preview;
    };

    editor.press({75, 60}, Tool::Mosaic, {Qt::black, 12});
    editor.release({220, 144}, false);
    const auto first = refresh("drawing");
    const auto key = cache.image().cacheKey();
    const QRect cross(96, 102, 1, 1);
    const auto guided = paint(&cache, cross);
    if (guided == first || guided != paint(nullptr, cross) || paint(&cache) != first || cache.image().cacheKey() != key)
        failures << "Moving a crosshair changed the cached mosaic or reused old guides";

    // 重新框选的实时范围可以不同于编辑器当前的导出范围。
    frame.translate(50, 0);
    refresh("changing the live crop");
    if (renderImage(editor, shot).toImage() != first.copy(editor.crop()))
        failures << "Export reused the live mosaic preview instead of the committed crop";
    frame = editor.crop();
    refresh("restoring the crop");

    editor.previewSize(4);
    refresh("previewing a mosaic style");
    editor.cancelPreview();
    if (refresh("cancelling a style") != first) failures << "Cancelled mosaic preview left stale pixels";
    editor.nudge({5, 0});
    refresh("moving a mark");
    editor.undo();
    if (refresh("undoing a move") != first) failures << "Undo did not restore the cached scene";

    editor.press({126, 72}, Tool::Highlight, {Qt::black, 40});
    editor.release({198, 118}, false);
    refresh("adding a highlight");
    editor.previewSize(75);
    refresh("changing only the shared opacity");
    editor.cancelPreview();
    refresh("cancelling highlight opacity");

    Watermark watermark;
    editor.setWatermark(watermark);
    refresh("adding a watermark");
    watermark.text = "Preview";
    editor.previewWatermark(watermark);
    refresh("editing only the watermark");
    editor.cancelPreview();
    refresh("cancelling watermark text");

    shot.devicePixelRatio = 1.5;
    refresh("changing the scale with the same pixmap");
    shot.pixmap.fill(Qt::darkGray);
    refresh("replacing the source pixels");
    editor.clearMarks();
    if (paint(&cache) != paint(nullptr) || !cache.image().isNull())
        failures << "Clearing the last mosaic retained a full-screen preview";
}
