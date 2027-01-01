#include "translation_draft.h"

void TranslationDraft::clear()
{
    m_texts = {QString()};
    m_pictures.clear();
    // 保留任务序号，避免旧回调写入清空后在同一位置插入的新图。
}

void TranslationDraft::insertImage(int i, int offset, const QImage& image)
{
    const auto suffix = text(i).mid(offset);
    m_texts[i].truncate(offset);
    m_texts.insert(i + 1, suffix);
    m_pictures.insert(i, Picture{image, {}});
}

int TranslationDraft::removeImage(int i)
{
    const int join = int(text(i).size());
    const auto suffix = m_texts.takeAt(i + 1);
    m_texts[i].append(suffix);
    m_pictures.removeAt(i);
    return join;
}

bool TranslationDraft::canMove(int i, int direction) const
{
    Q_ASSERT(direction == -1 || direction == 1);
    return direction < 0 ? i > 0 || !text(i).isEmpty()
                         : i + 1 < imageCount() || !text(i + 1).isEmpty();
}

int TranslationDraft::moveImage(int i, int direction)
{
    if (!canMove(i, direction)) return i;
    const bool up = direction < 0;
    auto& crossed = m_texts[up ? i : i + 1];
    if (crossed.isEmpty()) {
        m_pictures.swapItemsAt(i, i + direction);
        return i + direction;
    }
    // 每次跨过一个以空行分隔的段落；只有相邻文字为空时才交换两张图。
    auto& adjacent = m_texts[up ? i + 1 : i];
    const auto boundary = up ? crossed.lastIndexOf("\n\n") : crossed.indexOf("\n\n");
    const auto paragraph = boundary < 0 ? crossed :
        up ? crossed.mid(boundary + 2) : crossed.left(boundary);
    crossed = boundary < 0 ? QString() :
        up ? crossed.left(boundary) : crossed.mid(boundary + 2);
    adjacent = adjacent.isEmpty() ? paragraph :
        up ? paragraph + "\n\n" + adjacent : adjacent + "\n\n" + paragraph;
    return i;
}

void TranslationDraft::queueRecognition(int i, bool ready)
{
    auto& picture = m_pictures[i];
    picture.state = ready ? Recognition::Pending : Recognition::MissingPacks;
    picture.job = ready ? ++m_nextJob : 0;
}

void TranslationDraft::cancelRecognition()
{
    for (auto& picture : m_pictures) {
        if (picture.state != Recognition::Pending) continue;
        picture.state = Recognition::Idle;
        picture.job = 0;
    }
}

int TranslationDraft::finishRecognition(quint64 job, const QString& text, bool success)
{
    // 移动图片不改变任务归属。删除、切换直传和重新排队均使旧任务失效。
    for (int i = 0; i < imageCount(); ++i) {
        if (picture(i).state != Recognition::Pending || picture(i).job != job) continue;
        auto& target = m_pictures[i];
        if (success) target.ocr = text;
        target.state = Recognition::Finished;
        target.job = 0;
        return i;
    }
    return -1;
}

int TranslationDraft::nextPending() const
{
    for (int i = 0; i < imageCount(); ++i)
        if (picture(i).state == Recognition::Pending) return i;
    return -1;
}

bool TranslationDraft::canTranslate(bool originals) const
{
    if (m_pictures.isEmpty()) return !text(0).trimmed().isEmpty();
    if (originals) return true;
    for (const auto& picture : m_pictures)
        if (picture.state == Recognition::Pending || picture.ocr.trimmed().isEmpty()) return false;
    return true;
}

QList<TranslationPart> TranslationDraft::parts(bool originals) const
{
    QList<TranslationPart> result;
    for (int i = 0; i <= imageCount(); ++i) {
        if (!text(i).isEmpty()) result.append(TranslationPart{text(i), {}});
        if (i == imageCount()) break;
        const auto& item = picture(i);
        if (originals) result.append(TranslationPart{{}, item.image});
        else result.append(TranslationPart{item.ocr, {}});
    }
    return result;
}
