#pragma once

#include <QImage>
#include <QStringList>

// 请求与预览共享有序的文字或原图片段。
struct TranslationPart {
    QString text;
    QImage image;
};

// 图片 i 始终位于文本 i 和 i+1 之间。控件仅映射这些位置，不参与请求组装。
class TranslationDraft
{
public:
    enum class Recognition { Idle, Pending, MissingPacks, Finished };
    struct Picture {
        QImage image;
        QString ocr;
        Recognition state = Recognition::Idle;
        quint64 job = 0;
    };

    int imageCount() const { return int(m_pictures.size()); }
    const Picture& picture(int i) const { return m_pictures.at(i); }
    const QString& text(int i) const { return m_texts.at(i); }
    void setText(int i, const QString& text) { m_texts[i] = text; }
    void setOcr(int i, const QString& text) { m_pictures[i].ocr = text; }
    void insertImage(int i, int offset, const QImage& image);
    int removeImage(int i);
    bool canMove(int i, int direction) const;
    int moveImage(int i, int direction);
    void clear();

    void queueRecognition(int i, bool ready);
    void cancelRecognition();
    int finishRecognition(quint64 job, const QString& text, bool success);
    int nextPending() const;
    bool canTranslate(bool originals) const;
    QList<TranslationPart> parts(bool originals) const;

private:
    QStringList m_texts{QString()};
    QList<Picture> m_pictures;
    quint64 m_nextJob = 0;
};
