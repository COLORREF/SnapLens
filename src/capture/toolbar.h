#ifndef SNAPLENS_CAPTURE_TOOLBAR_H
#define SNAPLENS_CAPTURE_TOOLBAR_H

#include <QWidget>
#include <QPointer>
#include "capture_destination.h"
#include "ui/ela_widgets.h"

class QPaintEvent;

/// 截图完成后浮在选区旁的迷你工具条。
///
/// 视觉上对齐 Windows 截屏工具的浮动操作条：圆角深色面板 + 悬停高亮 +
/// 分组分隔线。这里刻意使用深色（不跟随应用主题）—— 它悬浮在用户截取的
/// 任意画面之上，浅色面板会融入背景而失去边界感。
class SnipToolbar : public QWidget
{
    Q_OBJECT

public:
    explicit SnipToolbar(double opacity = 1.0, QWidget *parent = nullptr,
                         Capture::Plan plan = {});
    bool dismissMenu();
    bool handleMenuKey(QKeyEvent* event);

signals:
    void actionChosen(Capture::Actions actions);

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    ElaIconButton* makeButton(ElaIconType::IconName icon, Capture::Action action, const QString& tooltip);
    QWidget *makeSeparator();
    void toggleMenu();
    void selectItem(int index);
    void choose(Capture::Actions actions);

    Capture::Plan m_plan;
    QPushButton* m_arrow = nullptr;
    QPointer<QWidget> m_menu;
    QList<QPushButton*> m_items;
    int m_current = -1;
};

#endif // SNAPLENS_CAPTURE_TOOLBAR_H
