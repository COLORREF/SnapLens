#pragma once

#include "editor.h"
#include <QPointer>
#include <QToolButton>

namespace Capture {
class StylePopup;

// 样式按钮在工具栏内，面板是覆盖层的子控件，不创建原生菜单窗口。
class StyleButton final : public QToolButton
{
    Q_OBJECT
public:
    StyleButton(QWidget* toolbar, QWidget* parent);
    void sync(Tool tool, Style style);
    bool dismiss();
    bool handleKey(QKeyEvent* event);
    bool cancelCustom();
    void reposition();

signals:
    void opening();
    void sizePreview(int size);
    void changed(Style style);

protected:
    void paintEvent(QPaintEvent*) override;

private:
    QWidget* m_toolbar;
    QPointer<StylePopup> m_popup;
    Tool m_tool = Tool::Select;
    Style m_style;
};
} // namespace Capture
