#pragma once

#include "text_frame.h"

#include <QTextEdit>
#include <memory>

namespace Capture {

// 使用原生文本编辑器处理输入法、快捷键和文本撤销。文字由标注层绘制，编辑态只补画光标和选择。
class TextInput final : public QTextEdit {
    Q_OBJECT
public:
    TextInput(QWidget* parent, const Mark& mark, qreal scale);
    void sync(const Mark& mark);
    void drawGuides(QPainter& painter) const;
    void placeCursor(QPoint point, bool extend, bool word = false);
    QVariant inputMethodQuery(Qt::InputMethodQuery query) const override;
    Q_INVOKABLE QVariant inputMethodQuery(Qt::InputMethodQuery query, QVariant argument) const;

signals:
    void draftChanged(const QString& text);

protected:
    void paintEvent(QPaintEvent*) override {}
    void inputMethodEvent(QInputMethodEvent* event) override;

private:
    QRectF caret() const;
    void refreshCursor();
    qreal m_scale;
    std::unique_ptr<TextFrame> m_frame;
    bool m_composing = false;
    int m_preeditLength = 0;
    int m_preeditCursor = 0;
    bool m_blink = true;
};

} // namespace Capture
