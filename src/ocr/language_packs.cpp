#include "language_packs.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>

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
    // 默认位置始终跟随 EXE。即使未下载扩展包或删除了最后一个文件，也不切换目录。
    if (configured.trimmed().isEmpty())
        return QDir(QCoreApplication::applicationDirPath()).filePath("tessdata");

    QDir dir(configured.trimmed());
    if (scan(dir.path()).isEmpty() && dir.exists("tessdata")) dir.cd("tessdata");
    return dir.absolutePath();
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
