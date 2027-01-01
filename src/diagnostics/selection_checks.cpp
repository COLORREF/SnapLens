#include "regression_checks.h"
#include "capture/overlay.h"
#include "capture/rendering/selection_geometry.h"
#include "settings.h"
#include "ui/theme/theme.h"

#include <QApplication>
#include <QMouseEvent>
#include <QPainter>

namespace {

const QColor background(70, 70, 70);

QRgb guideColor(const Settings& settings, bool masked)
{
    QImage sample(1, 1, QImage::Format_RGB32);
    sample.fill(background);
    QPainter p(&sample);
    if (masked) p.fillRect(sample.rect(), SnapUi::OverlayColor::mask);
    if (settings.crosshair_invert) {
        p.setCompositionMode(QPainter::CompositionMode_Difference);
        p.fillRect(sample.rect(), Qt::white);
    } else {
        QColor color(settings.crosshair_color);
        color.setAlphaF(settings.crosshair_alpha / 100.0);
        p.fillRect(sample.rect(), color);
    }
    p.end();
    return sample.pixel(0, 0);
}

void mouse(SnipOverlay& overlay, QEvent::Type type, QPointF pos)
{
    QMouseEvent event(type, pos, pos, type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton,
                      type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(&overlay, &event);
}

QImage render(SnipOverlay& overlay)
{
    QImage image(overlay.shot().pixmap.size(), QImage::Format_RGB32);
    image.setDevicePixelRatio(overlay.shot().dpr());
    overlay.render(&image);
    return image;
}

// 分别沿行、列采样。由鼠标位置和设置直接推算每个像素，不复用渲染器的几何函数。
bool checkEdge(const QImage& image, QPoint cursor, QPoint anchor, bool vertical,
               int direction, int thickness, int border, QRgb guide, QRgb maskedGuide)
{
    const int pos = vertical ? cursor.x() : cursor.y();
    const int mid = vertical ? (anchor.y() + cursor.y()) / 2 : (anchor.x() + cursor.x()) / 2;
    const auto mask = image.pixel(8, 8);
    const int first = pos - thickness / 2;
    const int end = first + thickness;
    for (int i = first - border - 2; i < end + border + 2; ++i) {
        const bool onLine = first <= i && i < end;
        const int outside = (i - pos) * direction;
        QRgb expected = onLine ? maskedGuide : mask;
        if (outside <= 0) expected = onLine ? guide : background.rgb();
        else if (outside <= border) expected = SnapUi::OverlayColor::selection.rgb();
        if (image.pixel(vertical ? QPoint(i, mid) : QPoint(mid, i)) != expected) return false;
        if (image.pixel(vertical ? QPoint(i, 8) : QPoint(8, i)) != (onLine ? maskedGuide : mask)) return false;
    }
    return true;
}

void checkDrag(const ScreenShot& shot, Settings& settings, QStringList& failures)
{
    const qreal scale = shot.dpr();
    const int thickness = settings.crosshair_thickness;
    const int border = qRound(1.5 * scale);
    const QPoint start(160, 140);
    const QPoint anchor = start * scale;
    const QRgb guide = guideColor(settings, false);
    const QRgb maskedGuide = guideColor(settings, true);
    SnipOverlay overlay(shot, {}, nullptr, &settings);
    mouse(overlay, QEvent::MouseButtonPress, start);

    // 跨象限跳转和连续单像素移动，覆盖快速反向拖动与奇偶线宽。
    for (int dx : {-1, 1}) for (int dy : {-1, 1}) {
        for (int step : {0, 1, 2, 3, 4, 5, 6, 7, 21}) {
            const QPoint pos = anchor + QPoint(dx * 96, dy * 76) * scale + QPoint(dx, dy) * step;
            mouse(overlay, QEvent::MouseMove, QPointF(pos) / scale);
            const auto frame = render(overlay);
            if (scale == 1.75 && thickness == 1 && dx == 1 && dy == 1 && step == 0)
                frame.save("regression/drag-crosshair.png");
            if (frame.pixel(pos) != guide
                || !checkEdge(frame, pos, anchor, true, dx, thickness, border, guide, maskedGuide)
                || !checkEdge(frame, pos, anchor, false, dy, thickness, border, guide, maskedGuide)) {
                failures << QString("drag guide mismatch at %1,%2 (DPR %3, width %4, inverted %5)")
                    .arg(pos.x()).arg(pos.y()).arg(scale).arg(thickness).arg(settings.crosshair_invert);
                frame.save("regression/drag-failure.png");
                return;
            }
        }
    }

    // 屏幕角落只截断越界部分，交点和屏幕内的两段仍需连续。
    const QRect screen = shot.pixmap.rect();
    for (const auto pos : {screen.topLeft(), screen.topRight(), screen.bottomLeft(), screen.bottomRight()}) {
        mouse(overlay, QEvent::MouseMove, QPointF(pos) / scale);
        const auto frame = render(overlay);
        if (frame.pixel(pos) != guide || frame.pixel(pos.x(), anchor.y()) != guide
            || frame.pixel(anchor.x(), pos.y()) != guide)
            failures << QString("clipped crosshair at screen corner (%1,%2)").arg(pos.x()).arg(pos.y());
    }

    // 松开位置与最后一次移动不同。两个端点都在选区内，外侧第一个像素才是蓝框。
    QRect selected;
    QObject::connect(&overlay, &SnipOverlay::regionSelected, &overlay,
                     [&](SnipOverlay*, QRect rect) { selected = rect; });
    mouse(overlay, QEvent::MouseButtonRelease, {40, 50});
    const QRect expected(40, 50, 121, 91);
    const QRect pixels(QPoint(40, 50) * scale, anchor);
    if (selected != expected || overlay.selectionPixels() != pixels
        || overlay.image().size() != pixels.size())
        failures << "drag preview changed the released crop";
    const auto released = render(overlay);
    if (released.pixel(pixels.topLeft()) != background.rgb()
        || released.pixel(pixels.topLeft() - QPoint(1, 1)) != SnapUi::OverlayColor::selection.rgb())
        failures << "released selection painted over a captured pixel";
}

void checkColorSwatch(const ScreenShot& shot, QStringList& failures)
{
    Settings settings(Settings::defaultsDict());
    settings.crosshair_enabled = settings.coord_label_enabled = false;
    settings.color_label_enabled = settings.color_swatch_enabled = true;
    settings.color_label_bg_alpha = 100;
    settings.color_label_text_color = "#f0f7ff";
    settings.copy_color_key.clear();
    settings.color_format_key.clear();
    settings.magnifier_wheel_zoom = true;
    settings.magnifier_size = 7;
    const auto scale = shot.dpr();
    const int width = qMax(1, qRound(scale));
    int side = 0;
    for (int zoom : {0, 6, 8, 10}) {
        settings.magnifier_enabled = zoom != 0;
        settings.magnifier_zoom = zoom;
        settings.color_label_text_alpha = zoom == 10 ? 50 : 100;
        QColor ink(settings.color_label_text_color);
        ink.setAlphaF(settings.color_label_text_alpha / 100.);
        QImage reference(1, 1, QImage::Format_RGB32);
        reference.fill(background);
        QPainter(&reference).fillRect(reference.rect(), ink);
        const QRgb border = reference.pixel(0, 0);
        SnipOverlay overlay(shot, {}, nullptr, &settings);
        mouse(overlay, QEvent::MouseButtonPress, {12, 15});
        for (int step = 0; step < 4; ++step) {
            mouse(overlay, QEvent::MouseMove, QPointF(72, 56) + QPointF(step, -step) / scale);
            const auto image = render(overlay);
            // 色块是标签中最靠左的前景色。直接在成图中找左上角，不依赖标签定位逻辑。
            QPoint origin(image.width(), 0);
            for (int y = 0; y < image.height(); ++y) {
                const auto* row = reinterpret_cast<const QRgb*>(image.constScanLine(y));
                for (int x = 0; x < origin.x(); ++x) {
                    if (row[x] == border) { origin = {x, y}; break; }
                }
            }
            if (origin.x() == image.width()) {
                failures << QString("Missing color swatch at DPR %1, zoom %2").arg(scale).arg(zoom);
                return;
            }
            if (!side)
                while (origin.y() + side < image.height() && image.pixel(origin.x(), origin.y() + side) == border) ++side;
            if (scale == 1.5 && !zoom && !step)
                image.copy(QRect(origin - QPoint(8, 5), QSize(260, side + 10))).save("regression/swatch-preview.png");
            if (side <= 2 * width || !image.rect().contains(QRect(origin, QSize(side, side)).adjusted(-1, -1, 1, 1))) {
                failures << "Invalid color swatch bounds";
                return;
            }
            for (int y = -1; y <= side; ++y) {
                for (int x = -1; x <= side; ++x) {
                    const int edge = qMin(qMin(x, y), qMin(side - x - 1, side - y - 1));
                    const auto expected = edge < 0 ? qRgb(0, 0, 0) : edge < width ? border : background.rgb();
                    if (image.pixel(origin + QPoint(x, y)) == expected) continue;
                    failures << QString("Uneven swatch at %1,%2 (DPR %3, zoom %4, step %5)")
                        .arg(x).arg(y).arg(scale).arg(zoom).arg(step);
                    return;
                }
            }
        }
    }
}

void checkGuideModes(const ScreenShot& shot, QStringList& failures)
{
    Settings settings(Settings::defaultsDict());
    settings.magnifier_enabled = settings.coord_label_enabled = settings.color_label_enabled = false;
    settings.crosshair_enabled = false;
    const QRect region(48, 64, 129, 97);
    SnipOverlay overlay(shot, {}, nullptr, &settings);
    mouse(overlay, QEvent::MouseButtonPress, region.topLeft());
    mouse(overlay, QEvent::MouseMove, region.bottomRight());
    const auto frame = render(overlay);
    const auto cursor = region.bottomRight() * shot.dpr();
    if (frame.pixel(cursor) != background.rgb()
        || frame.pixel(cursor + QPoint(1, 1)) != SnapUi::OverlayColor::selection.rgb()
        || frame.pixel(cursor.x(), 8) != frame.pixel(8, 8))
        failures << "disabled crosshair changed the preview or remained visible";

    QImage lens(100, 100, QImage::Format_RGB32);
    lens.setDevicePixelRatio(shot.dpr());
    lens.fill(background);
    QPainter p(&lens);
    Capture::drawMagnifierGuides(p, shot.dpr(), lens.rect(), QPoint(50, 50), {Qt::white, true, 2});
    p.end();
    const auto inverted = background.rgb() ^ 0x00ffffffu;
    if (lens.pixel(50, 50) != inverted || lens.pixel(49, 49) != inverted
        || lens.pixel(49, 10) != inverted || lens.pixel(10, 50) != inverted
        || lens.pixel(51, 51) != background.rgb())
        failures << "magnifier crosshair inverted a pixel twice or changed width";
}

} // namespace

void checkSelectionRendering(QStringList& failures)
{
    Settings settings(Settings::defaultsDict());
    settings.magnifier_enabled = settings.coord_label_enabled = settings.color_label_enabled = false;
    for (qreal scale : {1.0, 1.25, 1.5, 1.75, 2.0}) {
        ScreenShot shot;
        shot.geometry = QRect(-640, -280, 320, 280);
        shot.devicePixelRatio = scale;
        shot.pixmap = QPixmap(shot.geometry.size() * scale);
        shot.pixmap.setDevicePixelRatio(scale);
        shot.pixmap.fill(background);
        settings.crosshair_invert = true;
        for (int width = 1; width <= 10; ++width) {
            settings.crosshair_thickness = width;
            checkDrag(shot, settings, failures);
        }
        settings.crosshair_invert = false;
        settings.crosshair_color = "#ff8811";
        settings.crosshair_alpha = 50;
        checkDrag(shot, settings, failures);
        checkGuideModes(shot, failures);
        checkColorSwatch(shot, failures);
    }

    ScreenShot tiny;
    tiny.geometry = QRect(0, 0, 320, 280);
    tiny.pixmap = QPixmap(tiny.geometry.size());
    tiny.pixmap.fill(background);
    SnipOverlay overlay(tiny, {}, nullptr, &settings);
    overlay.restoreSelection({100, 100, 1, 1});
    if (render(overlay).pixel(100, 100) != background.rgb()
        || overlay.image().size() != QSize(1, 1))
        failures << "Single pixel selection hidden by frame";
}
