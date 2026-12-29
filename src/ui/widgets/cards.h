#pragma once

#include "ui/ela_widgets.h"
#include "ui/theme/metrics.h"
#include "text_label.h"
#include <QBoxLayout>

namespace SnapUi {

/// 通用圆角容器（跟随主题的描边 + 半透明底色），用于工作区、分组框。
class Card : public QFrame
{
    Q_OBJECT
public:
    explicit Card(QWidget* parent = nullptr);
    void setRadius(int radius);

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    int m_radius = Dim::CardRadius;
};

/// 单条设置行：左侧标题/说明，右侧控件。对应 WinUI3 SettingsCard。
class SettingsCard : public ElaScrollPageArea
{
    Q_OBJECT
public:
    explicit SettingsCard(const QString& title, const QString& description = {},
                          QWidget* parent = nullptr);

    /// 行首图标（WinUI3 SettingsCard 的 leading glyph 槽位）。
    void setIcon(ElaIconType::IconName icon);

    /// 在行右侧追加一个控件。
    void addControl(QWidget* control);
    /// 在行右侧追加一组控件（依次排布）。
    void addControls(const QList<QWidget*>& controls);
    /// 行右侧改为放置一个布局（例如「输入框 + 浏览按钮」）。
    void addControlLayout(QLayout* layout);
    /// 让右侧控件占据剩余宽度（用于需要拉伸的输入框、下拉框）。
    void setControlStretch(int stretch);
    /// 允许说明文字换行，行高随之自适应。
    void setTall(bool tall);

    QHBoxLayout* rowLayout() const { return m_row; }
    QSize minimumSizeHint() const override;

protected:
    void resizeEvent(QResizeEvent* event) override;
    /// 自绘卡片底与描边（不沿用 ElaScrollPageArea 的半透明叠色）。
    void paintEvent(QPaintEvent* event) override;

private:
    /// 主开关关闭（整行禁用）时同步弱化标题与说明文字。

    QHBoxLayout* m_row = nullptr;
    QWidget*     m_iconHost = nullptr;
    TextLabel*     m_icon = nullptr;
    QWidget*     m_labelHost = nullptr;
    QWidget*     m_headerHost = nullptr;
    bool m_stacked = false;
    int m_controlStretch = 0;
    QWidget*     m_controlHost = nullptr;
    QHBoxLayout* m_controlLayout = nullptr;
    QSpacerItem* m_spacer = nullptr;
    TextLabel*     m_titleText = nullptr;
    TextLabel*     m_descText = nullptr;
};

/// 带标题的内容卡片：标题行（可放右侧按钮）+ 内容区。
class PanelCard : public Card
{
    Q_OBJECT
public:
    explicit PanelCard(const QString& title, const QString& description = {},
                       QWidget* parent = nullptr);

    /// 设置主内容（通常是编辑器、列表、图像视图）。
    void setContent(QWidget* content, int stretch = 1);
    /// 在标题行右侧追加控件（工具按钮等）。
    void addHeaderWidget(QWidget* widget);
    /// 内容区内追加自定义控件（在 setContent 之前调用）。
    void addContentWidget(QWidget* widget, int stretch = 0);

    QVBoxLayout* bodyLayout() const { return m_body; }

private:
    QVBoxLayout* m_body = nullptr;
    QHBoxLayout* m_headerRow = nullptr;
};

} // namespace SnapUi
