#pragma once

#include <QString>

namespace Capture {

// 启动截图时确定默认去向。对勾、双击和回车共用它，工具栏的其他动作始终独立。
enum class Destination { Clipboard, OcrPage, ReplaceOcr, TranslationPage };

inline QString confirmAction(Destination destination)
{
    return destination == Destination::Clipboard ? QStringLiteral("copy") : QStringLiteral("pick");
}

inline QString confirmLabel(Destination destination)
{
    switch (destination) {
    case Destination::Clipboard: return QStringLiteral("复制截图");
    case Destination::OcrPage: return QStringLiteral("本页识别");
    case Destination::ReplaceOcr: return QStringLiteral("替换并识别");
    case Destination::TranslationPage: return QStringLiteral("插入翻译页");
    }
    Q_UNREACHABLE();
}

} // namespace Capture
