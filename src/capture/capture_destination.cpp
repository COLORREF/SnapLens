#include "capture_destination.h"
#include "settings.h"
#include <QClipboard>
#include <QDir>
#include <QDateTime>
#include <QFileInfo>
#include <QGuiApplication>
#include <QPixmap>
#include <QSaveFile>

namespace Capture {

Plan Plan::fromSettings(Destination destination, const Settings& settings)
{
    QString output = settings.capture_output;
    if (destination == Destination::TranslationPage) output = settings.translation_capture_output;
    else if (destination != Destination::Standard) output = settings.ocr_capture_output;
    if (output == "inherit") output = settings.capture_output;

    Actions actions;
    if (destination != Destination::Standard) actions |= Action::Pick;
    if (output == "copy" || output == "both") actions |= Action::Copy;
    if (output == "save" || output == "both") actions |= Action::Save;
    return {destination, actions};
}

QString Plan::pageLabel() const
{
    switch (destination) {
    case Destination::OcrPage: return QStringLiteral("本页识别");
    case Destination::ReplaceOcr: return QStringLiteral("替换并识别");
    case Destination::TranslationPage: return QStringLiteral("插入翻译页");
    case Destination::Standard: return {};
    }
    Q_UNREACHABLE();
}

QString Plan::label() const
{
    if (confirm.testFlag(Action::Pick)) return pageLabel();
    if (confirm == Action::Save) return QStringLiteral("保存截图");
    if (confirm == Action::Copy) return QStringLiteral("复制截图");
    return QStringLiteral("复制并保存");
}

QString Plan::description(const QString& separator) const
{
    if (!confirm.testFlag(Action::Pick)) return label();
    if (confirm.testFlag(Action::Copy) && confirm.testFlag(Action::Save)) return label() + separator + "复制并保存";
    if (confirm.testFlag(Action::Copy)) return label() + separator + "复制";
    if (confirm.testFlag(Action::Save)) return label() + separator + "保存";
    return label();
}

QString suggestFileName(const QString& directory, const QString& format)
{
    const QDir dir(directory);
    const QString name = QDateTime::currentDateTime().toString("'SnapLens_'yyyyMMdd_HHmmss");
    QString path = dir.filePath(name + "." + format);
    for (int n = 2; QFileInfo::exists(path); ++n)
        path = dir.filePath(QString("%1_%2.%3").arg(name).arg(n).arg(format));
    return path;
}

bool saveImage(const QPixmap& image, const QString& fileName)
{
    const QFileInfo info(fileName);
    const QString format = info.suffix().toLower();
    if (image.isNull() || format.isEmpty()) return false;
    if (!QDir().mkpath(info.absolutePath())) return false;
    QSaveFile file(fileName);
    return file.open(QIODevice::WriteOnly)
        && image.save(&file, format.toLatin1().constData()) && file.commit();
}

bool writeOutput(const QPixmap& image, Actions actions, const QString& fileName)
{
    if (image.isNull()) return false;
    if (actions.testFlag(Action::Copy)) QGuiApplication::clipboard()->setPixmap(image);
    if (!actions.testFlag(Action::Save) && actions != Action::SaveAs) return true;
    const QFileInfo info(fileName);
    const QString format = info.suffix().toLower();
    if (!QStringList{"png", "jpg", "jpeg", "bmp"}.contains(format)) return false;
    return saveImage(image, fileName);
}

} // namespace Capture
