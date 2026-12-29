#pragma once

#include <QSet>
#include <QString>
#include <vector>

// 自定义目录只使用该目录中的模型。默认目录可组合外部语言包和只读内置模型。
namespace LanguagePacks {
QString directory(const QString& configured = {});
QSet<QString> installed(const QString& directory);
bool ready(const QString& directory, const QString& languages);
QString path(const QString& directory, const QString& code);
bool readFile(const char* filename, std::vector<char>* data);
}
