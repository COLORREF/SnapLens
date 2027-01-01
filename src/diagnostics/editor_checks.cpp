#include "regression_checks.h"
#include "capture/editor.h"
#include "capture/edit_bar.h"
#include "capture/overlay.h"
#include "capture/rotation_frame.h"
#include "capture/snip_session.h"
#include "capture/text_frame.h"
#include "capture/toolbar.h"
#include "capture/rendering/annotations.h"
#include "capture/rendering/selection_geometry.h"
#include "settings.h"
#include "ui/theme/theme.h"

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QInputMethodEvent>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QSlider>
#include <QSpinBox>
#include <QTextEdit>
#include <QToolButton>
#include <QWheelEvent>

namespace {
using Capture::Editor;
using Capture::Tool;
using Capture::ArrowStyle;

QList<QPoint> handles(const QRect& r)
{
    return {r.topLeft(), {r.center().x(), r.top()}, r.topRight(), {r.right(), r.center().y()},
            r.bottomRight(), {r.center().x(), r.bottom()}, r.bottomLeft(), {r.left(), r.center().y()}};
}

void checkFrame(QStringList& failures)
{
    const QRect box(80, 75, 401, 281);
    for (qreal scale : {1., 1.25, 1.5, 1.75, 2.}) {
        Editor editor({600, 480}, scale);
        editor.setCrop(box);
        const int offset = qRound(2.5 * scale);
        const auto outer = box.adjusted(-offset, -offset, offset, offset);
        for (auto at : handles(outer)) {
            const bool left = at.x() == outer.left(), right = at.x() == outer.right();
            const bool top = at.y() == outer.top(), bottom = at.y() == outer.bottom();
            const auto shape = !left && !right ? Qt::SizeVerCursor : !top && !bottom ? Qt::SizeHorCursor
                : left == top ? Qt::SizeFDiagCursor : Qt::SizeBDiagCursor;
            if (editor.cursor(at, Tool::Select) != shape) failures << "Handle hover direction";
            editor.press(at, Tool::Select, {});
            editor.release(at + QPoint(9, 7), false);
            if (editor.crop() != box.adjusted(left ? 9 : 0, top ? 7 : 0, right ? 9 : 0, bottom ? 7 : 0))
                failures << "Outside grip changed the wrong edges";
            editor.undo();
        }
        for (const auto at : {QPoint(180, 74), QPoint(481, 150), QPoint(180, 356), QPoint(79, 150)}) {
            if (editor.cursor(at, Tool::Select) != Qt::SizeAllCursor) failures << "Edge hover";
            editor.press(at, Tool::Select, {});
            editor.release(at + QPoint(12, 17), false);
            if (editor.crop() != box.translated(12, 17)) failures << "Edge resized instead of moving";
            editor.undo();
        }
        editor.press(outer.topLeft(), Tool::Select, {});
        editor.release({0, 0}, false);
        if (editor.crop().topLeft() != QPoint() || editor.cursor({2, 2}, Tool::Select) != Qt::SizeFDiagCursor
            || editor.emptyCropHit({2, 2}))
            failures << "Screen edge grip not reachable";
    }
}

void checkBoxMove(QStringList& failures)
{
    const QRect crop(180, 80, 401, 301), box(100, 150, 241, 181);
    const QPoint offset(-70, 15), edge(100, 180);
    for (qreal scale : {1., 1.25, 1.5, 1.75, 2.}) {
        for (const auto tool : {Tool::Rectangle, Tool::Ellipse, Tool::Mosaic, Tool::Highlight}) {
            for (bool alternate : {false, true}) {
                if (alternate && tool == Tool::Mosaic) continue;
                Capture::Style style;
                style.filled = alternate && Capture::isAreaShape(tool);
                style.ellipse = alternate && tool == Tool::Highlight;
                style.size = Capture::sizeRange(tool).initial;
                Editor editor({640, 480}, scale);
                editor.setCrop(crop);
                auto drag = [&](QPoint a, QPoint b) {
                    editor.press(a, tool, style);
                    editor.drag((a + b) / 2, false);
                    editor.release(b, false);
                };
                auto matches = [&](QRect bounds) {
                    return editor.crop() == crop && editor.marks().size() == 1
                        && editor.marks().first().bounds(scale) == bounds;
                };
                drag(box.bottomRight(), box.topLeft());
                const QPoint corner = box.bottomRight();
                editor.press(corner, tool, style);
                editor.drag(corner + QPoint(12, 10), false);
                editor.release(corner, false);
                editor.undo();
                if (!editor.marks().isEmpty()) failures << "Reversing a resize added an empty undo step";
                drag(box.topLeft(), box.bottomRight());
                const auto knob = Capture::RotationFrame(*editor.selected(), scale).rotationHandle();
                if (editor.emptyCropHit(box.center()) || editor.emptyCropHit(box.bottomRight())
                    || editor.emptyCropHit(knob) || !editor.emptyCropHit({450, 200}) || editor.emptyCropHit({20, 20}))
                    failures << "Only empty pixels inside the selection should confirm a double click";
                const auto grip = Capture::frameGrips(crop, {0, 0, 640, 480}, scale)[7].vertical.center();
                if (editor.cursor(grip, tool) != Qt::SizeHorCursor)
                    failures << "Selected box blocked a selection grip";
                if (editor.cursor(box.center(), tool) != Qt::SizeAllCursor
                    || editor.cursor(edge, tool) != Qt::SizeAllCursor
                    || editor.cursor(box.bottomRight(), tool) != Qt::SizeFDiagCursor)
                    failures << "Box hover did not distinguish movement and resize";
                // 从内部跨过截图边框，再直接从框外的虚线边缘拖回来。
                drag(box.center(), box.center() + offset);
                if (!matches(box.translated(offset))) failures << "Dragging inside added or resized a box";
                drag(edge + offset, edge);
                if (!matches(box)) failures << "Dragging a box edge changed its size";
                if ((tool == Tool::Ellipse || style.ellipse)
                    && editor.cursor(box.topLeft() + QPoint(16, 16), tool) != Qt::CrossCursor)
                    failures << "Ellipse caught an empty corner";
                drag({420, 150}, {520, 250});
                if (editor.marks().size() != 2) failures << "New box blocked after direct move";
                editor.undo();
                editor.undo();
                if (!matches(box.translated(offset))) failures << "Direct box move undo";
                editor.redo();
                if (!matches(box)) failures << "Direct box move redo";
                editor.press(box.center(), Tool::Select, {});
                editor.release(box.center(), false);
                if (!editor.selected()) failures << "Selection tool no longer picked the moved box";
                const QPoint border(crop.left() - 1, 182);
                drag(border, border + QPoint(15, 10));
                if (editor.crop() != crop.translated(15, 10)) failures << "Selected box blocked a blue edge";
            }
        }
    }
    // 即使外框在最后绘制，选择工具仍优先命中框内可见的文字。
    Editor editor({640, 480}, 1.);
    editor.setCrop(crop);
    editor.setText({225, 210}, "备注", {}, false);
    editor.press(box.topLeft(), Tool::Rectangle, {});
    editor.release(box.bottomRight(), false);
    const auto label = editor.marks().first().start + QPoint(17, 14);
    editor.press(label, Tool::Select, {});
    editor.release(label + QPoint(20, 5), false);
    if (!editor.selected() || editor.selected()->tool != Tool::Text || editor.marks().last().bounds(1.) != box)
        failures << "Hollow box intercepted a visible label";
}

void rotateBox(Editor& editor, qreal scale, int degrees, bool snap = false)
{
    const auto* mark = editor.selected();
    if (!mark) return;
    const auto tool = mark->tool;
    const Capture::RotationFrame frame(*mark, scale);
    const auto center = frame.rect().center();
    const auto knob = frame.rotationHandle();
    const auto target = (center + QTransform().rotate(degrees).map(knob - center)).toPoint();
    editor.press(knob, tool, {});
    editor.drag((knob + target) / 2, snap);
    editor.release(target, snap);
}

void checkBoxRotation(QStringList& failures)
{
    const QRect crop(70, 45, 620, 430), box(248, 204, 184, 84);
    for (qreal scale : {1., 1.25, 1.5, 1.75, 2.}) {
        ScreenShot shot;
        shot.devicePixelRatio = scale;
        shot.pixmap = QPixmap(760, 520);
        shot.pixmap.fill(Qt::white);
        QPainter stripes(&shot.pixmap);
        for (int x = 0; x < shot.pixmap.width(); x += 2)
            stripes.fillRect(x, 0, 1, shot.pixmap.height(), QColor(120, 120, 120));
        stripes.end();
        shot.pixmap.setDevicePixelRatio(scale);
        const auto source = shot.pixmap.toImage();
        for (const auto tool : {Tool::Rectangle, Tool::Ellipse, Tool::Mosaic, Tool::Highlight}) {
            const auto context = QString(" (tool %1, %2x)").arg(int(tool)).arg(scale);
            Editor editor(shot.pixmap.size(), scale);
            editor.setCrop(crop);
            Capture::Style style{Qt::red, tool == Tool::Highlight ? 50 : tool == Tool::Mosaic ? 12 : 5};
            style.ellipse = tool == Tool::Highlight;
            editor.press(box.topLeft(), tool, style);
            editor.release(box.bottomRight(), false);
            auto frame = [&] { return Capture::RotationFrame(editor.marks().first(), scale); };
            auto output = [&] { return Capture::renderImage(editor, shot).toImage(); };
            auto preview = [&] {
                auto image = source;
                QPainter painter(&image);
                Capture::drawSelection(painter, shot, editor, editor.crop(), {}, {});
                painter.end();
                return image.copy(editor.crop());
            };
            const auto original = output();
            if (editor.cursor(frame().rotationHandle(), tool) != Qt::OpenHandCursor)
                failures << "Missing box rotation cursor" + context;
            rotateBox(editor, scale, 43, true);
            if (editor.marks().size() != 1 || editor.marks().first().style.angle != 45 || editor.crop() != crop) {
                failures << "Rotation did not snap the current box" + context;
                continue;
            }
            const auto rotated = output();
            const auto mark = editor.marks().first();
            const auto center = frame().rect().center();
            const auto edge = frame().transform().map(center + QPointF(0, -42)).toPoint();
            const auto inside = frame().transform().map(center + QPointF(72, 0)).toPoint();
            const auto outside = box.topRight() + QPoint(-20, 16);
            const auto hit = Capture::isAreaShape(tool) ? edge : inside;
            if (rotated == original || preview() != rotated || !mark.hit(hit, scale) || mark.hit(outside, scale))
                failures << "Rotated box geometry or export mismatch" + context;
            if (tool == Tool::Mosaic && (rotated.pixel(inside - crop.topLeft()) == source.pixel(inside)
                                        || rotated.pixel(outside - crop.topLeft()) != source.pixel(outside)))
                failures << "Mosaic affected the wrong side of a rotated edge" + context;
            if (tool == Tool::Highlight && (rotated.pixel(inside - crop.topLeft()) != source.pixel(inside)
                                           || rotated.pixel(outside - crop.topLeft()) == source.pixel(outside)))
                failures << "Rotated highlight did not follow the ellipse" + context;

            const auto right = frame().transform().map(center + QPointF(92, 0)).toPoint();
            const auto left = frame().transform().map(center - QPointF(92, 0));
            const auto grow = QTransform().rotate(45).map(QPoint(32, 0));
            editor.press(right, tool, style);
            editor.release(right + grow, false);
            const auto bigger = frame().rect();
            const auto fixed = frame().transform().map(QPointF(bigger.left(), bigger.center().y()));
            if (qAbs(bigger.width() - box.width() - 32) > 1 || bigger.height() != box.height()
                || QLineF(fixed, left).length() > 1.5 || editor.marks().first().style.angle != 45)
                failures << "Rotated grip did not resize along the local axis" + context;
            const QPoint delta(22, -12);
            editor.press(bigger.center().toPoint(), tool, style);
            editor.release(bigger.center().toPoint() + delta, false);
            if (editor.marks().size() != 1 || frame().rect() != bigger.translated(delta))
                failures << "Moving rotated box changed size or added a mark" + context;
            editor.undo();
            editor.undo();
            if (output() != rotated) failures << "Undoing rotated move and resize" + context;
            editor.undo();
            if (output() != original) failures << "Undoing box rotation" + context;
            editor.redo();
            if (output() != rotated) failures << "Redoing box rotation" + context;

            editor.press(hit, Tool::Select, {});
            editor.release(hit, false);
            auto changedStyle = style;
            changedStyle.size += 6;
            if (Capture::isAreaShape(tool)) changedStyle.filled = true;
            editor.setStyle(changedStyle);
            if (!editor.selected() || editor.selected()->style.angle != 45 || output() == rotated)
                failures << "Editing style reset the angle or did not apply" + context;
            editor.undo();
            if (output() != rotated) failures << "Undoing style lost rotation" + context;
            editor.press({490, 120}, tool, mark.style);
            editor.release({600, 170}, false);
            if (editor.marks().size() != 2 || editor.marks().last().style.angle != 0)
                failures << "New box inherited a previous rotation" + context;
            editor.undo();

            if (tool != Tool::Mosaic) continue;
            editor.setCrop(QRect(outside, QSize(3, 3)));
            if (editor.hasPrivacy()) failures << "An unmasked corner was marked as redacted" + context;
            // 框外紧邻马赛克的原图改变时，框内采样和导出结果必须不变。
            editor.setCrop(QRect(336, 45, 350, 430));
            const auto clipped = output();
            auto changed = source.copy();
            changed.setDevicePixelRatio(1);
            QPainter paint(&changed);
            paint.fillRect(0, 0, editor.crop().left(), changed.height(), Qt::magenta);
            paint.end();
            auto alternate = shot;
            alternate.pixmap = QPixmap::fromImage(changed);
            alternate.pixmap.setDevicePixelRatio(scale);
            if (preview() != clipped || Capture::renderImage(editor, alternate).toImage() != clipped)
                failures << "Rotated mosaic sampled outside the crop" + context;

            // 后加的实心椭圆只遮挡旋转后的轮廓，敏感像素不能泄露到相邻色块。
            editor.setCrop(crop);
            style.filled = true;
            editor.press({284, 219}, Tool::Ellipse, style);
            editor.release({395, 272}, false);
            rotateBox(editor, scale, -31);
            const auto region = editor.marks().last().fillRegion();
            const auto concealed = output();
            changed = source.copy();
            changed.setDevicePixelRatio(1);
            paint.begin(&changed);
            paint.setClipRegion(region);
            paint.fillRect(changed.rect(), Qt::cyan);
            paint.end();
            alternate.pixmap = QPixmap::fromImage(changed);
            alternate.pixmap.setDevicePixelRatio(scale);
            if (!region.contains({376, 224}) || region.contains({376, 267})
                || concealed.pixelColor(QPoint(376, 224) - crop.topLeft()) != Qt::red
                || Capture::renderImage(editor, alternate).toImage() != concealed)
                failures << "Rotated solid fill leaked through mosaic" + context;
        }
    }
}

void checkSegments(QStringList& failures)
{
    for (qreal scale : {1., 1.25, 1.5, 1.75, 2.}) {
        for (auto tool : {Tool::Arrow, Tool::Line}) {
            Editor editor({640, 480}, scale);
            // 线尾在选区外，线头在选区内，两端都应能直接调整。
            editor.setCrop({180, 40, 420, 400});
            const QPoint tail(130, 140), tip(330, 140), reversed(100, 220);
            auto expect = [&](QPoint start, QPoint end) {
                if (editor.marks().size() != 1 || editor.marks().first().start != start || editor.marks().first().end != end)
                    failures << "Segment edit changed the wrong endpoint or added a mark";
            };
            editor.press(tail, tool, {});
            editor.release(tip, false);
            const QPoint offset(0, qRound(5 * scale));
            if (editor.cursor(tip + offset, tool) != Qt::SizeHorCursor) failures << "Horizontal tip hover";
            editor.press(tip + offset, tool, {});
            editor.drag(tail + offset, false);
            editor.release(reversed + offset, false);
            expect(tail, reversed);
            if (editor.cursor(tail, Tool::Select) != Qt::SizeVerCursor || editor.cursor(reversed, tool) != Qt::SizeVerCursor)
                failures << "Vertical segment endpoint hover";
            editor.press(tail, Tool::Select, {});
            editor.drag(tail + QPoint(1, 0), false);
            if (editor.cursor(tail, Tool::Select) != Qt::SizeVerCursor) failures << "Endpoint jitter changed cursor";
            editor.release(reversed, false);
            expect(tail, reversed);
            editor.undo();
            expect(tail, tip);
            editor.redo();
            expect(tail, reversed);
            editor.press(reversed, Tool::Select, {});
            editor.release(reversed, false);
            editor.press(tail, Tool::Select, {});
            editor.release({214, 310}, true);
            if (!editor.selected() || editor.selected()->end != reversed
                || editor.selected()->start.x() - reversed.x() != editor.selected()->start.y() - reversed.y())
                failures << "Shift did not lock the tail around the fixed tip";

            editor.clearMarks();
            editor.press(tail, tool, {});
            editor.release(tail + QPoint(5, 0), false);
            editor.press(tail + QPoint(4, 0), tool, {});
            editor.release(tip - QPoint(1, 0), false);
            expect(tail, tip);
            const auto center = (tail + tip) / 2;
            const QPoint delta(20, 30);
            editor.press(center, tool, {});
            editor.drag(center + delta, false);
            if (editor.cursor(center + delta, tool) != Qt::SizeAllCursor) failures << "Segment move cursor";
            editor.release(center + delta, false);
            expect(tail + delta, tip + delta);
            editor.press(tip + delta, tool, {});
            editor.drag({40, 40}, false);
            editor.cancel();
            expect(tail + delta, tip + delta);
        }
    }
    Editor editor({640, 480}, 1.);
    editor.setCrop({40, 40, 560, 400});
    editor.press({100, 180}, Tool::Arrow, {Qt::red, 20});
    editor.release({400, 180}, false);
    if (editor.cursor({320, 215}, Tool::Arrow) != Qt::SizeAllCursor)
        failures << "Wide arrowhead outside shaft was not draggable";
}

void checkTaperedArrow(QStringList& failures)
{
    for (qreal scale : {1., 1.25, 1.5, 1.75, 2.}) {
        ScreenShot shot;
        shot.devicePixelRatio = scale;
        shot.pixmap = QPixmap(640, 340);
        shot.pixmap.fill(Qt::white);
        shot.pixmap.setDevicePixelRatio(scale);
        Editor editor(shot.pixmap.size(), scale);
        editor.setCrop(shot.pixmap.rect());
        const QPoint tail(50, 170), tip(590, 170);
        editor.press(tail, Tool::Arrow, {Qt::red, 16, ArrowStyle::Tapered});
        editor.release(tip, false);
        const auto image = Capture::renderImage(editor, shot).toImage();
        const QPoint nearTail(80, 187), front(426, 184);
        if (image.pixelColor(nearTail) != Qt::white || image.pixelColor(front) != Qt::red
            || editor.cursor(nearTail, Tool::Arrow) != Qt::CrossCursor
            || editor.cursor(front, Tool::Arrow) != Qt::SizeAllCursor)
            failures << "Tapered shaft paint or hit area";
        editor.press(tip, Tool::Arrow, {});
        editor.release({50, 72}, false);
        if (!editor.selected() || editor.selected()->start != tail || editor.selected()->style.arrow != ArrowStyle::Tapered
            || !editor.selected()->hit({50, 100}, scale) || editor.selected()->hit({85, 157}, scale))
            failures << "Rotating and shortening a tapered arrow";
        editor.undo();
        if (Capture::renderImage(editor, shot).toImage() != image)
            failures << "Undo tapered endpoint";
    }
}

void checkEditing(QStringList& failures)
{
    const QRect crop(40, 50, 301, 201);
    const QRect screen(0, 0, 500, 400);
    Editor editor(screen.size(), 1.5);
    editor.setCrop(crop);
    const auto frame = crop.adjusted(-1, -1, 1, 1);
    for (const auto& grip : handles(frame)) {
        editor.press(grip, Tool::Select, {});
        editor.release(grip + QPoint(7, 9), false);
        const auto expected = crop.adjusted(grip.x() == frame.left() ? 7 : 0, grip.y() == frame.top() ? 9 : 0,
                                            grip.x() == frame.right() ? 7 : 0, grip.y() == frame.bottom() ? 9 : 0);
        if (editor.crop() != expected) failures << "Wrong resize grip";
        editor.undo();
        if (editor.crop() != crop) failures << "Resize undo failed";
    }
    editor.nudge({1, 0});
    editor.nudge({0, 10});
    if (editor.crop() != crop.translated(1, 10) || editor.canRedo()) failures << "Physical nudge at 150%";
    editor.setCrop(crop);
    editor.press(crop.center(), Tool::Select, {});
    editor.release(crop.center() + QPoint(40, 25), false);
    if (editor.crop() != crop) failures << "Blank area moved selection";
    editor.press({105, crop.top() - 1}, Tool::Select, {});
    editor.drag({0, 0}, false);
    if (editor.crop().topLeft() != QPoint()) failures << "Move escaped screen";
    editor.cancel();
    if (editor.crop() != crop) failures << "Cancel did not restore selection";

    for (auto tool : {Tool::Rectangle, Tool::Ellipse, Tool::Arrow, Tool::Line, Tool::Pen, Tool::Marker}) {
        editor.press({80, 80}, tool, {});
        editor.drag({100, 110}, false);
        editor.release({180, 140}, true);
        if (!editor.selected() || editor.selected()->tool != tool) {
            failures << "Drawing failed";
            continue;
        }
        if (editor.selected()->box() && editor.selected()->end != QPoint(140, 140)) failures << "Shift aspect ratio";
        const auto end = editor.selected()->end;
        editor.press(end, Tool::Select, {});
        editor.release(end + QPoint(20, 20), false);
        if (!editor.selected() || editor.selected()->end != end + QPoint(20, 20)) failures << "Object handle or move";
        editor.previewSize(16);
        if (!editor.selected() || editor.selected()->width(1.5) != 24 || editor.marks().last().width(1.5) != 24)
            failures << "Shape preview did not reach the canvas";
        editor.setStyle({Qt::blue, 8});
        if (!editor.selected() || editor.selected()->style.color != Qt::blue) failures << "Object properties";
        editor.remove();
        if (!editor.marks().isEmpty()) failures << "Object removal";
        editor.clearMarks();
    }
    editor.setText(screen.bottomRight(), "abc", {Qt::red, 22}, false);
    if (!editor.selected() || !screen.contains(editor.selected()->bounds(1.5))
        || crop.intersects(editor.selected()->bounds(1.5))) failures << "Text did not fit the screen";
    const auto textAnchor = editor.marks().first().start;
    editor.previewSize(60);
    editor.previewSize(15);
    if (editor.marks().first().start != textAnchor) failures << "Shrinking a preview shifted the label permanently";
    editor.previewSize(22);
    if (editor.marks().first().start != textAnchor || editor.marks().first().style.size != 22)
        failures << "Size preview did not restore the original label";
    editor.setText({}, "line 1\nline 2", {}, true);
    if (editor.marks().size() != 1 || !editor.marks().first().text.contains('\n')) failures << "Text replacement";
    for (int n = 1; n <= 3; ++n) {
        const QPoint point(80 + n * 50, 310);
        editor.press(point, Tool::Number, {});
        editor.release(point, false);
        if (!editor.selected() || editor.selected()->number != n || editor.selected()->start != point)
            failures << "Number sequence or placement outside the crop";
    }
    editor.clearMarks();
    editor.undo();
    if (editor.marks().size() != 4) failures << "Clear undo";
    editor.redo();
    if (!editor.marks().isEmpty()) failures << "Clear redo";
}

QPoint textAngleTarget(const Capture::TextFrame& frame, int degrees)
{
    const auto center = frame.rect().center();
    return (center + QTransform().rotate(degrees).map(frame.rotationHandle() - center)).toPoint();
}

void checkTextFrame(QStringList& failures)
{
    const QRect crop(80, 60, 1080, 760);
    const QString label = "请核对本周进度\nABCDEFGHIJKL";
    for (qreal scale : {1., 1.25, 1.5, 1.75, 2.}) {
        ScreenShot shot;
        shot.pixmap = QPixmap(1280, 900);
        shot.pixmap.fill(Qt::white);
        shot.devicePixelRatio = scale;
        shot.pixmap.setDevicePixelRatio(scale);
        Editor editor(shot.pixmap.size(), scale);
        editor.setCrop(crop);
        const Capture::Style style{Qt::blue, 18};
        editor.beginText({370, 245}, style, false);
        editor.updateText("请核对本周进度");
        if (!editor.editingText() || !editor.selected()) { failures << "No active text frame"; return; }
        auto frame = [&] { return Capture::TextFrame(editor.marks().first(), scale); };
        auto output = [&] { return Capture::renderImage(editor, shot).toImage(); };
        auto drag = [&](QPoint a, QPoint b) {
            editor.press(a, Tool::Text, style);
            editor.drag((a + b) / 2, false);
            editor.release(b, false);
        };
        auto right = [&] {
            const auto box = frame().rect();
            return frame().transform().map(QPointF(box.right(), box.center().y())).toPoint();
        };
        const auto oneLine = frame().rect();
        editor.updateText(label);
        const auto original = frame().rect();
        if (original.height() <= oneLine.height() || original.width() != oneLine.width())
            failures << "An explicit line break should grow the frame vertically";
        // 同时覆盖中文折行和没有断词空格的长英文，宽度恢复后不能留下自动插入的换行。
        const int shrink = qRound(original.width() - 80 * scale);
        drag(right(), right() - QPoint(shrink, 0));
        const auto narrow = frame().rect();
        if (narrow.height() <= original.height() || narrow.width() >= original.width()
            || editor.marks().first().style.size != style.size)
            failures << QString("Narrow text frame did not reflow at %1x").arg(scale);
        drag(right(), right() + QPoint(shrink, 0));
        if (frame().rect() != original || editor.marks().first().text != label)
            failures << "Widening a text frame did not restore its original paragraphs";
        const QPoint bottom = QPointF(original.center().x(), original.bottom()).toPoint();
        // 拉宽后行数减少，角手柄仍应保留介于新旧内容高度之间的手动高度。
        drag(right(), right() - QPoint(shrink, 0));
        const int targetHeight = qRound((narrow.height() + original.height()) / 2);
        drag(narrow.bottomRight().toPoint(), original.topRight().toPoint() + QPoint(0, targetHeight));
        if (frame().rect().height() != targetHeight || frame().rect().width() != original.width())
            failures << "Corner resizing used the previous wrap height";
        drag(QPoint(bottom.x(), qRound(original.top()) + targetHeight), bottom);
        const QPoint extra(0, qRound(32 * scale));
        drag(bottom, bottom + extra);
        if (frame().rect().height() != original.height() + extra.y() || editor.marks().first().style.size != style.size)
            failures << "Vertical text handle changed the font instead of the frame";
        drag(bottom + extra, bottom);

        const auto handle = frame().rotationHandle();
        if (editor.cursor(handle, Tool::Text) != Qt::OpenHandCursor) failures << "Text rotation hover";
        drag(handle, textAngleTarget(frame(), 45));
        const auto rotated = editor.marks().first();
        if (qAbs(rotated.style.angle - 45) > 1 || !rotated.hit(original.center().toPoint(), scale)
            || rotated.hit(rotated.bounds(scale).topLeft(), scale) || frame().rect() != original)
            failures << QString("Incorrect rotated text geometry at %1x").arg(scale);
        const auto start = frame().documentTransform().map(QPointF());
        editor.updateText(label + "\n复核通过");
        if (QLineF(start, frame().documentTransform().map(QPointF())).length() > 1.)
            failures << "Adding a line shifted the first line of rotated text";
        editor.updateText(label);
        const auto grow = QTransform().rotate(rotated.style.angle).map(QPointF(48 * scale, 0)).toPoint();
        drag(right(), right() + grow);
        if (qAbs(frame().rect().width() - original.width() - 48 * scale) > 1
            || editor.marks().first().style.size != style.size || editor.marks().first().style.angle != rotated.style.angle)
            failures << "Resizing rotated text changed its font, angle or local width";
        const auto draft = output();
        editor.finishText(true);
        if (editor.editingText() || editor.marks().size() != 1 || draft != output())
            failures << "Finishing text changed the live layout";
        auto preview = shot.pixmap.toImage();
        QPainter painter(&preview);
        Capture::drawSelection(painter, shot, editor, crop, {}, {});
        painter.end();
        if (preview.copy(crop) != draft || draft == shot.pixmap.toImage().copy(crop))
            failures << QString("Rotated text preview and export differ at %1x").arg(scale);
        editor.undo();
        if (!editor.marks().isEmpty()) failures << "Editing the text frame required multiple undos";
        editor.redo();
        if (output() != draft) failures << "Redo lost text frame geometry";
        const auto center = frame().rect().center().toPoint();
        editor.press(center, Tool::Select, {});
        editor.release(center, false);
        const auto knob = frame().rotationHandle();
        const auto to = textAngleTarget(frame(), 76 - editor.marks().first().style.angle);
        editor.press(knob, Tool::Select, {});
        editor.release(to, true);
        if (!editor.selected() || editor.selected()->style.angle != 75)
            failures << "Shift rotation did not snap committed text to 15 degrees";
        editor.undo();
        if (output() != draft) failures << "Undo did not restore committed text rotation";
    }
}

void checkDrawingLimits(QStringList& failures)
{
    const QRect crop(74, 65, 391, 290);
    for (qreal scale : {1., 1.25, 1.5, 1.75, 2.}) {
        ScreenShot shot;
        shot.devicePixelRatio = scale;
        shot.pixmap = QPixmap(560, 430);
        shot.pixmap.setDevicePixelRatio(scale);
        shot.pixmap.fill(QColor("#303030"));
        Editor editor(shot.pixmap.size(), scale);
        editor.setCrop(crop);
        auto preview = [&] {
            QImage view(shot.pixmap.size(), QImage::Format_RGB32);
            view.setDevicePixelRatio(scale);
            QPainter painter(&view);
            Capture::drawSelection(painter, shot, editor, editor.crop(), {}, {});
            painter.end();
            return view;
        };
        const auto before = preview();
        editor.press({crop.left(), 110}, Tool::Marker, {Qt::yellow, 32});
        editor.release({crop.left(), 305}, false);
        editor.press({195, crop.top()}, Tool::Pen, {Qt::red, 8});
        editor.release({383, crop.top()}, false);
        editor.press({crop.right(), 210}, Tool::Rectangle, {Qt::cyan, 8});
        editor.release({290, crop.bottom()}, false);
        const auto after = preview();
        const auto output = Capture::renderImage(editor, shot).toImage();
        if (output.size() != crop.size() || output.pixel(0, 90) == qRgb(48, 48, 48)
            || output.pixel(170, 0) != qRgb(255, 0, 0)
            || output.pixel(crop.width() - 1, crop.height() - 1) != qRgb(0, 255, 255))
            failures << "Cannot paint the first or last pixel";
        if (after.copy(crop) != output || after.pixel(212, crop.top() - 1) != SnapUi::OverlayColor::selection.rgb()
            || after.pixel(crop.left() - 8, 180) == before.pixel(crop.left() - 8, 180))
            failures << QString("Crossing stroke preview or selection border at %1x").arg(scale);
        editor.setCrop(shot.pixmap.rect());
        const auto expanded = preview();
        if (expanded.pixelColor(212, crop.top() - 1) != Qt::red
            || expanded.pixel(crop.left() - 1, 180) == qRgb(48, 48, 48)
            || expanded.pixelColor(crop.right() + 1, 260) != Qt::cyan
            || expanded.copy(crop) != output)
            failures << "Expanding the crop lost or shifted a stroke";
        editor.clearMarks();
        editor.setCrop(crop);
        const QPoint nearEdge(crop.left() - Capture::selectionBorder(scale) - 1, 140);
        editor.press(nearEdge, Tool::Pen, {Qt::red, 3});
        editor.release({200, 140}, false);
        if (editor.crop() != crop || !editor.selected() || editor.selected()->start != nearEdge)
            failures << "Drawing just outside the border moved the frame";
        editor.clearMarks();
        editor.press({210, 120}, Tool::Pen, {Qt::red, 8});
        editor.drag({40, 120}, false);
        editor.drag({5, 120}, false);
        editor.drag({5, 300}, false);
        editor.drag({40, 300}, false);
        editor.release({210, 300}, false);
        const auto stroke = preview();
        if (stroke.pixel(crop.left(), 210) != before.pixel(crop.left(), 210)
            || stroke.pixel(5, 210) == before.pixel(5, 210)
            || stroke.pixel(crop.left(), 120) != qRgb(255, 0, 0))
            failures << "Outside mouse movement left a line on the edge";
        editor.clearMarks();
        editor.press({240, 125}, Tool::Marker, {Qt::yellow, 8});
        editor.release({240, 250}, false);
        editor.nudge({-190, 0});
        editor.setStyle({Qt::yellow, 32});
        if (preview().pixel(38, 185) == before.pixel(38, 185)
            || editor.cursor({50, 185}, Tool::Select) != Qt::SizeAllCursor)
            failures << "Widening a moved stroke lost its outside ink or hit area";
    }
}

void checkLayerPreview(QStringList& failures)
{
    for (qreal scale : {1., 1.25, 1.5, 1.75, 2.}) {
        ScreenShot shot;
        shot.devicePixelRatio = scale;
        shot.pixmap = QPixmap(640, 360);
        shot.pixmap.fill(Qt::white);
        const QRect partial(251, 40, 300, 258);
        // 框外蓝色区域紧贴马赛克的裁剪边界，框内白色应保持不变。
        QPainter source(&shot.pixmap);
        source.fillRect(115, 160, partial.left() - 115, 60, Qt::blue);
        source.fillRect(150, 160, 1, 60, Qt::white);
        source.end();
        shot.pixmap.setDevicePixelRatio(scale);
        Editor editor(shot.pixmap.size(), scale);
        editor.setCrop(partial);
        auto add = [&](Tool tool, QPoint start, QPoint end) {
            editor.press(start, tool, {QColor("#ed3f50"), tool == Tool::Marker || tool == Tool::Mosaic ? 22 : 5});
            editor.release(end, false);
        };
        add(Tool::Pen, {120, 92}, {390, 92});
        add(Tool::Marker, {120, 132}, {390, 132});
        add(Tool::Mosaic, {120, 160}, {390, 219});
        Capture::Style fill;
        fill.filled = true;
        editor.press({120, 232}, Tool::Rectangle, fill);
        editor.release({390, 267}, false);
        if (!editor.hasPrivacy() || editor.crop() != partial) failures << "Crossing marks changed the crop";
        editor.setCrop({50, 40, 412, 258});
        auto preview = [&] {
            QImage image(shot.pixmap.size(), QImage::Format_RGB32);
            image.setDevicePixelRatio(scale);
            QPainter p(&image);
            Capture::drawSelection(p, shot, editor, editor.crop(), {}, {});
            p.end();
            return image;
        };
        const auto full = preview();
        auto dimmed = full.copy();
        dimmed.setDevicePixelRatio(1);
        QPainter mask(&dimmed);
        mask.fillRect(dimmed.rect(), SnapUi::OverlayColor::mask);
        mask.end();
        editor.setCrop(partial);
        const auto frame = preview();
        for (int y : {92, 132, 189, 248}) {
            if (frame.pixel(150, y) != dimmed.pixel(150, y) || frame.pixel(340, y) != full.pixel(340, y)
                || frame.pixel(partial.left() - 1, y) != SnapUi::OverlayColor::selection.rgb())
                failures << QString("Wrong annotation layer at %1x, row %2").arg(scale).arg(y);
        }
        const auto image = Capture::renderImage(editor, shot).toImage();
        if (image.size() != partial.size() || image.pixel(0, 189 - partial.top()) != qRgb(255, 255, 255))
            failures << "Mosaic sampled the area outside the crop";
        editor.setCrop({470, 40, 125, 258});
        if (editor.hasPrivacy() || preview().pixel(340, 92) != dimmed.pixel(340, 92)
            || Capture::renderImage(editor, shot).toImage() != shot.pixmap.copy(editor.crop()).toImage())
            failures << "Fully excluded annotations disappeared or were exported";
        editor.undo();
        editor.undo();
        if (preview() != full) failures << "Restoring crop changed annotations";
    }
}

void checkWatermarks(QStringList& failures)
{
    const QRect crop(31, 23, 527, 261), moved = crop.translated(91, 13);
    for (qreal scale : {1., 1.25, 1.5, 1.75, 2.}) {
        ScreenShot shot;
        shot.devicePixelRatio = scale;
        shot.pixmap = QPixmap(701, 330);
        shot.pixmap.setDevicePixelRatio(scale);
        shot.pixmap.fill(Qt::white);
        Editor editor(shot.pixmap.size(), scale);
        editor.setCrop(crop);
        auto output = [&] { return Capture::renderImage(editor, shot).toImage(); };
        auto preview = [&](QRect frame) {
            auto view = shot.pixmap.toImage();
            QPainter painter(&view);
            Capture::drawSelection(painter, shot, editor, frame, {}, {});
            painter.end();
            return view;
        };
        const auto original = output();
        const auto unmarked = preview(crop);
        Capture::Watermark value;
        value.text = "内测 A";
        value.color = QColor("#1758a2");
        value.spacing = 35;
        editor.previewWatermark(value);
        const auto marked = output();
        const auto view = preview(crop);
        if (marked == original || view.copy(crop) != marked || editor.canUndo()
            || editor.hasPrivacy() || !editor.marks().isEmpty())
            failures << QString("Watermark preview or export at %1").arg(scale);
        auto outside = view;
        {
            QPainter p(&outside);
            p.scale(1. / scale, 1. / scale);
            p.fillRect(crop, Qt::white);
        }
        if (outside != unmarked) failures << "Watermark crossed the selection border";
        editor.setWatermark(value);
        value.opacity = 0;
        editor.previewWatermark(value);
        if (output() != original) failures << "Transparent watermark changed pixels";
        value.text = "  ";
        editor.setWatermark(value);
        if (output() != marked) failures << "Blank watermark deleted the original";
        if (editor.watermark()) editor.setWatermark(*editor.watermark());
        editor.undo();
        if (editor.watermark() || editor.canUndo()) failures << "Watermark preview added undo steps";
        editor.redo();
        const auto dragging = preview(moved).copy(moved);
        editor.setCrop(moved);
        if (output() != dragging || output() != marked) failures << "Watermark did not follow the selection";
        editor.undo();
        Capture::Style fill;
        fill.color = Qt::black;
        fill.filled = true;
        editor.press({143, 88}, Tool::Rectangle, fill);
        editor.release({301, 205}, false);
        const auto mask = QRect(150, 95, 143, 100).translated(-crop.topLeft());
        const auto covered = output().copy(mask);
        editor.removeWatermark();
        if (!editor.hasPrivacy() || !editor.selected() || output().copy(mask) != covered)
            failures << "Watermark interfered with redaction";
        editor.undo();
        editor.clearMarks();
        if (editor.watermark() || !editor.marks().isEmpty() || output() != original)
            failures << "Clear left a watermark or annotation";
        editor.undo();
        if (!editor.watermark() || !editor.hasPrivacy()) failures << "Undo lost watermarked scene";

        // 在填充之前和之后添加水印，只有后者能在黑色区块上显现。
        editor.removeWatermark();
        value.text = "X";
        value.opacity = 50;
        value.spacing = 2;
        value.angle = 0;
        editor.previewWatermark(value);
        const auto above = output();
        editor.setWatermark(value);
        if (above.copy(mask) == covered || output() != above || preview(crop).copy(crop) != above)
            failures << "New watermark did not appear above the fill";
        editor.deselect();
        editor.press({330, 88}, Tool::Rectangle, fill);
        editor.release({485, 205}, false);
        const auto later = QRect(340, 95, 143, 100).translated(-crop.topLeft());
        value.opacity = 100;
        editor.setWatermark(value);
        if (output().copy(later) != covered) failures << "Editing moved the watermark above a later fill";
        editor.deselect();
        editor.press({210, 150}, Tool::Select, {});
        editor.release({210, 150}, false);
        editor.remove();
        if (editor.layers().at(0).kind != Capture::LayerKind::Watermark || output().copy(later) != covered)
            failures << "Removing an earlier mark moved the watermark";
        editor.undo();
        if (editor.layers().at(1).kind != Capture::LayerKind::Watermark || output().copy(mask) == covered)
            failures << "Undo lost the watermark position";
    }
}

void checkHighlights(QStringList& failures)
{
    const QRect crop(20, 20, 340, 200), rect(60, 60, 121, 111), ellipse(140, 60, 121, 111);
    for (qreal scale : {1., 1.25, 1.5, 1.75, 2.}) {
        ScreenShot shot;
        shot.devicePixelRatio = scale;
        shot.pixmap = QPixmap(520, 240);
        shot.pixmap.setDevicePixelRatio(scale);
        shot.pixmap.fill(Qt::white);
        Editor editor(shot.pixmap.size(), scale);
        editor.setCrop(crop);
        auto output = [&] { return Capture::renderImage(editor, shot).toImage(); };
        const auto original = output();
        Capture::Style style;
        style.size = Capture::sizeRange(Tool::Highlight).initial;
        editor.press(rect.topLeft(), Tool::Highlight, style);
        editor.release(rect.bottomRight(), false);
        style.ellipse = true;
        editor.press(ellipse.bottomRight(), Tool::Highlight, style);
        editor.release(ellipse.topLeft(), false);
        const auto image = output();
        const auto shade = image.pixelColor(0, 0);
        if (editor.highlightOpacity() != 50 || editor.hasPrivacy() || qAbs(shade.red() - 127) > 1
            || image.pixelColor(rect.topLeft() - crop.topLeft()) != Qt::white
            || image.pixelColor(rect.intersected(ellipse).center() - crop.topLeft()) != Qt::white
            || image.pixelColor(ellipse.center() - crop.topLeft()) != Qt::white
            || image.pixelColor(ellipse.topRight() - crop.topLeft()) != shade
            || !editor.selected() || editor.selected()->hit(ellipse.topRight(), scale))
            failures << "Highlight union, ellipse hit area or mask opacity";
        auto preview = [&](QRect frame) {
            auto view = shot.pixmap.toImage();
            QPainter painter(&view);
            Capture::drawSelection(painter, shot, editor, frame, {}, {});
            painter.end();
            return view;
        };
        const auto full = preview(crop);
        if (full.copy(crop) != image) failures << "Highlight preview differs from export";

        editor.previewSize(0);
        if (output() != original) failures << "Zero opacity left a highlight mask";
        editor.previewSize(100);
        const auto opaque = output();
        style.size = 100;
        editor.setStyle(style);
        if (opaque.pixelColor(0, 0) != Qt::black || opaque != output() || editor.marks().size() != 2
            || editor.highlightOpacity() != 100 || editor.layers().highlightMask(crop).opacity != 100)
            failures << "Highlight opacity not committed to both regions";
        editor.undo();
        if (output() != image) failures << "Highlight opacity undo";
        editor.press(ellipse.center(), Tool::Select, {});
        editor.release(ellipse.center() + QPoint(70, 0), false);
        if (output().pixelColor(ellipse.center() - crop.topLeft()) != shade) failures << "Move highlight";
        editor.undo();
        // 拖动左侧手柄穿过椭圆。矩形已完全在框外，交叠处与单个亮区应同样清晰。
        const QPoint grip(crop.left() - 2, crop.center().y());
        editor.press(grip, Tool::Select, {});
        editor.drag(grip + QPoint(190, 0), false);
        const auto partial = editor.crop();
        const auto split = preview(partial);
        const auto dim = split.pixelColor(rect.center());
        const auto background = full.pixelColor(490, 100);
        if (partial.left() != 210 || split.copy(partial) != output()
            || dim.red() <= background.red() || dim.red() >= 255
            || split.pixelColor(rect.intersected(ellipse).center()) != dim
            || split.pixelColor(ellipse.center()) != dim || split.pixelColor(200, 50) != background
            || split.pixelColor(230, 110) != Qt::white
            || split.pixelColor(partial.left() - 1, 110) != SnapUi::OverlayColor::selection)
            failures << QString("Clipped or double-shaded highlight while resizing at %1x").arg(scale);
        editor.cancel();
        // 重新框选时预览用的是正在拖出的框，此时编辑器仍持有上一个选区。
        const QRect next(110, 20, 230, 200);
        const auto redraw = preview(next);
        if (redraw.pixelColor(80, 100) != dim || redraw.pixelColor(130, 100) != Qt::white)
            failures << "Highlight ignored live selection bounds";
        editor.setCrop({380, 20, 120, 200});
        const auto outside = preview(editor.crop());
        if (outside.pixelColor(ellipse.center()) != dim || outside.pixelColor(ellipse.topRight()) != background
            || outside.pixelColor(rect.center()) != dim || outside.copy(editor.crop()) != output()
            || output() != shot.pixmap.copy(editor.crop()).toImage())
            failures << "Fully excluded highlights vanished or affected export";
        editor.previewSize(0, Tool::Highlight);
        if (preview(editor.crop()).pixelColor(rect.center()) != background)
            failures << "Zero opacity left a highlight outside the crop";
        editor.previewSize(100, Tool::Highlight);
        const auto strong = preview(editor.crop()).pixelColor(rect.center());
        if (strong.red() <= dim.red() || strong.red() >= 255)
            failures << "Outside highlight lost contrast or full-strength dimming";
        editor.undo();
        if (output() != image || preview(crop) != full) failures << "Restoring crop lost highlight regions";
        editor.setCrop({ellipse.right() + 1, 20, 120, 200});
        if (output() != shot.pixmap.copy(editor.crop()).toImage()) failures << "Adjacent highlight dimmed crop";
        editor.undo();

        Capture::Style fill{Qt::red, 1};
        fill.filled = true;
        editor.press({110, 96}, Tool::Rectangle, fill);
        editor.release({320, 132}, false);
        editor.press({92, 80}, Tool::Mosaic, {Qt::black, 4});
        editor.release({340, 154}, false);
        const auto covered = output();
        if (!editor.hasPrivacy() || covered.pixelColor(rect.center() - crop.topLeft()) != Qt::red
            || covered.pixelColor(QPoint(300, 116) - crop.topLeft()) != Qt::red)
            failures << "Highlight interfered with redaction layers";
        editor.press({390, 60}, Tool::Highlight, {});
        editor.release({480, 145}, false);
        if (output() != covered) failures << "Outside highlight changed the stacking order in the crop";
        editor.press({40, 35}, Tool::Highlight, {});
        editor.release({70, 53}, false);
        const auto shaded = output();
        if (shaded.pixelColor(rect.center() - crop.topLeft()) != Qt::red
            || shaded.pixelColor(QPoint(300, 116) - crop.topLeft()).red() != shade.red()
            || shaded != preview(crop).copy(crop))
            failures << "The latest visible highlight should shade earlier marks only once";
    }
}

void checkMosaicSizes(QStringList& failures)
{
    ScreenShot shot;
    shot.pixmap = QPixmap(120, 96);
    shot.pixmap.fill(Qt::white);
    {
        QPainter p(&shot.pixmap);
        for (int x = 0; x < shot.pixmap.width(); x += 2)
            p.fillRect(x, 0, 1, shot.pixmap.height(), Qt::black);
    }
    const QRect box(12, 12, 96, 72);
    const auto source = shot.pixmap.copy(box).toImage();
    for (qreal scale : {1., 1.25, 1.5, 1.75, 2.}) {
        shot.devicePixelRatio = scale;
        shot.pixmap.setDevicePixelRatio(scale);
        Editor editor(shot.pixmap.size(), scale);
        editor.setCrop(shot.pixmap.rect());
        editor.press(box.topLeft(), Tool::Mosaic, {});
        editor.release(box.bottomRight(), false);
        for (int size = 1; size <= 48; ++size) {
            editor.previewSize(size);
            const auto preview = Capture::renderImage(editor, shot).toImage();
            const int step = qRound(size * scale);
            const QSize cells(qMax(1, box.width() / step), qMax(1, box.height() / step));
            const auto blocks = source.scaled(cells, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
            // 逐列核对黑白条纹上每个色块的中心，所有档位使用相同的采样规则。
            for (int col = 0; col < cells.width(); ++col) {
                const int x = box.x() + (2 * col + 1) * box.width() / (2 * cells.width());
                if (preview.pixel(x, box.y()) != blocks.pixel(col, 0)) {
                    failures << QString("Mosaic sampling mismatch at size %1, scale %2").arg(size).arg(scale);
                    break;
                }
            }
            if (preview.pixel(10, 20) != qRgb(0, 0, 0)) failures << "Mosaic exceeded its bounds";
            editor.setStyle({Qt::black, size});
            if (Capture::renderImage(editor, shot).toImage() != preview) failures << "Mosaic changed on release";
        }
        if (scale == 1.) {
            const auto coarse = Capture::renderImage(editor, shot).toImage();
            editor.deselect();
            editor.press(box.topLeft(), Tool::Mosaic, {Qt::black, 1});
            editor.release(box.bottomRight(), false);
            if (editor.marks().size() != 2 || Capture::renderImage(editor, shot).toImage() != coarse)
                failures << "Second mosaic restored raw pixels through the first";
        }
    }
}

void checkRedaction(QStringList& failures)
{
    for (qreal scale : {1., 1.25, 1.5, 1.75, 2.}) {
        ScreenShot shot;
        shot.screen = QGuiApplication::primaryScreen();
        shot.pixmap = QPixmap(630, 430);
        shot.pixmap.fill(Qt::white);
        shot.devicePixelRatio = scale;
        shot.pixmap.setDevicePixelRatio(scale);
        Editor editor(shot.pixmap.size(), scale);
        const QRect crop(67, 41, 380, 280);
        const QRect mask(170, 165, 67, 49);
        editor.setCrop(crop);
        Capture::Style fill{QColor(0, 0, 0, 5), 1};
        fill.filled = true;
        editor.press(mask.topLeft(), Tool::Rectangle, fill);
        editor.release(mask.bottomRight(), false);
        editor.press({141, 132}, Tool::Mosaic, {Qt::black, 8});
        editor.release({302, 228}, false);
        editor.press({110, 90}, Tool::Line, {Qt::red, 8});
        editor.release({380, 90}, false);
        editor.deselect();
        editor.nudge({1, 0});
        const auto image = Capture::renderImage(editor, shot).toImage();
        if (!editor.hasPrivacy() || image.size() != crop.size() || image.devicePixelRatio() != scale
            || image.pixelColor(mask.center() - editor.crop().topLeft()) != Qt::black
            || image.pixelColor(mask.topLeft() - editor.crop().topLeft()) == Qt::black
            || image.pixelColor(QPoint(240, 90) - editor.crop().topLeft()) != Qt::red)
            failures << "Incorrect mask or annotation layers";
        auto secret = shot.pixmap.toImage();
        secret.setDevicePixelRatio(1);
        QPainter paint(&secret);
        paint.fillRect(mask, Qt::magenta);
        paint.end();
        shot.pixmap = QPixmap::fromImage(secret);
        shot.pixmap.setDevicePixelRatio(scale);
        if (Capture::renderImage(editor, shot).toImage() != image)
            failures << "Covered pixels leaked through mosaic";

        editor.clearMarks();
        editor.press({141, 132}, Tool::Mosaic, {Qt::black, 8});
        editor.release({302, 228}, false);
        editor.press(mask.topLeft(), Tool::Rectangle, fill);
        editor.release(mask.bottomRight(), false);
        const auto topFill = Capture::renderImage(editor, shot).toImage();
        if (topFill.pixelColor(mask.topLeft() - editor.crop().topLeft()) != Qt::black
            || topFill.pixelColor(mask.bottomRight() - editor.crop().topLeft()) != Qt::black)
            failures << "A later fill did not cover the mosaic up to its edges";
        auto clean = shot;
        clean.pixmap.fill(Qt::white);
        if (Capture::renderImage(editor, clean).toImage() != topFill)
            failures << "An earlier mosaic exposed pixels under a later fill";
        const auto outside = mask.topLeft() - editor.crop().topLeft() - QPoint(1, 0);
        if (topFill.pixelColor(outside) != Qt::white)
            failures << QString("A later fill tinted earlier mosaic blocks at %1x").arg(scale);
        auto red = fill;
        red.color = Qt::red;
        editor.setStyle(red);
        const auto recolored = Capture::renderImage(editor, shot).toImage();
        auto expected = topFill;
        expected.setDevicePixelRatio(1);
        QPainter change(&expected);
        change.fillRect(mask.translated(-editor.crop().topLeft()), Qt::red);
        change.end();
        expected.setDevicePixelRatio(scale);
        if (expected != recolored)
            failures << "Changing the color of a later fill changed pixels outside its edges";

        editor.clearMarks();
        editor.press(mask.bottomRight(), Tool::Ellipse, fill);
        editor.release(mask.topLeft(), false);
        const auto solid = Capture::renderImage(editor, shot).toImage();
        const auto center = mask.center() - editor.crop().topLeft();
        const auto corner = mask.topLeft() - editor.crop().topLeft();
        if (solid.pixelColor(center) != Qt::black || solid.pixelColor(corner) != Qt::magenta
            || !editor.hasPrivacy() || editor.marks().isEmpty() || editor.marks().first().hit(mask.topLeft(), scale)
            || !editor.marks().first().hit(mask.center(), scale))
            failures << "Ellipse fill must be opaque and leave corners intact";
        editor.setCrop(QRect(mask.topLeft(), QSize(3, 3)));
        if (editor.hasPrivacy()) failures << "Ellipse corner incorrectly marked as covered";
        editor.undo();
        editor.press({141, 132}, Tool::Mosaic, {});
        editor.release({302, 228}, false);
        const auto covered = Capture::renderImage(editor, shot).toImage();
        auto alternate = shot.pixmap.toImage();
        alternate.setDevicePixelRatio(1);
        for (int y = mask.top(); y <= mask.bottom(); ++y)
            for (int x = mask.left(); x <= mask.right(); ++x)
                if (solid.pixelColor(QPoint(x, y) - editor.crop().topLeft()) == Qt::black)
                    alternate.setPixelColor(x, y, Qt::green);
        shot.pixmap = QPixmap::fromImage(alternate);
        shot.pixmap.setDevicePixelRatio(scale);
        if (Capture::renderImage(editor, shot).toImage() != covered)
            failures << "Ellipse pixels leaked through mosaic";
        editor.deselect();
        editor.press(mask.center(), Tool::Select, {});
        if (!editor.selected() || editor.selected()->tool != Tool::Mosaic)
            failures << "A later mosaic should be selected above a filled ellipse";
        editor.release(mask.center(), false);
        const CaptureArea area{shot.screen, shot.pixmap.size(), scale, editor.crop()};
        if (!area.matches(shot)) failures << "Same screen cannot repeat";
        shot.devicePixelRatio += .25;
        if (area.matches(shot)) failures << "Reused area after DPI change";
    }
}

ScreenShot sample(int height = 650)
{
    ScreenShot shot;
    shot.geometry = QRect(0, 0, 960, height);
    shot.pixmap = QPixmap(shot.geometry.size());
    shot.pixmap.fill(QColor("#e4edf8"));
    QPainter p(&shot.pixmap);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    p.setBrush(Qt::white);
    p.drawRoundedRect(QRect(130, 78, 700, 296), 16, 16);
    auto label = [&](int x, int y, int size, const QString& text, const QColor& color) {
        QFont font("Microsoft YaHei UI");
        font.setPixelSize(size);
        font.setBold(size > 21);
        p.setFont(font);
        p.setPen(color);
        p.drawText(x, y, text);
    };
    const QColor ink("#162b46"), muted("#60738b");
    label(172, 130, 24, "项目周报", ink);
    label(640, 128, 16, "产品研发组   /   12 月", muted);
    p.fillRect(QRect(172, 154, 616, 1), QColor("#e2e8f0"));
    label(176, 201, 16, "已完成任务", muted);
    label(176, 253, 34, "48 / 52", ink);
    label(410, 201, 16, "通过率", muted);
    label(410, 253, 34, "92.3%", QColor("#087b64"));
    label(643, 201, 16, "待复核", muted);
    label(643, 253, 34, "04", ink);
    label(175, 331, 16, "联系人      team@example.com", muted);
    return shot;
}

void saveRotatedBoxes()
{
    const auto shot = sample();
    const QRect crop(108, 56, 744, 340);
    Editor editor(shot.pixmap.size(), 1.);
    editor.setCrop(crop);
    auto add = [&](Tool tool, QRect box, QColor ink, int angle) {
        editor.deselect();
        editor.press(box.topLeft(), tool, {ink, tool == Tool::Mosaic ? 10 : 3});
        editor.release(box.bottomRight(), false);
        rotateBox(editor, 1., angle);
    };
    add(Tool::Mosaic, {233, 305, 174, 40}, Qt::black, -5);
    add(Tool::Rectangle, {164, 213, 150, 53}, QColor("#ef4444"), -7);
    add(Tool::Ellipse, {389, 209, 146, 62}, QColor("#1d78e1"), 12);
    auto preview = shot.pixmap.toImage();
    QPainter p(&preview);
    Capture::drawSelection(p, shot, editor, crop, {}, {});
    Capture::drawEditorGrips(p, editor, shot, true);
    p.end();
    preview.copy(80, 28, 800, 396).save("regression/box-rotated.png");
}

void checkLayerStack(QStringList& failures)
{
    using Capture::LayerKind;
    Capture::LayerStack stack;
    const QRect area(10, 10, 101, 101);
    const auto center = area.center();
    const int mosaic = stack.append({Tool::Mosaic, {}, area.topLeft(), area.bottomRight()});
    stack.setWatermark({});
    const auto snapshot = stack;
    if (!stack.sharesContentWith(snapshot)) failures << "Layer snapshot lost shared content";
    stack.removeWatermark();
    if (stack.sharesContentWith(snapshot)) failures << "Watermark removal reused a stale layer snapshot";
    stack.setWatermark({});
    if (stack.count() != 2 || stack.at(1).kind != LayerKind::Watermark || stack.hit(center, 1.) != mosaic)
        failures << "A watermark blocked selection of the mark below";

    const int shape = stack.append({Tool::Ellipse, {}, area.topLeft(), area.bottomRight()});
    const auto before = stack;
    stack.edit(shape).style.filled = true;
    const auto covered = stack.fillsAbove(0, area);
    if (stack.at(2).markIndex != shape || stack.at(2).kind != LayerKind::Fill
        || stack.hit(center, 1.) != shape || !covered.contains(center) || covered.contains(area.topLeft())
        || before.at(2).kind != LayerKind::Annotation || before.hit(center, 1.) != mosaic
        || before.sharesContentWith(stack))
        failures << "Layer edit changed depth, fill geometry or a previous snapshot";

    stack.remove(shape);
    if (stack.count() != 2 || stack.at(1).kind != LayerKind::Watermark || !stack.fillsAbove(0, area).isEmpty())
        failures << "Removing a layer above the watermark changed the remaining stack";
    stack.remove(mosaic);
    if (stack.count() != 1 || stack.at(0).kind != LayerKind::Watermark || stack.hit(center, 1.) != -1)
        failures << "A watermark-only stack should have no editable marks";

    const auto addLight = [&](int opacity) {
        return stack.append({Tool::Highlight, {Qt::black, opacity}, area.topLeft(), area.bottomRight()});
    };
    const int first = addLight(45);
    addLight(90);
    const auto lights = stack;
    stack.setHighlightOpacity(75);
    if (stack.sharesContentWith(lights) || lights.highlightMask(area).opacity != 45
        || stack.highlightMask(area).opacity != 75 || !stack.marks().isSharedWith(lights.marks()))
        failures << "Shared opacity should change without copying or modifying previous marks";
    stack.remove(first);
    if (stack.highlightOpacity() != 75) failures << "Removing one light reset the shared opacity";
    stack.remove(0);
    if (stack.highlightOpacity() != -1) failures << "Removing the last light kept a mask";
    addLight(25);
    if (stack.highlightOpacity() != 25) failures << "First light did not set the new opacity";
}

void checkStackingOrder(QStringList& failures)
{
    auto shot = sample();
    const QRect crop(108, 56, 744, 340);
    const QRect rectangle(389, 173, 163, 107), mosaic(337, 161, 136, 132);
    const QPoint crossing(rectangle.left(), 212);
    const QColor red("#e63437");
    for (qreal scale : {1., 1.25, 1.5, 1.75, 2.}) {
        shot.devicePixelRatio = scale;
        shot.pixmap.setDevicePixelRatio(scale);
        for (bool mosaicFirst : {true, false}) {
            Editor editor(shot.pixmap.size(), scale);
            editor.setCrop(crop);
            auto draw = [&](Tool tool) {
                const auto box = tool == Tool::Mosaic ? mosaic : rectangle;
                editor.deselect();
                editor.press(box.topLeft(), tool, {red, tool == Tool::Mosaic ? 18 : 6});
                editor.release(box.bottomRight(), false);
            };
            auto select = [&](QPoint at) {
                editor.deselect();
                editor.press(at, Tool::Select, {});
                editor.release(at, false);
            };
            auto output = [&] { return Capture::renderImage(editor, shot).toImage(); };
            draw(mosaicFirst ? Tool::Mosaic : Tool::Rectangle);
            const auto first = output();
            draw(mosaicFirst ? Tool::Rectangle : Tool::Mosaic);
            const auto both = output();
            if (scale == 1.) both.save(mosaicFirst ? "regression/order-mosaic-first.png"
                                                   : "regression/order-rectangle-first.png");
            auto preview = shot.pixmap.toImage();
            QPainter painter(&preview);
            Capture::drawSelection(painter, shot, editor, crop, {}, {});
            painter.end();
            const auto pixel = both.pixelColor(crossing - crop.topLeft());
            // 后画的红框保持纯色，先画的红框则参与色块平均，交点仍带红色。
            if (preview.copy(crop) != both || (pixel == red) != mosaicFirst || pixel.red() <= pixel.green())
                failures << QString("Incorrect rectangle and mosaic order at %1x, mosaic first %2")
                                .arg(scale).arg(mosaicFirst);
            select(crossing);
            if (editor.selection() != 1) failures << "Selection did not pick the visible top layer";
            editor.undo();
            if (output() != first) failures << "Undo did not uncover the first layer";
            editor.redo();
            if (output() != both) failures << "Redo did not restore stacking order";
            if (!mosaicFirst) {
                select({rectangle.right(), crossing.y()});
                editor.setStyle({Qt::green, 6});
                const auto tinted = output().pixelColor(crossing - crop.topLeft());
                if (editor.selection() != 0 || tinted == Qt::green || tinted.green() <= tinted.red())
                    failures << "Recoloring a lower layer should update the mosaic without raising the layer";
            }
        }
    }
}

void checkTextInput(QStringList& failures)
{
    Settings settings(Settings::defaultsDict());
    settings.setPersistenceEnabled(false);
    auto shot = sample();
    // 给文字留出一块浅色背景，工具选项可以展开在选区下方。
    shot.geometry.setHeight(800);
    QPixmap canvas(shot.geometry.size());
    canvas.fill(QColor("#e4edf8"));
    QPainter page(&canvas);
    page.drawPixmap(0, 0, shot.pixmap);
    page.fillRect(QRect(350, 170, 260, 126), QColor("#edf5fa"));
    page.end();
    shot.pixmap = canvas;
    SnipOverlay overlay(shot, {}, nullptr, &settings);
    overlay.show();
    const QRect crop(108, 56, 744, 340);
    overlay.restoreSelection(crop);
    auto* bar = overlay.findChild<SnipToolbar*>();
    auto* text = overlay.findChild<QToolButton*>("mark_text");
    if (!bar || !text) { failures << "Missing text tool"; return; }
    auto mouse = [](QWidget* widget, QEvent::Type type, QPoint at) {
        QMouseEvent event(type, at, widget->mapToGlobal(at), type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton,
                          type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(widget, &event);
    };
    auto drag = [&](QPoint a, QPoint b) {
        mouse(&overlay, QEvent::MouseButtonPress, a);
        mouse(&overlay, QEvent::MouseMove, b);
        mouse(&overlay, QEvent::MouseButtonRelease, b);
    };
    auto output = [&] { return overlay.image().toImage(); };
    const auto original = output();
    const QPoint point(363, 192);
    bar->editBar()->select(Tool::Text);
    drag(point, point);
    auto* input = overlay.findChild<QTextEdit*>("captureText");
    if (!input || !input->isVisible() || !bar->isVisible()) { failures << "No inline text editor"; return; }
    input->insertPlainText("本周复核通过");
    const auto from = point + QPoint(8, 15), to = point + QPoint(76, 15);
    drag(from, to);
    const auto expectedText = input->textCursor().selectedText();
    mouse(&overlay, QEvent::MouseButtonPress, from);
    mouse(&overlay, QEvent::MouseButtonRelease, to);
    if (expectedText.isEmpty() || input->textCursor().selectedText() != expectedText)
        failures << "Text selection did not include the release position";
    input->moveCursor(QTextCursor::End);
    QKeyEvent newline(QEvent::KeyPress, Qt::Key_Return, Qt::ShiftModifier, "\r");
    QApplication::sendEvent(input, &newline);
    input->insertPlainText("按计划交付");
    if (input->toPlainText() != "本周复核通过\n按计划交付") failures << "Shift+Enter lost the manual break";
    const auto initial = output();
    Editor reference(shot.pixmap.size(), 1.);
    reference.setCrop(crop);
    reference.beginText(point, bar->editBar()->style(), false);
    reference.updateText(input->toPlainText());
    const Capture::TextFrame frame(*reference.selected(), 1.);
    const auto box = frame.rect();
    const QPoint clear = box.topRight().toPoint() + QPoint(-16, 15);
    if (initial == original || overlay.grab().toImage().pixel(clear) != shot.pixmap.toImage().pixel(clear))
        failures << "Text entry hid the screenshot or did not render live";
    const QPoint edge = box.topLeft().toPoint() + QPoint(qRound(box.width() / 4), 0);
    const QPoint delta(14, 9);
    drag(edge, edge + delta);
    const auto moved = output();
    if (moved == initial || !input->isVisible() || overlay.selectionPixels() != crop)
        failures << "Moving the active text border closed input or moved the crop";
    overlay.grab(QRect(70, 18, 820, 490)).save("regression/text-frame.png");
    drag(frame.rotationHandle() + delta, textAngleTarget(frame, -20) + delta);
    const auto rotated = output();
    if (rotated == moved || !input->isVisible()) failures << "Rotation handle did not turn the draft";
    text->click();
    auto* angle = overlay.findChild<QSlider*>("styleAngle");
    auto* size = overlay.findChild<QSlider*>("styleSize");
    if (!angle || !angle->isVisible() || !size || !size->isVisible() || !input->isVisible()) {
        failures << "Text options unavailable while typing";
        return;
    }
    const int fontSize = size->value();
    if (qAbs(angle->value() + 20) > 1 || angle->minimum() != -180 || angle->maximum() != 180)
        failures << "The text angle slider did not follow the rotation handle";
    const auto middle = angle->rect().center();
    const auto target = middle + QPoint(angle->width() / 16, 0);
    mouse(angle, QEvent::MouseButtonPress, middle);
    const auto straight = output();
    mouse(angle, QEvent::MouseMove, target);
    const auto tilted = output();
    mouse(angle, QEvent::MouseButtonRelease, target);
    if (straight == rotated || tilted == straight || tilted != output() || size->value() != fontSize)
        failures << "Angle drag did not update independently of font size";
    overlay.grab().save("regression/text-rotated.png");
    overlay.dismissMenu();
    // 在已旋转的草稿内模拟中文输入法。预编辑串只进入预览，正式提交时不能重复插入。
    const auto previous = input->toPlainText();
    QInputMethodEvent preedit("le", {{QInputMethodEvent::Cursor, 2, 1, {}}});
    QApplication::sendEvent(input, &preedit);
    const auto preeditImage = output();
    if (preeditImage == tilted || input->toPlainText() != previous)
        failures << "Composition was invisible or committed early";
    QInputMethodEvent commit;
    commit.setCommitString("了");
    QApplication::sendEvent(input, &commit);
    const auto caret = input->inputMethodQuery(Qt::ImCursorRectangle).toRect();
    if (input->toPlainText() != previous + "了" || output() == preeditImage || !input->rect().contains(caret.center()))
        failures << "Rotated IME caret or committed text is inconsistent";
    input->textCursor().deletePreviousChar();
    if (output() != tilted) failures << "IME preedit remained after deleting the committed character";
    QKeyEvent enter(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
    QApplication::sendEvent(input, &enter);
    if (input->isVisible() || output() != tilted) failures << "Enter changed the rotated text layout";
    QKeyEvent undo(QEvent::KeyPress, Qt::Key_Z, Qt::ControlModifier);
    QApplication::sendEvent(&overlay, &undo);
    if (output() != original) failures << "The text draft was not committed as a single undo step";
}

void checkEscape(QStringList& failures)
{
    Settings settings(Settings::defaultsDict());
    settings.setPersistenceEnabled(false);
    const auto shot = sample();
    const QRect crop(140, 86, 680, 250);
    // 每个场景单独开始一次模拟截图，按键发给实际接收输入的控件。
    enum Stage { Idle, Selecting, Selected, Collapsed, Drawing, Text, Style, Slider, Color, Watermark, WatermarkColor, WatermarkNumber };
    for (const auto stage : {Idle, Selecting, Selected, Collapsed, Drawing, Text, Style, Slider, Color,
                             Watermark, WatermarkColor, WatermarkNumber}) {
        SnipOverlay overlay(shot, {}, nullptr, &settings);
        SnipSession session(&settings);
        QObject::connect(&overlay, &SnipOverlay::cancelled, &session, &SnipSession::close);
        QObject::connect(&session, &SnipSession::finished, &overlay, &QWidget::hide);
        QObject::connect(&overlay, &SnipOverlay::actionChosen, &overlay, [&] { failures << "Escape confirmed a capture"; });
        QObject::connect(&overlay, &SnipOverlay::copyColorRequested, &overlay, [&] { failures << "Escape copied a color"; });
        overlay.show();
        QWidget* target = &overlay;
        auto press = [](QWidget* widget, QPoint pos) {
            QMouseEvent event(QEvent::MouseButtonPress, pos, widget->mapToGlobal(pos),
                              Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
            QApplication::sendEvent(widget, &event);
        };
        if (stage == Selecting) press(&overlay, crop.topLeft());
        if (stage >= Selected) overlay.restoreSelection(crop);
        if (stage >= Collapsed) {
            auto* tools = overlay.findChild<SnipToolbar*>()->editBar();
            if (stage == Collapsed) tools->toggle();
            else tools->select(stage == Text ? Tool::Text : Tool::Pen);
            if (stage == Drawing || stage == Text) press(&overlay, crop.center());
            if (stage == Text) {
                auto* input = overlay.findChild<QTextEdit*>("captureText");
                if (input) input->setPlainText("未完成");
                target = input;
            }
            if (stage >= Watermark) {
                tools->select(Tool::Watermark);
                target = overlay.findChild<QLineEdit*>("watermarkText");
                if (stage == WatermarkNumber) {
                    target = overlay.findChild<QSpinBox*>("watermarkAngle");
                    if (target) target->setFocus();
                }
                if (stage == WatermarkColor) {
                    auto* custom = overlay.findChild<QToolButton*>("watermarkCustom");
                    if (!custom) { failures << "Missing watermark color button"; return; }
                    custom->click();
                    target = overlay.findChild<QLineEdit*>("styleHex");
                }
            } else if (stage >= Style) {
                auto* pen = tools->findChild<QToolButton*>("mark_pen");
                if (!pen) { failures << "Missing pen for Escape"; return; }
                pen->click();
            }
            if (stage == Slider) {
                auto* slider = overlay.findChild<QSlider*>("styleSize");
                if (!slider) { failures << "Missing slider for Escape"; return; }
                press(slider, slider->rect().center());
            }
            if (stage == Color) {
                auto* custom = overlay.findChild<QToolButton*>("styleCustom");
                if (!custom) { failures << "Missing color button for Escape"; return; }
                custom->click();
                target = overlay.findChild<QLineEdit*>("styleHex");
            }
        }
        if (!target || !target->isVisible()) { failures << "Missing Escape target"; return; }
        QKeyEvent escape(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
        QApplication::sendEvent(target, &escape);
        if (overlay.isVisible()) failures << QString("Escape did not end capture at stage %1").arg(stage);
    }
}

void checkStyleMenu(QStringList& failures)
{
    Settings settings(Settings::defaultsDict());
    settings.setPersistenceEnabled(false);
    SnipOverlay overlay(sample(), {}, nullptr, &settings);
    overlay.show();
    const QRect crop(140, 86, 680, 250);
    overlay.restoreSelection(crop);
    auto* bar = overlay.findChild<SnipToolbar*>();
    auto* pen = overlay.findChild<QToolButton*>("mark_pen");
    auto* mosaic = overlay.findChild<QToolButton*>("mark_mosaic");
    auto* rectangle = overlay.findChild<QToolButton*>("mark_rectangle");
    auto* ellipse = overlay.findChild<QToolButton*>("mark_ellipse");
    auto* textTool = overlay.findChild<QToolButton*>("mark_text");
    if (!bar || !pen || !mosaic || !rectangle || !ellipse || !textTool) { failures << "Missing drawing tool"; return; }
    if (overlay.findChild<QToolButton*>("captureStyle")) failures << "Separate style button still present";
    auto* edit = bar->editBar();
    pen->click();
    auto* menu = overlay.findChild<QWidget*>("captureStylePopup");
    auto* slider = overlay.findChild<QSlider*>("styleSize");
    auto* custom = overlay.findChild<QToolButton*>("styleCustom");
    auto* hex = overlay.findChild<QLineEdit*>("styleHex");
    auto* accept = overlay.findChild<QToolButton*>("styleAccept");
    auto* blue = overlay.findChild<QToolButton*>("style_3297ff");
    if (!menu || !slider || !custom || !hex || !accept || !blue || !menu->isVisible() || edit->tool() != Tool::Pen) {
        failures << "First pen click did not select the tool and open its menu";
        return;
    }
    auto contained = [&] { return overlay.rect().contains(menu->geometry()) && !menu->geometry().intersects(bar->geometry()); };
    auto anchored = [&](QToolButton* button) {
        const int center = button->mapTo(&overlay, button->rect().center()).x();
        return menu->isVisible() && contained() && qAbs(menu->geometry().center().x() - center) <= 2;
    };
    auto mouse = [](QWidget* widget, QEvent::Type type, QPoint pos) {
        QMouseEvent event(type, pos, widget->mapToGlobal(pos), type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton,
                          type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(widget, &event);
    };
    auto wheel = [&](int delta) {
        const QPoint pos = slider->rect().center();
        QWheelEvent event(pos, slider->mapToGlobal(pos), {}, {0, delta}, Qt::NoButton,
                          Qt::NoModifier, Qt::NoScrollPhase, false);
        QApplication::sendEvent(slider, &event);
    };
    auto image = [&] { return overlay.image().toImage(); };
    if (!anchored(pen) || slider->value() != 3 || !slider->isVisible() || bar->height() > 94)
        failures << "Initial style menu geometry or default width";
    slider->setValue(12);
    QApplication::processEvents();
    overlay.grab().save("regression/style-preview.png");
    blue->click();
    if (edit->style().color != QColor("#3297ff") || !menu->isVisible()) failures << "Preset style";
    textTool->click();
    if (!anchored(textTool) || slider->value() != 22 || blue->isChecked())
        failures << "Changing tools did not switch to independent text settings";
    pen->click();
    if (!anchored(pen) || slider->value() != 12 || !blue->isChecked())
        failures << "Pen color or thickness lost on tool switch";
    custom->click();
    if (!anchored(pen) || !hex->isVisible() || slider->isVisible()) failures << "Custom picker geometry";
    auto typeHex = [&](const QString& text) {
        hex->selectAll();
        QKeyEvent key(QEvent::KeyPress, 0, Qt::NoModifier, text);
        QApplication::sendEvent(hex, &key);
    };
    typeHex("12GG00");
    if (accept->isEnabled()) failures << "Invalid custom color accepted";
    typeHex("#16A583");
    overlay.grab().save("regression/style-custom.png");
    accept->click();
    const QColor chosen("#16A583");
    if (edit->style().color != chosen || hex->isVisible()) failures << "Custom color not committed";
    custom->click();
    auto* plane = overlay.findChild<QWidget*>("styleColorPlane");
    if (!plane) { failures << "Missing color plane"; return; }
    mouse(plane, QEvent::MouseButtonPress, {32, 106});
    mouse(plane, QEvent::MouseButtonRelease, {32, 106});
    mouse(plane, QEvent::MouseButtonPress, {220, 16});
    mouse(plane, QEvent::MouseButtonRelease, {220, 16});
    if (hex->text() == "#16A583" || !accept->isEnabled()) failures << "Color plane did not update HEX";
    mouse(&overlay, QEvent::MouseButtonPress, crop.center());
    mouse(&overlay, QEvent::MouseButtonRelease, crop.center());
    if (!menu->isVisible() || hex->isVisible() || edit->style().color != chosen)
        failures << "Custom color cancel changed style or closed screenshot";

    mouse(&overlay, QEvent::MouseButtonPress, {240, 158});
    mouse(&overlay, QEvent::MouseButtonRelease, {600, 158});
    const auto line = image();
    if (menu->isVisible() || line.pixelColor(QPoint(360, 158) - crop.topLeft()) != chosen
        || line.pixelColor(QPoint(360, 163) - crop.topLeft()) != chosen
        || line.pixelColor(QPoint(360, 165) - crop.topLeft()) == chosen)
        failures << "First stroke swallowed or wrong color/width";

    pen->click();
    wheel(60);
    if (slider->value() != 12 || image() != line) failures << "Partial wheel notch changed width";
    wheel(60);
    if (slider->value() != 13 || image() == line) failures << "Wheel did not update stroke by one";
    wheel(-120);
    if (slider->value() != 12 || image() != line) failures << "Reverse wheel did not restore stroke";
    const auto before = menu->grab().toImage();
    const int handleX = 10 + qRound((slider->width() - 21) * 11. / 31);
    mouse(slider, QEvent::MouseButtonPress, {handleX, 14});
    mouse(slider, QEvent::MouseMove, {145, 14});
    const auto middle = image();
    mouse(slider, QEvent::MouseMove, {195, 14});
    const auto thick = image();
    const auto after = menu->grab().toImage();
    const QPoint edge(360, 168);
    if (slider->sliderPosition() <= 12 || middle == line || thick == middle
        || middle.pixelColor(edge - crop.topLeft()) == chosen || thick.pixelColor(edge - crop.topLeft()) != chosen
        || overlay.grab().toImage().pixelColor(edge) != chosen
        || after.copy(200, 68, 68, 21) == before.copy(200, 68, 68, 21)
        || after.copy(12, 90, 256, 48) == before.copy(12, 90, 256, 48))
        failures << "Slider did not update the selected stroke, value and preview while dragging";
    mouse(slider, QEvent::MouseButtonRelease, {195, 14});
    if (image() != thick) failures << "Releasing the slider changed the preview";
    const int committed = slider->value();
    mouse(slider, QEvent::MouseButtonPress, {65, 14});
    if (image() == thick) failures << "Clicking the track did not preview immediately";
    if (!overlay.dismissMenu() || image() != thick || edit->style().size != committed)
        failures << "Closing the panel did not restore the previous stroke";
    mouse(slider, QEvent::MouseButtonRelease, {65, 14});
    pen->click();
    if (slider->value() != committed || image() != thick) failures << "Cancelled drag was committed on release";
    mouse(slider, QEvent::MouseButtonPress, {195, 14});
    mouse(slider, QEvent::MouseMove, {40, 14});
    mouse(slider, QEvent::MouseMove, {195, 14});
    mouse(slider, QEvent::MouseButtonRelease, {195, 14});
    if (image() != thick) failures << "Returning to the starting width changed the stroke";
    mouse(slider, QEvent::MouseButtonPress, {65, 14});
    const auto track = image();
    mouse(slider, QEvent::MouseMove, {110, 14});
    const auto moved = image();
    if (track == thick || moved == track) failures << "Track drag did not preview continuously";
    mouse(slider, QEvent::MouseButtonRelease, {110, 14});
    if (image() != moved) failures << "Track drag not committed";
    QKeyEvent undo(QEvent::KeyPress, Qt::Key_Z, Qt::ControlModifier);
    QApplication::sendEvent(&overlay, &undo);
    if (image() != thick) failures << "Track drag needed more than one undo";
    QApplication::sendEvent(&overlay, &undo);
    if (image() != line) failures << "Slider drag needed more than one undo";
    QKeyEvent redo(QEvent::KeyPress, Qt::Key_Y, Qt::ControlModifier);
    QApplication::sendEvent(&overlay, &redo);
    if (image() != thick) failures << "Redo did not restore the released thickness";
    QKeyEvent select(QEvent::KeyPress, Qt::Key_V, Qt::NoModifier);
    QApplication::sendEvent(&overlay, &select);
    mouse(&overlay, QEvent::MouseButtonPress, {360, 158});
    mouse(&overlay, QEvent::MouseButtonRelease, {360, 158});
    pen->click();
    if (!anchored(pen) || slider->value() != committed || edit->tool() != Tool::Select)
        failures << "Opening the selected pen's settings changed selection mode";
    blue->click();
    if (image().pixelColor(QPoint(360, 158) - crop.topLeft()) != QColor("#3297ff"))
        failures << "Pen settings did not update the selected stroke";
    mosaic->click();
    if (!anchored(mosaic) || custom->isVisible() || !slider->isVisible() || slider->minimum() != 1 || slider->value() != 14
        || slider->maximum() != 48) failures << "Mosaic options";
    wheel(-120);
    if (slider->value() != 13 || edit->style().size != 13) failures << "Mosaic wheel step";
    wheel(240);
    if (slider->value() != 15 || edit->style().size != 15) failures << "Two mosaic wheel notches";
    slider->setValue(1);
    wheel(-120);
    if (edit->style().size != 1) failures << "Minimum mosaic size not selectable";
    wheel(60);
    for (auto* tool : {rectangle, ellipse}) {
        tool->click();
        auto* fill = overlay.findChild<QToolButton*>("styleFill");
        auto* outline = overlay.findChild<QToolButton*>("styleOutline");
        if (!fill || !outline || !outline->isChecked() || !slider->isVisible() || !anchored(tool)) {
            failures << "Missing outline and fill options";
            return;
        }
        const int width = slider->value();
        wheel(60);
        if (slider->value() != width) failures << "Partial wheel notch carried across tools";
        slider->setValue(7);
        fill->click();
        blue->click();
        if (!edit->style().filled || slider->isVisible() || !custom->isVisible() || !contained())
            failures << "Filled shape options";
        custom->click();
        typeHex("#206090");
        accept->click();
        if (!fill->isChecked() || slider->isVisible() || edit->style().color != QColor("#206090"))
            failures << "Custom color lost solid fill";
        outline->click();
        if (edit->style().filled || !slider->isVisible() || slider->value() != 7 || !contained())
            failures << "Outline width lost after toggling fill";
        fill->click();
    }
    textTool->click();
    if (!custom->isVisible() || slider->value() != 22 || !anchored(textTool)) failures << "Text options";
    wheel(120);
    if (slider->value() != 23 || edit->style().size != 23) failures << "Text wheel step";
    auto* arrow = bar->findChild<QPushButton*>("captureMenuArrow");
    if (arrow) arrow->click();
    auto* actions = overlay.findChild<QWidget*>("captureActionMenu");
    if (!actions || !actions->isVisible() || menu->isVisible()) failures << "Competing popup menus";
    textTool->click();
    if (!menu->isVisible() || (actions && actions->isVisible())) failures << "Style menu blocked by actions";
    textTool->click();
    if (menu->isVisible() || edit->tool() != Tool::Text || !textTool->isChecked()) failures << "Style menu toggle";
    const auto toolPos = pen->mapTo(&overlay, QPoint());
    edit->select(Tool::Select);
    if (pen->mapTo(&overlay, QPoint()) != toolPos) failures << "Tool buttons shifted after changing tool";
    edit->select(Tool::Pen);
    for (const int x : {0, overlay.width() - bar->width()}) {
        for (const int y : {0, overlay.height() - bar->height()}) {
            bar->move(x, y);
            pen->click();
            if (!menu->isVisible() || !contained()) failures << "Style panel clipped at screen edge";
            custom->click();
            if (!contained()) failures << "Custom color panel clipped at screen edge";
            overlay.dismissMenu();
        }
    }
    overlay.hide();
}

void checkEffectMenu(QStringList& failures)
{
    Settings settings(Settings::defaultsDict());
    settings.setPersistenceEnabled(false);
    const auto shot = sample();
    SnipOverlay overlay(shot, {}, nullptr, &settings);
    overlay.show();
    const QRect crop(113, 64, 734, 325);
    overlay.restoreSelection(crop);
    auto* bar = overlay.findChild<SnipToolbar*>();
    auto* arrow = overlay.findChild<QToolButton*>("captureEffectArrow");
    auto* main = overlay.findChild<QToolButton*>("mark_mosaic");
    auto* actions = overlay.findChild<QPushButton*>("captureMenuArrow");
    if (!bar || !arrow || !main || !actions) { failures << "Missing effects button"; return; }
    auto* edit = bar->editBar();
    auto key = [&](Qt::Key k, Qt::KeyboardModifiers mods = {}) {
        QKeyEvent event(QEvent::KeyPress, k, mods);
        QApplication::sendEvent(&overlay, &event);
    };
    auto mouse = [](QWidget* target, QEvent::Type type, QPoint pos) {
        QMouseEvent event(type, pos, target->mapToGlobal(pos), Qt::LeftButton,
                          type == QEvent::MouseButtonPress ? Qt::LeftButton : Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(target, &event);
    };
    main->click();
    auto* panel = overlay.findChild<QWidget*>("captureStylePopup");
    if (edit->tool() != Tool::Mosaic || !panel || !panel->isVisible()) {
        failures << "Default effects button did not open mosaic settings";
        return;
    }
    arrow->click();
    auto* menu = overlay.findChild<QWidget*>("captureEffectMenu");
    auto* mosaic = overlay.findChild<QPushButton*>("effectMosaic");
    auto* blur = overlay.findChild<QPushButton*>("effectBlur");
    auto* light = overlay.findChild<QPushButton*>("effectHighlight");
    if (!menu || !mosaic || !blur || !light || !menu->isVisible() || panel->isVisible() || !mosaic->isChecked()) {
        failures << "Missing effects menu or wrong default";
        return;
    }
    key(Qt::Key_Down);
    if (!blur->isChecked() || !blur->isVisible()) failures << "Blur missing after mosaic in keyboard navigation";
    key(Qt::Key_Return);
    if (menu->isVisible() || arrow->isChecked() || edit->tool() != Tool::Blur || !main->isChecked()
        || main->objectName() != "mark_blur" || !panel->isVisible())
        failures << "Blur menu selection did not activate the shared effects button";
    arrow->click();
    if (!blur->isChecked() || panel->isVisible()) failures << "Effects menu forgot blur";
    overlay.grab().save("regression/blur-menu.png");
    key(Qt::Key_Down);
    key(Qt::Key_Return);
    auto* rect = overlay.findChild<QToolButton*>("styleHighlightRectangle");
    auto* ellipse = overlay.findChild<QToolButton*>("styleHighlightEllipse");
    auto* slider = overlay.findChild<QSlider*>("styleSize");
    if (menu->isVisible() || arrow->isChecked() || edit->tool() != Tool::Highlight || !main->isChecked()
        || !panel->isVisible() || !rect || !rect->isChecked() || !ellipse || !slider
        || slider->minimum() != 0 || slider->maximum() != 100 || slider->value() != 50) {
        failures << "Highlight menu did not open the rectangle and opacity controls";
        return;
    }
    const QRect box(365, 163, 204, 120);
    mouse(&overlay, QEvent::MouseButtonPress, box.topLeft());
    mouse(&overlay, QEvent::MouseButtonRelease, box.bottomRight());
    auto image = [&] { return overlay.image().toImage(); };
    const auto rectangle = image();
    if (panel->isVisible() || rectangle.pixelColor(box.topLeft() - crop.topLeft()) != Qt::white
        || rectangle.pixelColor(QPoint(565, 290) - crop.topLeft()) == Qt::white) failures << "First highlight swallowed";
    main->click();
    ellipse->click();
    const auto oval = image();
    if (oval == rectangle || !ellipse->isChecked()) failures << "Selected highlight did not switch shape";
    overlay.grab().save("regression/highlight-style.png");
    const QPoint track(slider->width() * 3 / 4, slider->height() / 2);
    mouse(slider, QEvent::MouseButtonPress, track);
    const auto darker = image();
    mouse(slider, QEvent::MouseButtonRelease, track);
    if (darker == oval || darker != image()) failures << "Highlight opacity did not preview live";
    key(Qt::Key_Z, Qt::ControlModifier);
    if (image() != oval || edit->style().size != 50) failures << "Undo did not restore shared opacity";
    main->click();
    slider->setValue(0);
    if (image() != shot.pixmap.copy(crop).toImage()) failures << "Opacity with no selected mark";
    slider->setValue(50);
    key(Qt::Key_P);
    main->click();
    if (edit->tool() != Tool::Highlight || !panel->isVisible() || !ellipse->isChecked() || image() != oval)
        failures << "Effects button forgot highlight";
    arrow->click();
    if (!light->isChecked() || panel->isVisible()) failures << "Highlight not selected in effects menu";
    overlay.grab().save("regression/highlight-menu.png");
    actions->click();
    auto* actionMenu = overlay.findChild<QWidget*>("captureActionMenu");
    if (!actionMenu || !actionMenu->isVisible() || menu->isVisible()) failures << "Competing effects menu";
    arrow->click();
    mosaic->click();
    // 同一组模式按钮会按当前工具复用，检查当前语义而非旧按钮指针的可见性。
    auto* filter = panel->findChild<QToolButton*>("styleFilterBox");
    if (edit->tool() != Tool::Mosaic || !panel->isVisible() || slider->value() != 14
        || !filter || !filter->isChecked() || panel->findChild<QToolButton*>("styleHighlightEllipse"))
        failures << "Mosaic settings mixed with highlight";
    key(Qt::Key_G);
    if (edit->tool() != Tool::Highlight || panel->isVisible()) failures << "Highlight shortcut";
    key(Qt::Key_B);
    if (edit->tool() != Tool::Blur || panel->isVisible() || main->objectName() != "mark_blur")
        failures << "Blur shortcut";
    key(Qt::Key_M);
    if (edit->tool() != Tool::Mosaic || panel->isVisible()) failures << "Mosaic shortcut";
    for (const auto pos : {QPoint(), QPoint(overlay.width() - bar->width(), overlay.height() - bar->height())}) {
        bar->move(pos);
        arrow->click();
        if (!menu->isVisible() || !overlay.rect().contains(menu->geometry()) || menu->geometry().intersects(bar->geometry()))
            failures << "Effects menu placement";
        arrow->click();
    }
    // 拖动选区经过亮区，验证松手前后的实际覆盖层，并检查移回时完整恢复。
    const QRect initial(320, 64, 350, 325);
    overlay.restoreSelection(initial);
    const auto before = image();
    const QPoint edge(390, initial.top() - 1);
    mouse(&overlay, QEvent::MouseButtonPress, edge);
    mouse(&overlay, QEvent::MouseMove, edge + QPoint(180, 0));
    const auto partial = overlay.grab().toImage();
    partial.save("regression/highlight-partial.png");
    mouse(&overlay, QEvent::MouseButtonRelease, edge + QPoint(270, 0));
    const auto outside = overlay.grab().toImage();
    outside.save("regression/highlight-outside.png");
    const auto dim = outside.pixelColor(390, 215);
    if (dim.red() <= outside.pixelColor(350, 215).red() || dim.red() >= 255
        || partial.pixelColor(390, 215) != dim || partial.pixelColor(540, 215) != Qt::white
        || image() != shot.pixmap.copy(initial.translated(270, 0)).toImage())
        failures << "Moving selection lost the highlight preview or changed the unmarked output";
    key(Qt::Key_Z, Qt::ControlModifier);
    if (image() != before) failures << "Moving selection back did not restore the highlight";
    overlay.hide();
}

void checkFilterBrush(Tool tool, QStringList& failures)
{
    // 每种效果单独开一个画布，避免高亮图层和前一次工具的样式影响像素比较。
    const bool blur = tool == Tool::Blur;
    const QString name = blur ? "blur" : "mosaic";
    const int strength = blur ? 12 : 14;
    auto shot = sample(780);
    {
        // 在笔画两侧保留清晰的条形图，宽度变化不依赖本机字形。
        QPainter p(&shot.pixmap);
        p.fillRect(398, 208, 214, 72, Qt::white);
        for (int i = 0; i < 24; ++i) {
            const int h = 62 - (i * 5) % 12;
            p.fillRect(410 + i * 8, 274 - h, 5, h, i % 3 ? QColor("#087b64") : QColor("#3297ff"));
        }
    }
    const QRect crop(113, 64, 734, 325);
    SnipOverlay overlay(shot, {}, nullptr, nullptr);
    overlay.show();
    overlay.restoreSelection(crop);
    auto image = [&] { return overlay.image().toImage(); };
    auto key = [&](Qt::Key k, Qt::KeyboardModifiers mods = {}) {
        QKeyEvent event(QEvent::KeyPress, k, mods);
        QApplication::sendEvent(&overlay, &event);
    };
    auto mouse = [](QWidget* target, QEvent::Type type, QPoint pos) {
        QMouseEvent event(type, pos, target->mapToGlobal(pos), type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton,
                          type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(target, &event);
    };
    auto draw = [&](QPoint from, QPoint to) {
        mouse(&overlay, QEvent::MouseButtonPress, from);
        mouse(&overlay, QEvent::MouseMove, to);
        mouse(&overlay, QEvent::MouseButtonRelease, to);
    };
    auto save = [&](const QString& stage, QWidget* widget = nullptr) {
        (widget ? widget : &overlay)->grab().save("regression/" + name + "-" + stage + ".png");
    };
    key(blur ? Qt::Key_B : Qt::Key_M);
    auto* bar = overlay.findChild<SnipToolbar*>();
    auto* main = overlay.findChild<QToolButton*>("mark_" + name);
    if (!bar || !main) { failures << name + " toolbar missing"; return; }
    auto* edit = bar->editBar();
    main->click();
    auto* panel = overlay.findChild<QWidget*>("captureStylePopup");
    auto* box = overlay.findChild<QToolButton*>("styleFilterBox");
    auto* brush = overlay.findChild<QToolButton*>("styleFilterBrush");
    auto* size = overlay.findChild<QSlider*>("styleSize");
    auto* width = overlay.findChild<QSlider*>("styleBrushWidth");
    auto* preview = overlay.findChild<QWidget*>("styleFilterPreview");
    if (!panel || !box || !brush || !size || !width || !preview) {
        failures << name + " filter controls missing";
        return;
    }
    auto panelFits = [&] {
        return panel->isVisible() && overlay.rect().contains(panel->geometry())
            && !bar->geometry().intersects(panel->geometry()) && preview->isVisible()
            && preview->geometry().bottom() < size->y() && size->isVisible();
    };
    if (!panelFits() || !box->isVisible() || !brush->isVisible() || !box->isChecked() || brush->isChecked()
        || width->isVisible() || edit->style().brush
        || size->minimum() != 1 || size->value() != strength || size->maximum() != 48)
        failures << name + " box mode defaults or placement";
    auto example = [&] { return preview->grab().toImage(); };
    auto half = [](const QImage& img, bool right) {
        const int w = img.width() / 2;
        return img.copy(right ? w : 0, 0, w, img.height());
    };
    // 框选只更新右半边，保留两档图样用于核对切换模式后的状态。
    save("box-panel", panel);
    const auto defaultBox = example();
    const QPoint track(size->width() * 2 / 3, size->height() / 2);
    mouse(size, QEvent::MouseButtonPress, track);
    const auto strongerBox = example();
    mouse(size, QEvent::MouseButtonRelease, track);
    if (half(strongerBox, false) != half(defaultBox, false) || half(strongerBox, true) == half(defaultBox, true)
        || example() != strongerBox)
        failures << name + " box preview did not preserve the source and update the filtered half";
    size->setValue(strength);
    const auto original = image();
    const QRect area(164, 211, 172, 58);
    draw(area.topLeft(), area.bottomRight());
    const auto boxed = image();
    if (panel->isVisible() || boxed == original || !overlay.hasPrivacy()) failures << name + " first box swallowed";
    main->click();
    save("box-style");
    brush->click();
    if (!panelFits() || !brush->isChecked() || box->isChecked() || !edit->style().brush || image() != boxed
        || !width->isVisible() || width->minimum() != 4 || width->maximum() != 160 || width->value() != 32
        || size->geometry().intersects(width->geometry()) || !panel->rect().contains(width->geometry()))
        failures << name + " switching to brush changed a box or lost controls";
    const auto defaultBrush = example();
    width->setValue(width->minimum());
    const auto thin = example();
    save("thin-panel", panel);
    // 细笔的左下和右上都在 S 形笔迹外，须保留清晰的字形边缘，不能用纯色底替代原图。
    size->setValue(size->maximum());
    const auto strongerThin = example();
    size->setValue(strength);
    const int w = thin.width(), h = thin.height();
    auto clearPattern = [&](const QRect& region) {
        if (thin.copy(region) != strongerThin.copy(region)) return false;
        for (int y = region.top(); y <= region.bottom(); ++y)
            for (int x = region.left() + 1; x <= region.right(); ++x)
                if (qAbs(qGray(thin.pixel(x, y)) - qGray(thin.pixel(x - 1, y))) > 96) return true;
        return false;
    };
    if (thin == strongerThin || !clearPattern({w / 16, h * 3 / 5, w * 3 / 8, h / 5})
        || !clearPattern({w * 9 / 16, h / 5, w * 3 / 8, h / 5}))
        failures << name + " brush preview lost the sharp background outside the stroke";
    width->setValue(width->maximum());
    const auto thick = example();
    save("wide-panel", panel);
    width->setValue(32);
    if (defaultBrush == defaultBox || defaultBrush == thin || defaultBrush == thick || example() != defaultBrush
        || half(thin, false) == half(thick, false) || half(thin, true) == half(thick, true) || image() != boxed)
        failures << name + " brush preview did not update across its full width or restore the default stroke";

    auto hover = [&](QPoint at) {
        QMouseEvent event(QEvent::MouseMove, at, overlay.mapToGlobal(at), Qt::NoButton, Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(&overlay, &event);
        return overlay.cursor().shape();
    };
    const auto grip = Capture::frameGrips(crop, shot.pixmap.rect(), shot.dpr()).front().horizontal.center();
    const auto resizeCursor = hover(grip);
    if (hover({410, 263}) != Qt::BitmapCursor || resizeCursor != Qt::SizeFDiagCursor)
        failures << name + " brush cursor did not yield to the resize grip and return";

    // 默认笔宽连续涂抹一条弧线。弧顶应改变，下方连接两端的直线中部应保持原样。
    QPainterPath arc(QPointF(410, 263));
    arc.quadTo({504, 177}, {598, 263});
    mouse(&overlay, QEvent::MouseButtonPress, arc.pointAtPercent(0).toPoint());
    for (int i = 1; i < 24; ++i)
        mouse(&overlay, QEvent::MouseMove, arc.pointAtPercent(i / 24.).toPoint());
    mouse(&overlay, QEvent::MouseButtonRelease, arc.pointAtPercent(1).toPoint());
    const auto curved = image();
    const auto crown = QRect(475, 220, 58, 8).translated(-crop.topLeft());
    const auto chord = QRect(475, 256, 58, 8).translated(-crop.topLeft());
    if (curved.copy(crown) == boxed.copy(crown) || curved.copy(chord) != boxed.copy(chord))
        failures << name + " freehand stroke lost its curve or filtered the space inside it";
    main->click();
    if (!panelFits() || !brush->isChecked() || width->value() != 32)
        failures << name + " freehand stroke did not retain the default brush controls";
    save("freehand");
    save("panel", panel);
    key(Qt::Key_Z, Qt::ControlModifier);
    if (image() != boxed) failures << name + " one undo did not remove the entire freehand stroke";

    draw({410, 246}, {586, 246});
    const auto narrow = image();
    const QRect chartBand(440, 218, 128, 7);
    const auto band = chartBand.translated(-crop.topLeft());
    const auto previous = area.translated(-crop.topLeft());
    if (narrow == boxed || narrow.copy(previous) != boxed.copy(previous) || narrow.copy(band) != boxed.copy(band))
        failures << name + " brush stroke exceeded its bounds or affected an existing box";
    main->click();
    const QPoint start(width->width() / 3, width->height() / 2);
    const QPoint end(width->width() * 2 / 3, width->height() / 2);
    mouse(width, QEvent::MouseButtonPress, start);
    const auto middle = image();
    const auto middleBrush = example();
    mouse(width, QEvent::MouseMove, end);
    const auto wide = image();
    const auto wideBrush = example();
    const auto canvas = overlay.grab();
    canvas.save("regression/" + name + "-brush-preview.png");
    if (middle == narrow || wide == middle || wide.copy(band) == narrow.copy(band)
        || canvas.copy(chartBand).toImage().convertToFormat(wide.format()) != wide.copy(band)
        || wide.copy(previous) != boxed.copy(previous) || middleBrush == defaultBrush || wideBrush == middleBrush)
        failures << name + " brush width did not preview independently of strength";
    mouse(width, QEvent::MouseButtonRelease, end);
    const int committed = width->value();
    if (image() != wide || example() != wideBrush || edit->style().brushWidth != committed || edit->style().size != strength)
        failures << name + " brush width changed on release or modified strength";
    mouse(width, QEvent::MouseButtonPress, start);
    const auto pending = image();
    const bool dismissed = overlay.dismissMenu();
    mouse(width, QEvent::MouseButtonRelease, start);
    main->click();
    if (!dismissed || pending == wide || image() != wide || example() != wideBrush)
        failures << name + " cancelling a brush width drag lost the previous stroke";
    key(Qt::Key_Z, Qt::ControlModifier);
    if (image() != narrow) failures << name + " brush width drag needed more than one undo";
    key(Qt::Key_Y, Qt::ControlModifier);
    if (image() != wide) failures << name + " redo lost brush width";

    // 重新命中旧笔画，只修改强度。切换到框选只影响下一次落笔，不改变已有几何或撤销栈。
    key(Qt::Key_V);
    draw({498, 246}, {498, 246});
    main->click();
    if (edit->tool() != Tool::Select || !brush->isChecked() || !width->isVisible() || width->value() != committed)
        failures << name + " selecting a brush stroke lost its width or mode";
    mouse(size, QEvent::MouseButtonPress, track);
    const auto adjusted = image();
    const auto changed = example();
    mouse(size, QEvent::MouseButtonRelease, track);
    if (adjusted == wide || adjusted.copy(previous) != boxed.copy(previous)
        || changed == wideBrush || example() != changed || image() != adjusted || width->value() != committed)
        failures << name + " strength did not preview on the sample and the selected stroke";
    save("brush-style");
    box->click();
    if (!panelFits() || edit->tool() != tool || !box->isChecked() || width->isVisible()
        || image() != adjusted || example() != strongerBox)
        failures << name + " switching to box mode changed an existing stroke or retained the brush preview";
    key(Qt::Key_Z, Qt::ControlModifier);
    if (image() != wide) failures << name + " strength undo lost the previous width";
    key(Qt::Key_Z, Qt::ControlModifier);
    key(Qt::Key_Z, Qt::ControlModifier);
    if (image() != boxed) failures << name + " brush undo did not restore the original box";
    key(Qt::Key_Z, Qt::ControlModifier);
    if (image() != original || overlay.hasPrivacy()) failures << name + " mode toggle added an undo step";
}

void checkArrowMenu(QStringList& failures)
{
    Settings settings(Settings::defaultsDict());
    settings.setPersistenceEnabled(false);
    auto shot = sample();
    shot.pixmap.fill(QColor("#2a2a2a"));
    SnipOverlay overlay(shot, {}, nullptr, &settings);
    overlay.show();
    overlay.restoreSelection({90, 44, 776, 288});
    auto* arrow = overlay.findChild<QToolButton*>("mark_arrow");
    auto* pen = overlay.findChild<QToolButton*>("mark_pen");
    auto* bar = overlay.findChild<SnipToolbar*>();
    if (!arrow || !pen || !bar) { failures << "Missing arrow or pen tool"; return; }
    auto* edit = bar->editBar();
    arrow->click();
    auto* menu = overlay.findChild<QWidget*>("captureStylePopup");
    auto* standard = overlay.findChild<QToolButton*>("styleArrowStandard");
    auto* tapered = overlay.findChild<QToolButton*>("styleArrowTapered");
    auto* slider = overlay.findChild<QSlider*>("styleSize");
    auto* blue = overlay.findChild<QToolButton*>("style_3297ff");
    auto* custom = overlay.findChild<QToolButton*>("styleCustom");
    auto* hex = overlay.findChild<QLineEdit*>("styleHex");
    auto* accept = overlay.findChild<QToolButton*>("styleAccept");
    if (!menu || !standard || !tapered || !slider || !blue || !custom || !hex || !accept
        || !standard->isVisible() || !standard->isChecked() || tapered->isChecked()) {
        failures << "Missing arrow choices or changed default";
        return;
    }
    auto stroke = [&](QPoint start, QPoint end) {
        QMouseEvent down(QEvent::MouseButtonPress, start, start, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
        QMouseEvent up(QEvent::MouseButtonRelease, end, end, Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(&overlay, &down);
        QApplication::sendEvent(&overlay, &up);
    };
    tapered->click();
    slider->setValue(5);
    blue->click();
    if (edit->style().arrow != ArrowStyle::Tapered || standard->isChecked() || !tapered->isChecked())
        failures << "Arrow choice lost after changing color or width";
    const bool above = menu->y() < bar->y();
    if (above || menu->geometry().intersects(overlay.selectionPixels()))
        failures << "Arrow preview covered the selection despite space below";
    custom->click();
    if (tapered->isVisible() || !hex->isVisible() || above != (menu->y() < bar->y()))
        failures << "Custom color editor displaced arrow menu";
    hex->selectAll();
    QKeyEvent typeHex(QEvent::KeyPress, 0, Qt::NoModifier, "#FA3B3C");
    QApplication::sendEvent(hex, &typeHex);
    accept->click();
    if (!tapered->isVisible() || edit->style().arrow != ArrowStyle::Tapered || edit->style().color != QColor("#fa3b3c"))
        failures << "Custom arrow color";
    stroke({126, 88}, {556, 220});
    pen->click();
    if (!menu->isVisible() || standard->isVisible() || tapered->isVisible()) failures << "Arrow choices leaked into pen settings";
    edit->select(Tool::Arrow);
    if (edit->style().arrow != ArrowStyle::Tapered) failures << "Arrow tool forgot its shape";
    stroke({130, 287}, {468, 98});
    arrow->click();
    slider->setValue(24);
    QApplication::processEvents();
    if (!overlay.rect().contains(menu->geometry()) || menu->geometry().intersects(bar->geometry()))
        failures << "Arrow menu clipped or overlapping toolbar";
    overlay.grab().save("regression/tapered-preview.png");
    auto output = [&] { return overlay.image().toImage(); };
    const auto before = output();
    standard->click();
    if (before == output() || !standard->isChecked() || tapered->isChecked())
        failures << "Switching an existing arrow did not change output";
    QKeyEvent undo(QEvent::KeyPress, Qt::Key_Z, Qt::ControlModifier);
    QApplication::sendEvent(&overlay, &undo);
    if (before != output()) failures << "Arrow style undo";
    overlay.hide();
}

void checkDestinations(SnipOverlay& overlay, Settings& settings, QStringList& failures)
{
    using Capture::Action;
    using Capture::Actions;
    const auto expected = overlay.image().toImage();
    for (const Actions actions : {Actions(Action::Ocr), Actions(Action::Translate), Actions(Action::Pin),
                                  Actions(Action::Pick), Action::Pick | Action::Copy | Action::Save}) {
        SnipSession session(&settings);
        Actions delivered;
        auto receive = [&](Actions route, const QPixmap& image) {
            if (image.toImage() != expected) failures << "Destination dropped edited pixels";
            delivered |= route;
        };
        QObject::connect(&session, &SnipSession::ocrRequested, [&](const QPixmap& image) { receive(Action::Ocr, image); });
        QObject::connect(&session, &SnipSession::translateRequested, [&](const QPixmap& image, bool redacted) {
            if (redacted != overlay.hasPrivacy()) failures << "Translation review flag changed";
            receive(Action::Translate, image);
        });
        QObject::connect(&session, &SnipSession::imagePicked, [&](const QPixmap& image) { receive(Action::Pick, image); });
        QObject::connect(&session, &SnipSession::pinRequested, [&](const QPixmap& image) { receive(Action::Pin, image); });
        QObject::connect(&session, &SnipSession::outputRequested, [&](const QPixmap& image, Actions output) {
            receive(output & (Action::Copy | Action::Save), image);
        });
        // 用合成画布驱动正常分发路径，不抓桌面、不写剪贴板或连接翻译服务。
        if (!QMetaObject::invokeMethod(&session, "onRegionSelected", Qt::DirectConnection,
                                       Q_ARG(SnipOverlay*, &overlay), Q_ARG(QRect, overlay.selectionPixels()))
            || !QMetaObject::invokeMethod(&session, "onAction", Qt::DirectConnection, Q_ARG(Capture::Actions, actions))
            || delivered != actions)
            failures << "Capture action routed to wrong destination";
    }
}

void checkWatermarkMenu(QStringList& failures)
{
    Settings settings(Settings::defaultsDict());
    settings.setPersistenceEnabled(false);
    const auto shot = sample();
    SnipOverlay overlay(shot, {}, nullptr, &settings);
    QObject::connect(&overlay, &SnipOverlay::actionChosen, &overlay, [&] { failures << "Watermark input confirmed capture"; });
    overlay.show();
    overlay.restoreSelection({113, 64, 734, 325});
    auto image = [&] { return overlay.image().toImage(); };
    auto key = [&](Qt::Key code, Qt::KeyboardModifiers modifiers = {}) {
        QKeyEvent event(QEvent::KeyPress, code, modifiers);
        QApplication::sendEvent(&overlay, &event);
    };
    auto* bar = overlay.findChild<SnipToolbar*>();
    auto* arrow = overlay.findChild<QToolButton*>("captureEffectArrow");
    if (!bar || !arrow) { failures << "Missing watermark menu trigger"; return; }
    auto* tools = bar->editBar();
    const auto original = image();
    QApplication::processEvents();
    key(Qt::Key_G);
    arrow->click();
    auto* item = overlay.findChild<QPushButton*>("effectWatermark");
    if (!item || !item->isVisible()) { failures << "Missing watermark menu item"; return; }
    key(Qt::Key_Down);
    overlay.grab().save("regression/watermark-menu.png");
    key(Qt::Key_Return);
    auto* panel = overlay.findChild<QWidget*>("captureWatermarkPopup");
    auto* main = bar->findChild<QToolButton*>("mark_watermark");
    if (!panel || !panel->isVisible() || !main || !main->isChecked() || item->isVisible()
        || panel->geometry().intersects(bar->geometry()) || !overlay.rect().contains(panel->geometry())) {
        failures << "Watermark menu activation or placement";
        return;
    }
    auto* text = panel->findChild<QLineEdit*>("watermarkText");
    auto* accept = panel->findChild<QToolButton*>("watermarkAccept");
    auto* cancel = panel->findChild<QToolButton*>("watermarkCancel");
    auto* remove = panel->findChild<QToolButton*>("watermarkRemove");
    auto* custom = panel->findChild<QToolButton*>("watermarkCustom");
    auto* red = panel->findChild<QToolButton*>("watermark_ef4444");
    auto* hex = panel->findChild<QLineEdit*>("styleHex");
    if (!text || !accept || !cancel || !remove || !custom || !red || !hex
        || remove->isVisible() || image() == original || !text->hasSelectedText()) {
        failures << "Watermark controls or initial preview";
        return;
    }
    QKeyEvent letter(QEvent::KeyPress, Qt::Key_M, Qt::NoModifier, "m");
    QApplication::sendEvent(text, &letter);
    if (text->text() != "m" || tools->tool() != Tool::Watermark) failures << "Watermark triggered a tool shortcut";
    text->clear();
    if (accept->isEnabled() || image() != original) failures << "Empty watermark input";
    text->setText("仅供内部使用");
    red->click();
    const auto preset = image();
    custom->click();
    if (!hex->isVisible() || image() != preset) failures << "Watermark color picker lost preview";
    hex->selectAll();
    QKeyEvent rgb(QEvent::KeyPress, 0, Qt::NoModifier, "#2862A2");
    QApplication::sendEvent(hex, &rgb);
    QKeyEvent enter(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
    QApplication::sendEvent(hex, &enter);
    if (!text->isVisible() || image() == preset) failures << "Custom watermark color did not apply";
    static constexpr struct { const char* name; int value; } fields[] = {
        {"watermarkFontSize", 21}, {"watermarkOpacity", 32}, {"watermarkAngle", -25}, {"watermarkSpacing", 60}
    };
    QList<QRect> boxes;
    for (const auto& [name, value] : fields) {
        auto* spin = panel->findChild<QSpinBox*>(name);
        if (!spin || !spin->isVisible()) { failures << "Missing watermark number field"; return; }
        boxes.append(QRect(spin->mapTo(panel, QPoint()), spin->size()));
        const auto before = image();
        spin->setFocus();
        spin->selectAll();
        for (const auto ch : QString::number(value)) {
            QKeyEvent digit(QEvent::KeyPress, ch.unicode(), Qt::NoModifier, QString(ch));
            QApplication::sendEvent(spin, &digit);
        }
        const auto typed = image();
        if (spin->value() != value || before == typed) failures << QString("Watermark number input: %1").arg(name);
        text->setFocus();
        auto wheel = [&](int delta) {
            const auto pos = spin->rect().center();
            QWheelEvent event(pos, spin->mapToGlobal(pos), {}, {0, delta}, Qt::NoButton, Qt::NoModifier,
                              Qt::NoScrollPhase, false);
            QApplication::sendEvent(spin, &event);
        };
        wheel(60);
        if (spin->value() != value) failures << "Partial watermark wheel step";
        wheel(60);
        if (spin->value() != value + 1 || image() == typed) failures << QString("Watermark wheel preview: %1").arg(name);
        wheel(-120);
        if (spin->value() != value || image() != typed) failures << "Watermark reverse wheel step";
        auto* number = spin->findChild<QLineEdit*>();
        if (!number || number->hasSelectedText() || !text->hasFocus())
            failures << "Hovering watermark wheel stole text focus or left a selection";
    }
    if (boxes[0].top() != boxes[1].top() || boxes[2].top() != boxes[3].top()
        || boxes[0].left() != boxes[2].left() || boxes[1].left() != boxes[3].left()
        || boxes[0].right() >= boxes[1].left() || boxes[0].bottom() >= boxes[2].top())
        failures << "Watermark numbers not arranged in two rows and columns";
    const auto applied = image();
    auto* angle = panel->findChild<QSpinBox*>("watermarkAngle");
    angle->setFocus();
    QApplication::sendEvent(angle, &enter);
    if (panel->isVisible() || tools->tool() != Tool::Select || image() != applied)
        failures << "Enter did not commit the preview";
    key(Qt::Key_Z, Qt::ControlModifier);
    if (image() != original) failures << "Watermark changes not grouped into one undo";
    key(Qt::Key_Y, Qt::ControlModifier);
    if (image() != applied) failures << "Watermark redo";
    main->click();
    if (!remove->isVisible() || text->text() != "仅供内部使用" || image() != applied)
        failures << "Reopening lost watermark";
    QApplication::processEvents();
    for (auto* input : panel->findChildren<QSpinBox*>()) {
        if (const auto* number = input->findChild<QLineEdit*>(); number && number->hasSelectedText())
            failures << "Reopened watermark retained a number selection";
    }
    overlay.grab().save("regression/watermark-style.png");
    applied.save("regression/watermark-output.png");
    text->setText("未提交的修改");
    cancel->click();
    if (image() != applied) failures << "Watermark cancellation";
    key(Qt::Key_W);
    remove->click();
    if (image() != original || panel->isVisible()) failures << "Watermark removal";
    key(Qt::Key_Z, Qt::ControlModifier);
    if (image() != applied) failures << "Watermark removal undo";
    checkDestinations(overlay, settings, failures);
    tools->toggle();
    key(Qt::Key_W);
    QApplication::sendEvent(text, &enter);
    if (panel->isVisible() || image() != applied) failures << "Watermark text Enter";
    key(Qt::Key_W);
    text->setText("内部资料");
    const auto edited = image();
    arrow->click();
    if (panel->isVisible() || !item->isChecked() || !item->isVisible() || edited == applied || image() != edited)
        failures << "Changing menu did not preserve the watermark";
    overlay.dismissMenu();
    overlay.clearSelection();
    overlay.restoreSelection({113, 64, 734, 325});
    if (image() != original) failures << "Watermark carried over to a new capture";
}

void checkOverlay(QStringList& failures)
{
    Settings settings(Settings::defaultsDict());
    settings.setPersistenceEnabled(false);
    const auto shot = sample();
    SnipOverlay overlay(shot, {}, nullptr, &settings);
    overlay.show();
    auto mouse = [&](QEvent::Type type, QPoint pos) {
        QMouseEvent event(type, pos, pos, type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton,
                          type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(&overlay, &event);
    };
    auto drag = [&](QPoint a, QPoint b) {
        mouse(QEvent::MouseButtonPress, a);
        mouse(QEvent::MouseMove, b);
        mouse(QEvent::MouseButtonRelease, b);
    };
    auto key = [&](int code, Qt::KeyboardModifiers modifiers = {}) {
        QKeyEvent event(QEvent::KeyPress, code, modifiers);
        QApplication::sendEvent(&overlay, &event);
    };
    const QRect crop(92, 50, 776, 350);
    overlay.setCanRepeat(true);
    QObject::connect(&overlay, &SnipOverlay::repeatRequested, &overlay, [&] { overlay.restoreSelection(crop); });
    key(Qt::Key_R, Qt::ControlModifier);
    if (overlay.selectionPixels() != crop) { failures << "Repeat shortcut"; return; }
    auto* toggle = overlay.findChild<QToolButton*>("editCapture");
    auto* rectangle = overlay.findChild<QToolButton*>("mark_rectangle");
    if (!toggle || !rectangle) { failures << "Missing toolbar"; return; }
    auto checkTools = [&](bool expanded) {
        const QString hint = expanded ? "收起标注" : "展开标注";
        if (!toggle->isVisible() || !toggle->text().isEmpty() || toggle->isChecked() != expanded
            || !toggle->accessibleName().contains(hint) || !toggle->toolTip().contains(hint)
            || rectangle->isVisible() != expanded)
            failures << "Annotation toolbar toggle state: " + hint;
    };
    checkTools(true);
    auto hover = [&](QPoint at, Qt::CursorShape expected) {
        QMouseEvent event(QEvent::MouseMove, at, at, Qt::NoButton, Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(&overlay, &event);
        if (overlay.cursor().shape() != expected) failures << "Hover required a mouse press";
    };
    const QPoint border(277, crop.top() - 1);
    hover({90, 47}, Qt::SizeFDiagCursor);
    hover({480, 47}, Qt::SizeVerCursor);
    hover(crop.center(), Qt::ArrowCursor);
    drag(crop.center(), crop.center() + QPoint(20, 10));
    if (overlay.selectionPixels() != crop) failures << "Interior drag changed selection";
    hover(border, Qt::SizeAllCursor);
    drag(border, border + QPoint(20, 10));
    key(Qt::Key_Right);
    key(Qt::Key_Up, Qt::ShiftModifier);
    if (overlay.selectionPixels() != crop.translated(21, 0)) failures << "Move or keys";
    drag({50, 25}, {225, 210});
    if (overlay.selectionPixels() != QRect(50, 25, 176, 186)) failures << "Redraw outside";
    for (int i = 0; i < 4; ++i) key(Qt::Key_Z, Qt::ControlModifier);
    if (overlay.selectionPixels() != crop) failures << "Undo reframe";
    key(Qt::Key_E);
    checkTools(false);
    auto checkMosaicFrame = [&](const QRect& area) {
        const auto preview = overlay.grab().toImage();
        const auto output = overlay.image().toImage();
        const auto differs = [&](QRect strip) {
            for (int y = strip.top(); y <= strip.bottom(); ++y)
                for (int x = strip.left(); x <= strip.right(); ++x)
                    if (preview.pixel(x, y) != output.pixel(x - crop.left(), y - crop.top())) return true;
            return false;
        };
        if (!differs({area.x() + 8, area.y() - 1, 24, 3})
            || !differs({area.x() + 8, area.bottom() - 1, 24, 3})
            || !differs({area.x() - 1, area.y() + 8, 3, 24})
            || !differs({area.right() - 1, area.y() + 8, 3, 24})
            || differs(area.adjusted(6, 6, -6, -6)))
            failures << "Mosaic guide must follow the four edges during editing and stay out of the export";
    };
    key(Qt::Key_M);
    checkTools(true);
    // 同一次框选中，空格按下时平移，松开后从新位置继续拉伸。
    QRect draft(QPoint(140, 170), QPoint(275, 242));
    mouse(QEvent::MouseButtonPress, draft.topLeft());
    mouse(QEvent::MouseMove, draft.bottomRight());
    key(Qt::Key_Space);
    if (overlay.cursor().shape() != Qt::SizeAllCursor) failures << "Missing temporary move cursor";
    draft.translate(21, 13);
    mouse(QEvent::MouseMove, draft.bottomRight());
    checkMosaicFrame(draft);
    QKeyEvent spaceUp(QEvent::KeyRelease, Qt::Key_Space, Qt::NoModifier);
    QApplication::sendEvent(&overlay, &spaceUp);
    if (overlay.cursor().shape() != Qt::CrossCursor) failures << "Drawing cursor did not return";
    draft.setBottomRight({322, 271});
    mouse(QEvent::MouseMove, draft.bottomRight());
    checkMosaicFrame(draft);
    mouse(QEvent::MouseButtonRelease, draft.bottomRight());
    if (!overlay.hasPrivacy()) failures << "Lost mosaic after space release";
    key(Qt::Key_Z, Qt::ControlModifier);
    if (overlay.hasPrivacy() || overlay.selectionPixels() != crop) failures << "Space drag created extra history";

    QRect mosaic(QPoint(164, 182), QPoint(298, 267));
    mouse(QEvent::MouseButtonPress, mosaic.topLeft());
    mouse(QEvent::MouseMove, mosaic.bottomRight());
    checkMosaicFrame(mosaic);
    overlay.grab().save("regression/mosaic-drag.png");
    mouse(QEvent::MouseButtonRelease, mosaic.bottomRight());
    mouse(QEvent::MouseButtonPress, mosaic.bottomRight());
    mosaic.setBottomRight({354, 285});
    mouse(QEvent::MouseMove, mosaic.bottomRight());
    checkMosaicFrame(mosaic);
    mouse(QEvent::MouseButtonRelease, mosaic.bottomRight());
    hover(mosaic.center(), Qt::SizeAllCursor);
    drag(mosaic.center(), mosaic.center() + QPoint(15, 8));
    mosaic.translate(15, 8);
    checkMosaicFrame(mosaic);
    key(Qt::Key_V);
    mouse(QEvent::MouseButtonPress, mosaic.center());
    mosaic.translate(235, 0);
    mouse(QEvent::MouseMove, mosaic.center());
    checkMosaicFrame(mosaic);
    mouse(QEvent::MouseButtonRelease, mosaic.center());
    key(Qt::Key_Delete);
    rectangle->click();
    drag({392, 175}, {541, 269});
    const auto original = shot.pixmap.copy(crop).toImage();
    auto output = [&] { return overlay.image(); };
    if (output().toImage() == original) failures << "Missing rectangle in the composed image";
    key(Qt::Key_Delete);
    if (output().toImage() != original) failures << "Delete shortcut";
    key(Qt::Key_Z, Qt::ControlModifier);
    key(Qt::Key_Y, Qt::ControlModifier);
    if (output().toImage() != original) failures << "Redo shortcut";
    key(Qt::Key_Z, Qt::ControlModifier);
    const auto marked = output().toImage();
    toggle->click();
    checkTools(false);
    overlay.grab().save("regression/toolbar-collapsed.png");
    if (output().toImage() != marked) failures << "Collapsing toolbar changed annotations";
    toggle->click();
    checkTools(true);
    overlay.grab().save("regression/toolbar-expanded.png");
    if (output().toImage() != marked) failures << "Expanding toolbar changed annotations";
    key(Qt::Key_N);
    drag({151, 229}, {151, 229});
    drag({385, 175}, {385, 175});
    const auto hollow = output().toImage();
    const QPoint interior = QPoint(375, 175) - crop.topLeft();
    auto* number = overlay.findChild<QToolButton*>("mark_number");
    if (!number) { failures << "Missing number tool"; return; }
    number->click();
    auto* numberFill = overlay.findChild<QToolButton*>("styleFill");
    auto* numberSize = overlay.findChild<QSlider*>("styleSize");
    if (!numberFill || !numberSize || !numberFill->isVisible() || numberFill->isChecked()
        || hollow.pixel(interior) != original.pixel(interior)) {
        failures << "Numbers must start with transparent backgrounds";
        return;
    }
    numberFill->click();
    const auto numbered = output().toImage();
    if (!numberSize->isVisible() || !numberFill->isChecked() || overlay.hasPrivacy()
        || numbered.pixelColor(interior) != QColor("#ef4444")
        || numbered.pixel(QPoint(161, 229) - crop.topLeft()) != original.pixel(QPoint(161, 229) - crop.topLeft()))
        failures << "Number fill changed another badge, hid the font size or became a redaction";
    overlay.grab().save("regression/number-fill.png");
    key(Qt::Key_Z, Qt::ControlModifier);
    if (output().toImage() != hollow) failures << "Number fill undo";
    key(Qt::Key_Y, Qt::ControlModifier);
    if (output().toImage() != numbered) failures << "Number fill redo";
    key(Qt::Key_A);
    const QPoint tail(628, 308), tip(538, 254), moved(728, 348);
    drag(tail, tip);
    const auto arrow = output().toImage();
    hover(tip, Qt::SizeHorCursor);
    hover((tail + tip) / 2, Qt::SizeAllCursor);
    hover({tail.x(), tip.y()}, Qt::CrossCursor);
    hover(tail, Qt::SizeHorCursor);
    mouse(QEvent::MouseButtonPress, tail);
    if (overlay.cursor().shape() != Qt::SizeHorCursor) failures << "Endpoint press cursor";
    mouse(QEvent::MouseMove, {714, 308});
    mouse(QEvent::MouseMove, {714, 348});
    if (overlay.cursor().shape() != Qt::SizeVerCursor) failures << "Endpoint turned vertically";
    mouse(QEvent::MouseMove, moved);
    if (overlay.cursor().shape() != Qt::SizeHorCursor) failures << "Endpoint turned horizontally";
    mouse(QEvent::MouseButtonRelease, moved);
    if (overlay.cursor().shape() != Qt::SizeHorCursor) failures << "Endpoint release cursor";
    const auto preview = overlay.grab().toImage();
    preview.save("regression/arrow-preview.png");
    const auto exported = output().toImage();
    const QRect area = QRect(tip, moved).adjusted(-8, -8, 8, 8);
    int grips = 0;
    for (int y = area.top(); y <= area.bottom(); ++y) {
        for (int x = area.left(); x <= area.right(); ++x) {
            const QPoint at(x, y);
            if (preview.pixel(at) == exported.pixel(at - crop.topLeft())) continue;
            if ((at - tip).manhattanLength() <= 8) grips |= 1;
            else if ((at - moved).manhattanLength() <= 8) grips |= 2;
            else grips |= 4;
        }
    }
    if (grips != 3) failures << "Arrow selection should show only two endpoint grips";
    key(Qt::Key_V);
    hover(moved, Qt::SizeHorCursor);
    drag(moved, tail);
    if (output().toImage() != arrow) failures << "Dragging back did not restore the arrow";
    drag({840, 77}, {840, 77});
    hover(tail, Qt::SizeAllCursor);
    key(Qt::Key_T);
    hover(border, Qt::SizeAllCursor);
    drag(border, border + QPoint(4, 5));
    if (overlay.selectionPixels() != crop.translated(4, 5) || overlay.findChild<QTextEdit*>("captureText"))
        failures << "Text tool intercepted a border drag";
    key(Qt::Key_Z, Qt::ControlModifier);
    mouse(QEvent::MouseButtonPress, {638, 296});
    mouse(QEvent::MouseButtonRelease, {638, 296});
    auto* edit = overlay.findChild<QTextEdit*>("captureText");
    if (!edit) { failures << "Text input"; return; }
    edit->setPlainText("已达标");
    QKeyEvent enter(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
    QApplication::sendEvent(edit, &enter);
    if (edit->isVisible()) failures << "Text commit";
    const auto withText = output().toImage();
    checkDestinations(overlay, settings, failures);
    const auto textPoint = QPoint(645, 309);
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    key(Qt::Key_V);
    drag(textPoint, textPoint);
    mouse(QEvent::MouseButtonDblClick, textPoint);
    auto* replacement = overlay.findChild<QTextEdit*>("captureText");
    if (!replacement || replacement->toPlainText() != "已达标") {
        failures << "Double click did not reopen the original label";
        return;
    }
    replacement->setPlainText("已更新");
    QApplication::sendEvent(replacement, &enter);
    if (output().toImage() == withText) failures << "Text replacement did not update the label";
    key(Qt::Key_Z, Qt::ControlModifier);
    if (output().toImage() != withText) failures << "Undo did not restore the original label";
    key(Qt::Key_R);
    rectangle->click();
    auto* fill = overlay.findChild<QToolButton*>("styleFill");
    auto* black = overlay.findChild<QToolButton*>("style_000000");
    if (!fill || !black || overlay.findChild<QToolButton*>("mark_cover")) {
        failures << "Solid fill must be a shape option";
        return;
    }
    fill->click();
    black->click();
    drag({245, 311}, {420, 338});
    if (!overlay.hasPrivacy() || output().toImage().pixelColor(QPoint(262, 320) - crop.topLeft()) != Qt::black)
        failures << "Solid rectangle missing";
    key(Qt::Key_O);
    auto* ellipse = overlay.findChild<QToolButton*>("mark_ellipse");
    if (!ellipse) { failures << "Missing ellipse button"; return; }
    ellipse->click();
    if (fill->isChecked()) failures << "Rectangle fill leaked into ellipse";
    fill->click();
    drag({164, 268}, {213, 294});
    ellipse->click();
    QApplication::processEvents();
    overlay.grab().save("regression/fill-preview.png");
    const auto filled = output().toImage();
    checkDestinations(overlay, settings, failures);
    auto* outline = overlay.findChild<QToolButton*>("styleOutline");
    if (!outline) { failures << "Missing outline button"; return; }
    outline->click();
    if (output().toImage() == filled) failures << "Existing ellipse did not change to outline";
    key(Qt::Key_Z, Qt::ControlModifier);
    if (output().toImage() != filled) failures << "Undo did not restore filled ellipse";
    key(Qt::Key_A);
    QApplication::processEvents();
    auto* bar = overlay.findChild<SnipToolbar*>();
    if (!bar || !bar->isVisible() || !overlay.rect().contains(bar->geometry())) failures << "Toolbar does not fit";
    overlay.grab().save("regression/editor-preview.png");
    output().save("regression/editor-output.png");
    key(Qt::Key_V);
    int confirmed = 0;
    QObject::connect(&overlay, &SnipOverlay::actionChosen, &overlay, [&] { ++confirmed; });
    key(Qt::Key_M);
    drag({680, 240}, {810, 310});
    key(Qt::Key_V);
    const QPoint mosaicCenter(741, 275);
    drag(mosaicCenter, mosaicCenter);
    mouse(QEvent::MouseButtonDblClick, mosaicCenter);
    mouse(QEvent::MouseButtonRelease, mosaicCenter);
    if (confirmed) failures << "Double click on mosaic triggered output";
    key(Qt::Key_Z, Qt::ControlModifier);
    // 选区中心已有标注，使用上面已验证过的空白位置。
    const QPoint blank(840, 77);
    hover(blank, Qt::ArrowCursor);
    drag(blank, blank);
    mouse(QEvent::MouseButtonDblClick, blank);
    if (confirmed != 1 || overlay.selectionPixels() != crop) failures << "Double click changed crop";

    key(Qt::Key_P);
    mouse(QEvent::MouseButtonPress, {171, 269});
    for (auto point : {QPoint(257, 269), QPoint(301, 262), QPoint(326, 292), QPoint(343, 268),
                       QPoint(314, 257), QPoint(304, 290), QPoint(345, 283)})
        mouse(QEvent::MouseMove, point);
    mouse(QEvent::MouseButtonRelease, {401, 279});
    key(Qt::Key_V);
    const auto annotated = output().toImage();
    mouse(QEvent::MouseButtonPress, {89, 224});
    mouse(QEvent::MouseMove, {322, 224});
    const auto during = overlay.grab().toImage();
    mouse(QEvent::MouseButtonRelease, {322, 224});
    const auto after = overlay.grab().toImage();
    after.save("regression/layer-preview.png");
    if (during.pixel(190, 269) != after.pixel(190, 269) || qRed(after.pixel(190, 269)) <= qGreen(after.pixel(190, 269))
        || output().toImage() != annotated.copy(overlay.selectionPixels().translated(-crop.topLeft())))
        failures << "Layer preview or output changed while dragging the frame";
    drag({322, 224}, {89, 224});
    if (output().toImage() != annotated) failures << "Moving the frame back lost a stroke";
    key(Qt::Key_H);
    drag({crop.left(), 120}, {crop.left(), 324});
    key(Qt::Key_P);
    mouse(QEvent::MouseButtonPress, {270, crop.top()});
    mouse(QEvent::MouseMove, {540, crop.top()});
    mouse(QEvent::MouseButtonRelease, {590, 105});
    const auto boundary = overlay.grab().toImage();
    boundary.save("regression/boundary-preview.png");
    const auto edgeOutput = output().toImage();
    edgeOutput.save("regression/boundary-output.png");
    if (boundary.pixel(300, crop.top() - 1) != SnapUi::OverlayColor::selection.rgb()
        || boundary.pixel(300, crop.top()) != edgeOutput.pixel(300 - crop.left(), 0)
        || boundary.pixel(crop.left(), 149) != edgeOutput.pixel(0, 149 - crop.top()))
        failures << "Editor decorations obscured ink or the outside blue border";

    // 换一块选区，在框外落笔，再把选区拖到这些标注上。
    overlay.clearSelection();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    const QRect initial(355, 58, 480, 340), movedFrame = initial.translated(-233, 0);
    overlay.restoreSelection(initial);
    const auto unmarked = output().toImage();
    key(Qt::Key_G);
    drag({160, 169}, {311, 277});
    const auto light = overlay.grab().toImage();
    if (light.pixelColor(190, 217).red() <= light.pixelColor(323, 217).red()
        || output().toImage() != unmarked) failures << "Drawing an outside highlight affected the crop";
    key(Qt::Key_Z, Qt::ControlModifier);
    key(Qt::Key_R);
    drag({154, 169}, {285, 265});
    hover({285, 265}, Qt::SizeFDiagCursor);
    drag({285, 265}, {305, 277});
    key(Qt::Key_V);
    hover({220, 169}, Qt::SizeAllCursor);
    drag({220, 169}, {226, 169});
    key(Qt::Key_P);
    drag({176, 263}, {279, 263});
    key(Qt::Key_T);
    const QPoint label(279, 111);
    hover(label, Qt::IBeamCursor);
    drag(label, label);
    auto* note = overlay.findChild<QTextEdit*>("captureText");
    if (!note || !note->isVisible()) { failures << "Outside text input"; return; }
    note->setPlainText("已复核");
    QApplication::sendEvent(note, &enter);
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    key(Qt::Key_V);
    const auto onLabel = label + QPoint(6, 10);
    drag(onLabel, onLabel);
    mouse(QEvent::MouseButtonDblClick, onLabel);
    note = overlay.findChild<QTextEdit*>("captureText");
    if (!note || note->toPlainText() != "已复核" || confirmed != 1) {
        failures << "Double click on outside text did not reopen the label";
        return;
    }
    QApplication::sendEvent(note, &enter);
    if (overlay.selectionPixels() != initial || output().toImage() != unmarked)
        failures << "Drawing or editing outside marks changed the selected area";
    key(Qt::Key_A);
    drag({420, 285}, {313, 249});
    if (overlay.grab().toImage().pixelColor(313, 249) != Qt::white)
        failures << "Missing outside arrow endpoint";
    key(Qt::Key_M);
    drag({244, 312}, {401, 338});
    const auto guides = overlay.grab().toImage();
    if (guides.pixelColor(244, 312) != Qt::white
        || guides.pixel(initial.left() - 1, 312) != SnapUi::OverlayColor::selection.rgb())
        failures << "Missing outside mosaic grip or covered selection border";
    key(Qt::Key_V);
    const auto partial = overlay.grab().toImage();
    partial.save("regression/canvas-outside.png");
    const auto partialImage = output().toImage();
    if (!overlay.hasPrivacy() || partial.copy(initial).convertToFormat(partialImage.format()) != partialImage
        || partialImage == unmarked)
        failures << "Crossing arrow or mosaic preview differs from export";
    const QPoint edge(initial.left() - 1, 147);
    drag(edge, edge + movedFrame.topLeft() - initial.topLeft());
    const auto full = overlay.grab().toImage();
    full.save("regression/canvas-inside.png");
    const auto result = output().toImage();
    result.save("regression/canvas-output.png");
    if (overlay.selectionPixels() != movedFrame || full.copy(movedFrame).convertToFormat(result.format()) != result
        || full.pixelColor(160, 218) != QColor("#ef4444") || full.pixelColor(210, 263) != QColor("#ef4444")
        || partial.pixelColor(160, 218).red() >= full.pixelColor(160, 218).red())
        failures << "Moving the selection did not reveal outside marks at their original positions";
    key(Qt::Key_Z, Qt::ControlModifier);
    if (overlay.selectionPixels() != initial || output().toImage() != partialImage)
        failures << "Undoing the selection move changed crossing marks";
    overlay.hide();
}
} // namespace

int checkCaptureEditor()
{
    QDir().mkpath("regression");
    QStringList failures;
    checkAnnotationToolbar(failures);
    checkSceneCache(failures);
    checkFrame(failures);
    checkBoxMove(failures);
    checkBoxRotation(failures);
    saveRotatedBoxes();
    checkSegments(failures);
    checkTaperedArrow(failures);
    checkEditing(failures);
    checkTextFrame(failures);
    checkDrawingLimits(failures);
    checkLayerPreview(failures);
    checkLayerStack(failures);
    checkStackingOrder(failures);
    checkWatermarks(failures);
    checkHighlights(failures);
    checkMosaicSizes(failures);
    checkRedaction(failures);
    checkSelectionRendering(failures);
    checkTextInput(failures);
    checkEscape(failures);
    checkStyleMenu(failures);
    checkEffectMenu(failures);
    checkFilterBrush(Tool::Mosaic, failures);
    checkFilterBrush(Tool::Blur, failures);
    checkWatermarkMenu(failures);
    checkArrowMenu(failures);
    checkOverlay(failures);
    QFile file("regression/editor-report.txt");
    if (file.open(QIODevice::WriteOnly)) file.write(failures.join('\n').toUtf8());
    return failures.isEmpty() ? 0 : 1;
}
