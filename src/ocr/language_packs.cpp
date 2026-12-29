#include "language_packs.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QStandardPaths>

namespace LanguagePacks {
namespace {
const QString bundled = QStringLiteral(":/tessdata");

QSet<QString> scan(const QString& dir)
{
    QSet<QString> codes;
    for (const auto& file : QDir(dir).entryInfoList({"*.traineddata"}, QDir::Files))
        if (file.size() && file.completeBaseName() != "osd") codes.insert(file.completeBaseName());
    return codes;
}
}

QString directory(const QString& configured)
{
    if (!configured.trimmed().isEmpty()) {
        QDir dir(configured.trimmed());
        if (scan(dir.path()).isEmpty() && dir.exists("tessdata")) dir.cd("tessdata");
        return dir.absolutePath();
    }
    const QDir app(QCoreApplication::applicationDirPath());
    for (const auto* relative : {"sdk/tesseract/tessdata", "tesseract/tessdata", "tessdata"}) {
        const QString legacy = app.filePath(relative);
        if (!scan(legacy).isEmpty()) return legacy;
    }
    return QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + "/tessdata";
}

QSet<QString> installed(const QString& dir)
{
    auto codes = scan(dir);
    if (dir == directory()) codes.unite(scan(bundled));
    return codes;
}

bool ready(const QString& dir, const QString& languages)
{
    const auto codes = installed(dir);
    for (const auto& lang : languages.split('+'))
        if (!codes.contains(lang)) return false;
    return true;
}

QString path(const QString& dir, const QString& code)
{
    const QString name = code + ".traineddata";
    const QString disk = QDir(dir).filePath(name);
    if (QFileInfo(disk).size() > 0 || dir != directory()) return disk;
    return QDir(bundled).filePath(name);
}

bool readFile(const char* filename, std::vector<char>* data)
{
    const QFileInfo info(QString::fromUtf8(filename));
    QFile file(info.suffix() == "traineddata" ? path(info.absolutePath(), info.completeBaseName())
                                              : info.filePath());
    if (!file.open(QIODevice::ReadOnly)) return false;
    data->resize(size_t(file.size()));
    return file.read(data->data(), file.size()) == file.size();
}
}
