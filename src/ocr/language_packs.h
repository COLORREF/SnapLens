#pragma once

#include <QSet>
#include <QString>
#include <vector>

// 默认从程序同级的 tessdata 加载扩展包，缺少的模型回退到内置资源。自定义目录独立使用。
namespace LanguagePacks {
QString directory(const QString& configured = {});
QSet<QString> installed(const QString& directory);
bool ready(const QString& directory, const QString& languages);
QString path(const QString& directory, const QString& code);
bool readFile(const char* filename, std::vector<char>* data);
}
