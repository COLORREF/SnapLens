#pragma once

#include <QFlags>
#include <QString>

class Settings;
class QPixmap;

namespace Capture {

enum class Destination { Standard, OcrPage, ReplaceOcr, TranslationPage };
enum class Action {
    Cancel = 0, Copy = 1, Save = 2, Pick = 4, SaveAs = 8,
    Pin = 16, Translate = 32, Ocr = 64
};
Q_DECLARE_FLAGS(Actions, Action)
Q_DECLARE_OPERATORS_FOR_FLAGS(Actions)

// 启动截图时一次性确定主按钮、回车和双击的行为，其他操作直接指定本次动作。
struct Plan {
    Destination destination = Destination::Standard;
    Actions confirm = Action::Copy;

    static Plan fromSettings(Destination destination, const Settings& settings);
    QString pageLabel() const;
    QString label() const;
    QString description(const QString& separator = QStringLiteral("，同时")) const;
};

QString suggestFileName(const QString& directory, const QString& format);
bool saveImage(const QPixmap& image, const QString& path);

/// 同一张原图可同时复制和保存。写入失败不撤销已经完成的复制。
bool writeOutput(const QPixmap& image, Actions actions, const QString& fileName);

} // namespace Capture
