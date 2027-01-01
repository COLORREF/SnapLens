#include "translate/translation_draft.h"
#include <cstdio>

namespace {
int failures = 0;
void check(bool value, const char* message)
{
    if (value) return;
    std::fprintf(stderr, "FAIL: %s\n", message);
    ++failures;
}
}

int main()
{
    QImage a(4, 3, QImage::Format_RGB32), b(2, 1, QImage::Format_RGB32);
    a.fill(Qt::red);
    b.fill(Qt::blue);
    TranslationDraft draft;
    check(!draft.canTranslate(false), "Empty text");
    draft.setText(0, "a\n\nbc");
    draft.insertImage(0, 4, a);
    check(draft.text(0) == "a\n\nb" && draft.text(1) == "c", "Split at caret");
    draft.moveImage(0, -1);
    check(draft.text(0) == "a" && draft.text(1) == "b\n\nc", "Cross one paragraph");
    draft.moveImage(0, 1);
    draft.insertImage(1, 0, b);
    auto parts = draft.parts(true);
    check(parts.size() == 4 && parts[0].text == "a\n\nb" && parts[1].image == a
          && parts[2].image == b && parts[3].text == "c", "Ordered originals");
    check(!draft.canTranslate(false) && draft.canTranslate(true), "Missing OCR");
    draft.queueRecognition(0, true);
    const auto job = draft.picture(0).job;
    check(draft.moveImage(0, 1) == 1 && draft.nextPending() == 1, "Follow moved image");
    check(draft.finishRecognition(job, "first", true) == 1, "Apply to moved image");
    draft.setOcr(1, "edited");
    draft.queueRecognition(1, true);
    draft.finishRecognition(draft.picture(1).job, {}, false);
    draft.queueRecognition(0, false);
    draft.setOcr(0, "manual");
    parts = draft.parts(false);
    check(draft.canTranslate(false) && parts.size() == 4 && parts[1].text == "manual"
          && parts[2].text == "edited", "Manual correction and failed retry");
    for (const auto& part : parts) check(part.image.isNull(), "No pixels on OCR route");

    draft.queueRecognition(0, true);
    const auto canceled = draft.picture(0).job;
    draft.cancelRecognition();
    draft.queueRecognition(0, true);
    check(draft.finishRecognition(canceled, "late", true) == -1, "Ignore canceled OCR");
    const auto removed = draft.picture(0).job;
    draft.removeImage(0);
    check(draft.finishRecognition(removed, "late", true) == -1, "Ignore deleted image");
    check(draft.removeImage(0) == 4 && draft.text(0) == "a\n\nbc", "Join at previous caret");

    draft.insertImage(0, 0, a);
    check(!draft.canMove(0, -1), "Cannot move before start");
    draft.queueRecognition(0, true);
    const auto old = draft.picture(0).job;
    draft.clear();
    draft.insertImage(0, 0, b);
    draft.queueRecognition(0, true);
    check(draft.finishRecognition(old, "late", true) == -1 && draft.picture(0).ocr.isEmpty(),
          "Ignore previous document");
    return failures != 0;
}
