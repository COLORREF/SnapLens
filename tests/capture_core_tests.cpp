#include "capture/editor.h"
#include "capture/rotation_frame.h"
#include "capture/rendering/selection_geometry.h"

#include <cstdio>

namespace {
using namespace Capture;

int failures = 0;

void check(bool condition, const char* message)
{
    if (!condition) {
        std::fprintf(stderr, "FAIL: %s\n", message);
        ++failures;
    }
}

void checkHistory()
{
    Editor editor({640, 360}, 1.25);
    const QRect crop(10, 0, 300, 200);
    editor.setCrop(crop);
    check(!editor.canUndo(), "Initial crop should not enter history");
    for (int i = 0; i < 103; ++i) editor.nudge({1, 0});
    for (int i = 0; i < 100; ++i) editor.undo();
    check(!editor.canUndo() && editor.crop() == crop.translated(3, 0), "History should keep the last 100 edits");
    editor.nudge({0, -1});
    check(editor.canRedo() && !editor.canUndo(), "Nudging against the screen edge must preserve redo");
    editor.redo();
    check(editor.crop() == crop.translated(4, 0), "Redo should move by one physical pixel");
    editor.nudge({0, 2});
    check(!editor.canRedo(), "A new edit must discard the previous redo branch");
}

void checkGestures()
{
    Editor editor({640, 360}, 1.5);
    editor.setCrop({24, 24, 540, 290});
    const QPoint start(320, 240), end(200, 160);
    const auto box = dragBounds(start, end);
    check(box.size() == QSize(121, 81), "Reverse drag should include both endpoints");
    editor.press(start, Tool::Rectangle, {Qt::red, 3});
    editor.release(end, false);
    editor.setStyle({Qt::blue, 8});
    editor.undo();
    const auto original = editor.layers();
    editor.press(box.center(), Tool::Select, {});
    editor.release(box.center(), false);
    check(editor.selected() && editor.layers().sharesContentWith(original),
          "Selecting a hollow box should reuse the current scene");

    editor.press(start, Tool::Select, {});
    editor.drag(start + QPoint(20, 12), false);
    check(editor.adjustingBox() && editor.selected() && editor.selected()->bounds(1.5) == box.adjusted(0, 0, 20, 12),
          "Reverse rectangle should resize from its visible corner");
    editor.release(start, false);
    check(!editor.busy() && editor.canRedo() && editor.layers().sharesContentWith(original),
          "Returning a grip to its origin must not replace the redo branch");

    editor.previewSize(16);
    check(editor.selected() && editor.selected()->width(1.5) == 24, "Preview size should scale to physical pixels");
    editor.cancelPreview();
    editor.press({400, 180}, Tool::Ellipse, {});
    editor.drag({510, 230}, false);
    editor.cancel();
    check(!editor.busy() && editor.canRedo() && editor.layers().sharesContentWith(original),
          "Cancelling a draft and a style preview should restore the unedited scene");
    editor.redo();
    check(editor.marks().size() == 1 && editor.marks().first().style.color == Qt::blue,
          "Redo should restore the committed style");
}

void checkRotatedRegion()
{
    Mark mask{Tool::Mosaic, {Qt::black, 8}, {160, 80}, {259, 119}};
    mask.style.angle = 90;
    const QRect rotated(190, 50, 40, 100);
    check(mask.bounds(1.25) == rotated && mask.fillRegion() == QRegion(rotated),
          "Quarter turn should preserve the exact integer footprint");
    check(mask.hit(rotated.center(), 1.25) && !mask.hit({160, 80}, 1.25),
          "Mosaic hits should follow the rotated pixels");
    const RotationFrame frame(mask, 1.25);
    const auto side = frame.edges({210, 150});
    check(side == Qt::RightEdge && resizeCursor(side, 90) == Qt::SizeVerCursor,
          "A quarter turn should map the right grip to a vertical drag");
    frame.resize(mask, side, {0, 20});
    check(mask.bounds(1.25) == rotated.adjusted(0, 0, 0, 20), "Local resize should keep the opposite edge fixed");
    LayerStack stack;
    stack.append(mask);
    check(!stack.hasPrivacy({180, 70, 10, 20}, 1.25) && stack.hasPrivacy({180, 70, 11, 20}, 1.25),
          "Only an actual intersection with redacted pixels should require confirmation");
}

void checkLayerOrder()
{
    LayerStack layers;
    layers.append({Tool::Line, {}, {50, 100}, {200, 100}});
    layers.setWatermark({});
    layers.append({Tool::Rectangle, {}, {75, 75}, {175, 125}});
    auto top = layers;
    top.removeWatermark();
    top.setWatermark({});
    check(layers.marks().isSharedWith(top.marks()) && !top.sharesContentWith(layers)
          && layers.at(1).kind == LayerKind::Watermark && top.at(2).kind == LayerKind::Watermark,
          "Changing only the watermark depth should invalidate a scene snapshot");
    top.edit(1).style.filled = true;
    const QPoint crossing(120, 100);
    check(layers.hit(crossing, 1.) == 0 && top.hit(crossing, 1.) == 1,
          "A fill should intercept hits without changing an earlier hollow snapshot");
    check(top.fillsAbove(0, {90, 80, 70, 40}).contains(crossing) && !layers.hasPrivacy({90, 80, 70, 40}, 1.),
          "Sampling and privacy decisions must use each snapshot's actual fill");
}

void checkSharedPreview()
{
    Editor editor({500, 300}, 1.);
    editor.setCrop({20, 20, 440, 240});
    editor.press({60, 60}, Tool::Highlight, {Qt::black, 35});
    editor.release({150, 150}, false);
    editor.press({240, 60}, Tool::Highlight, {Qt::black, 90});
    editor.release({330, 150}, false);
    const auto before = editor.layers();
    editor.previewSize(0);
    editor.previewSize(80);
    check(before.highlightOpacity() == 35 && editor.highlightOpacity() == 80
          && before.marks().isSharedWith(editor.marks()), "Opacity preview should not copy or mutate individual marks");
    Style style{Qt::black, 80};
    style.ellipse = true;
    editor.setStyle(style);
    check(editor.highlightOpacity() == 80 && editor.selected() && editor.selected()->style.ellipse,
          "Shape and shared opacity should commit together");
    editor.undo();
    check(editor.layers().sharesContentWith(before), "One undo should restore shape and opacity");
}

void checkFilterBrush(Tool tool, qreal scale)
{
    const QRect crop(20, 20, 580, 340);
    const QPoint start(140, 100), middle(220, 100), inside(220, 170), delta(16, 12);
    Editor editor({640, 400}, scale);
    editor.setCrop(crop);
    Style style{Qt::black, 7};
    style.brush = true;
    style.brushWidth = 20;
    const int diameter = qRound(style.brushWidth * scale);
    editor.press(start, tool, style);
    check(!editor.setDrawingMove(true, start), "A filter brush must not enter box translation mode");
    editor.release(start, false);
    check(editor.selected() && editor.selected()->brush() && !editor.selected()->box()
          && editor.selected()->kind() == (tool == Tool::Blur ? LayerKind::Blur : LayerKind::Mosaic),
          "A click should create one filter dab without resize grips");
    if (!editor.selected()) return;
    const auto dot = *editor.selected();
    const auto dotBox = dot.bounds(scale);
    check(dotBox.size() == QSize(diameter, diameter) && dot.hit(start, scale)
          && !dot.hit(dotBox.topLeft(), scale) && !editor.layers().hasPrivacy({dotBox.topLeft(), QSize(1, 1)}, scale),
          "The dab should cover a round disk, not its bounding box");
    check(dot.width(scale) == qRound(7 * scale) && dot.strokeWidth(scale) == diameter,
          "Filter strength and stroke diameter should scale independently");

    // 在同一点继续起笔，回到起点时保留整条闭合笔迹。环内的空白不能被选中或触发遮挡确认。
    editor.press(start, tool, style);
    editor.drag({300, 100}, false);
    editor.drag({300, 240}, false);
    editor.drag({140, 240}, false);
    editor.release(start, false);
    check(editor.marks().size() == 2 && editor.selected() && editor.selected()->points.size() == 5,
          "A second stroke starting on the first dab should create a new mark");
    if (editor.marks().size() != 2) return;
    const auto loop = editor.marks().last();
    const auto footprint = loop.fillRegion(scale);
    for (const auto& point : loop.points)
        check(footprint.contains(point), "The filter must cover every sampled corner");
    const auto nearEdge = middle + QPoint(0, diameter / 2 - 2);
    check(loop.hit(nearEdge, scale) && editor.layers().hasPrivacy({nearEdge, QSize(1, 1)}, scale)
          && !loop.hit(inside, scale) && !editor.layers().hasPrivacy({inside, QSize(1, 1)}, scale),
          "Hit testing and privacy checks should follow the same scaled stroke");
    check(editor.emptyCropHit(inside) && editor.cursor(middle, tool) == Qt::CrossCursor
          && editor.cursor(middle, Tool::Select) == Qt::SizeAllCursor,
          "Only the selection tool should move a painted filter stroke");

    editor.press(middle, Tool::Select, {});
    editor.release(middle + delta, false);
    check(editor.selection() == 1 && editor.selected()->points == loop.points.translated(delta)
          && editor.marks().first().start == start, "Moving a loop should translate only that stroke");
    editor.previewBrushWidth(40);
    check(editor.selected() && editor.selected()->strokeWidth(scale) == qRound(40 * scale)
          && editor.selected()->width(scale) == loop.width(scale), "Width preview changed the effect strength");
    style.brushWidth = 40;
    editor.setStyle(style);
    style.brush = false;
    editor.setStyle(style);
    check(editor.selected() && editor.selected()->brush(), "Changing tool mode reshaped an existing stroke");
    editor.undo();
    check(editor.marks().last().strokeWidth(scale) == diameter && editor.marks().last().start == start + delta,
          "Stroke width changes should require only one undo");
    editor.undo();
    check(editor.marks().last().fillRegion(scale) == footprint, "Undoing a move changed the brush footprint");
    editor.undo();
    check(editor.marks().size() == 1 && editor.marks().first().points.size() == 1,
          "A closed stroke should be one undo step");
    editor.redo();
    check(editor.marks().size() == 2 && editor.marks().last().fillRegion(scale) == footprint,
          "Redo should restore the complete loop");
}

void checkFilterBox(Tool tool)
{
    Editor editor({640, 400}, 1.);
    editor.setCrop({20, 20, 580, 340});
    editor.press({100, 100}, tool, {});
    editor.release({260, 160}, false);
    Style brush;
    brush.brush = true;
    editor.setStyle(brush);
    check(editor.selected() && editor.selected()->box() && !editor.selected()->brush() && editor.hasPrivacy(),
          "A filter box must keep its shape after switching brush mode");
    editor.undo();
    check(editor.marks().isEmpty(), "Switching shape should not add an empty undo step");
}
} // namespace

// 仅测试物理像素、图层与编辑历史，不创建窗口或加载平台插件。
int main()
{
    checkHistory();
    checkGestures();
    checkRotatedRegion();
    checkLayerOrder();
    checkSharedPreview();
    for (const auto tool : {Tool::Mosaic, Tool::Blur}) {
        checkFilterBox(tool);
        for (qreal scale : {1., 1.25, 1.5, 1.75, 2.}) checkFilterBrush(tool, scale);
    }
    return failures ? 1 : 0;
}
