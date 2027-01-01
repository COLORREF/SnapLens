#include "regression_checks.h"
#include "capture/editor.h"
#include "capture/rendering/annotations.h"
#include "capture/rendering/selection_renderer.h"
#include "capture/screen_capture.h"

#include <QPainter>

void checkSceneCache(QStringList& failures)
{
    using namespace Capture;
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
