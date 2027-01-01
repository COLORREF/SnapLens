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
} // namespace

// 仅测试物理像素、图层与编辑历史，不创建窗口或加载平台插件。
int main()
{
    checkHistory();
    checkGestures();
    checkRotatedRegion();
    checkLayerOrder();
    checkSharedPreview();
    return failures ? 1 : 0;
}
