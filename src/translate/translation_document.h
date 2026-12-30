#pragma once

#include <QImage>
#include <QTextDocument>
#include <QUrl>

// 原文和译文只允许使用代码显式注册的缩略图，不访问 Markdown 引用的文件或网络资源。
class TranslationDocument final : public QTextDocument
{
public:
    using QTextDocument::QTextDocument;

    static MarkdownFeatures features()
    {
        return MarkdownFeatures(MarkdownDialectGitHub) | MarkdownNoHTML;
    }

protected:
    QVariant loadResource(int, const QUrl&) override
    {
        QImage blank(1, 1, QImage::Format_ARGB32);
        blank.fill(Qt::transparent);
        return blank;
    }
};
