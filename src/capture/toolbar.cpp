#include "toolbar.h"
#include "edit_bar.h"
#include <QLabel>
#include <QMouseEvent>

#include "ui/widgets/surfaces.h"
#include "ui/theme/theme.h"
#include "ui/theme/metrics.h"
#include <QGraphicsOpacityEffect>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QPainter>
#include <QPushButton>
#include <QToolButton>
#include <QVBoxLayout>
#include <functional>

using Capture::Action;
using Capture::Actions;
using Capture::Tool;

namespace {

// 两块独立的命中区域共用圆角外轮廓。拖出主按钮松开时不会误触发菜单。
class SplitButton final : public QPushButton
{
public:
    SplitButton(const QString& label, bool arrow, QWidget* parent)
        : QPushButton(label, parent), m_arrow(arrow)
    {
        setFocusPolicy(Qt::NoFocus);
        setCursor(Qt::PointingHandCursor);
        setAttribute(Qt::WA_Hover);
        auto f = font();
        f.setPixelSize(14);
        f.setWeight(QFont::Medium);
        setFont(f);
        setFixedSize(arrow ? 32 : fontMetrics().horizontalAdvance(label) + 26, SnapUi::Dim::ToolbarButton);
        setCheckable(arrow);
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        const QColor fill = isDown() || isChecked() ? QColor(97, 190, 237)
                          : underMouse() ? QColor(157, 223, 255) : QColor(131, 211, 252);
        painter.setBrush(fill);
        painter.setPen(Qt::NoPen);
        painter.drawRoundedRect(rect().adjusted(m_arrow ? -6 : 0, 0, m_arrow ? 0 : 6, 0), 5, 5);
        if (!m_arrow) {
            painter.setPen(QColor(12, 40, 55));
            painter.drawText(rect(), Qt::AlignCenter, text());
            return;
        }
        painter.fillRect(0, 7, 1, height() - 14, QColor(0, 45, 73, 62));
        painter.translate(width() / 2.0, height() / 2.0);
        if (isChecked()) painter.rotate(180);
        painter.setPen(QPen(QColor(12, 40, 55), 1.45, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        const QPointF chevron[] = {{-4, -2}, {0, 2}, {4, -2}};
        painter.drawPolyline(chevron, 3);
    }
private:
    bool m_arrow;
};

class MenuItem final : public QPushButton
{
public:
    MenuItem(ElaIconType::IconName icon, const QString& label, const QString& keys, QWidget* parent,
             Tool effect = Tool::Select)
        : QPushButton(label, parent), m_icon(icon), m_keys(keys), m_effect(effect)
    {
        auto f = font();
        f.setPixelSize(14);
        setFont(f);
        setFixedHeight(36);
        setMinimumWidth((effect == Tool::Select ? 70 : 92) + fontMetrics().horizontalAdvance(label)
                        + fontMetrics().horizontalAdvance(keys));
        setAccessibleName(label);
        setAccessibleDescription(keys);
        setCheckable(true);
        setFocusPolicy(Qt::NoFocus);
        setMouseTracking(true);
        setCursor(Qt::PointingHandCursor);
    }
    std::function<void()> hovered;
    Tool effect() const { return m_effect; }
    bool currentEffect = false;
protected:
    void mouseMoveEvent(QMouseEvent* event) override
    {
        if (hovered) hovered();
        QPushButton::mouseMoveEvent(event);
    }
    void paintEvent(QPaintEvent*) override
    {
        QPainter painter(this);
        if (isChecked() || isDown())
            SnapUi::paintPanel(painter, rect(), 5, SnapUi::OverlayColor::hover, Qt::transparent);
        painter.setPen(Qt::white);
        if (m_effect == Tool::Select) {
            QFont iconFont("ElaAwesome");
            iconFont.setPixelSize(16);
            painter.setFont(iconFont);
            painter.drawText(QRect(5, 0, 28, height()), Qt::AlignCenter, QChar(ushort(m_icon)));
        } else {
            Capture::drawEffectIcon(painter, m_effect, {39, 18}, Qt::white);
            if (currentEffect) {
                painter.setRenderHint(QPainter::Antialiasing);
                painter.setPen(QPen(QColor(131, 211, 252), 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
                const QPointF check[] = {{9, 18}, {13, 22}, {21, 14}};
                painter.drawPolyline(check, 3);
                painter.setPen(Qt::white);
            }
        }
        painter.setFont(font());
        painter.drawText(rect().adjusted(m_effect == Tool::Select ? 39 : 58, 0, 0, 0),
                         Qt::AlignLeft | Qt::AlignVCenter, text());
        painter.setPen(QColor(196, 196, 196));
        painter.drawText(rect().adjusted(0, 0, -12, 0), Qt::AlignRight | Qt::AlignVCenter, m_keys);
    }
private:
    ElaIconType::IconName m_icon;
    QString m_keys;
    Tool m_effect;
};

} // namespace

// 两类菜单都挂在截图覆盖层上，沿用同一套定位和键盘导航，不抢占系统焦点。
class SnipToolbar::MenuPanel final : public QWidget
{
public:
    explicit MenuPanel(SnipToolbar* bar) : QWidget(bar->parentWidget())
    {
        setAttribute(Qt::WA_NoMousePropagation);
        setCursor(Qt::ArrowCursor);
        connect(bar, &QObject::destroyed, this, &QObject::deleteLater);
        auto* list = new QVBoxLayout(this);
        list->setContentsMargins(5, 5, 5, 5);
        list->setSpacing(2);
    }

    void add(MenuItem* item)
    {
        item->hovered = [this, index = int(m_items.size())] { selectItem(index); };
        layout()->addWidget(item);
        m_items.append(item);
    }

    void open(SnipToolbar* bar, Tool effect = Tool::Select)
    {
        adjustSize();
        const auto area = parentWidget()->rect().adjusted(4, 4, -4, -4);
        const auto* arrow = bar->editBar()->effectArrow();
        const int left = effect == Tool::Select ? bar->x()
            : arrow->mapTo(parentWidget(), arrow->rect().center()).x() - width() / 2;
        const int below = bar->y() + bar->height() + 4;
        const int top = below + height() <= area.bottom() + 1 ? below : bar->y() - height() - 4;
        move(qBound(area.left(), left, qMax(area.left(), area.right() + 1 - width())),
             qMax(area.top(), top));
        int index = 0;
        for (int i = 0; i < m_items.size(); ++i) {
            auto* item = m_items[i];
            item->currentEffect = effect != Tool::Select && item->effect() == effect;
            if (item->currentEffect) index = i;
        }
        selectItem(index);
        show();
        raise();
    }

    bool handleKey(int key)
    {
        if (key == Qt::Key_Up || key == Qt::Key_Down) {
            const int count = int(m_items.size());
            selectItem((m_current + count + (key == Qt::Key_Down ? 1 : -1)) % count);
            return true;
        }
        if (key == Qt::Key_Return || key == Qt::Key_Enter || key == Qt::Key_Space) {
            m_items[m_current]->click();
            return true;
        }
        return false;
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter painter(this);
        SnapUi::paintPanel(painter, rect(), 8, QColor(40, 40, 40, 254), SnapUi::OverlayColor::border);
    }

private:
    void selectItem(int index)
    {
        if (m_current >= 0) m_items[m_current]->setChecked(false);
        m_current = index;
        m_items[index]->setChecked(true);
    }
    QList<MenuItem*> m_items;
    int m_current = -1;
};

SnipToolbar::SnipToolbar(double opacity, QWidget* parent, Capture::Plan plan)
    : QWidget(parent), m_plan(plan)
{
    setAttribute(Qt::WA_TranslucentBackground);
    if (opacity < 1.0) {
        auto* effect = new QGraphicsOpacityEffect(this);
        effect->setOpacity(qBound(0.1, opacity, 1.0));
        setGraphicsEffect(effect);
    }

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(5, 5, 6, 5);
    root->setSpacing(2);
    auto* layout = new QHBoxLayout;
    root->addLayout(layout);
    layout->setSpacing(2);
    auto* grip = new QLabel(QChar(ushort(ElaIconType::GripDotsVertical)), this);
    QFont icons("ElaAwesome");
    icons.setPixelSize(15);
    grip->setFont(icons);
    grip->setAlignment(Qt::AlignCenter);
    grip->setFixedWidth(15);
    auto palette = grip->palette();
    palette.setColor(QPalette::WindowText, QColor(177, 182, 191));
    grip->setPalette(palette);
    grip->setToolTip("拖动工具栏");
    grip->setCursor(Qt::SizeAllCursor);
    layout->addWidget(grip);
    auto* split = new QHBoxLayout;
    split->setSpacing(0);
    auto* confirm = new SplitButton(plan.description(" + "), false, this);
    confirm->setObjectName("confirmCapture");
    confirm->setAccessibleName(plan.description());
    confirm->setToolTip(plan.description() + "（Enter 或双击）");
    connect(confirm, &QPushButton::clicked, this, [this] { choose(m_plan.confirm); });
    split->addWidget(confirm);
    m_arrow = new SplitButton({}, true, this);
    m_arrow->setObjectName("captureMenuArrow");
    m_arrow->setAccessibleName("更多截图操作");
    m_arrow->setToolTip("仅本次使用其他操作（Alt+↓）");
    connect(m_arrow, &QPushButton::clicked, this, [this] { toggleMenu(false); });
    split->addWidget(m_arrow);
    layout->addLayout(split);
    layout->addWidget(makeSeparator());
    m_edit = new Capture::EditBar(this);
    connect(m_edit->effectArrow(), &QToolButton::clicked, this, [this] { toggleMenu(true); });
    connect(m_edit, &Capture::EditBar::styleOpening, this, &SnipToolbar::dismissMenu);
    m_edit->addControls(layout);
    root->addWidget(m_edit);
    layout->addStretch();
    layout->addWidget(makeSeparator());

    if (!plan.confirm.testFlag(Action::Copy))
        layout->addWidget(makeButton(ElaIconType::Copy, Action::Copy, "仅复制到剪贴板（Ctrl+C）"));
    if (!plan.confirm.testFlag(Action::Save))
        layout->addWidget(makeButton(ElaIconType::FloppyDisk, Action::Save, "仅保存到默认目录（Ctrl+S）"));
    layout->addWidget(makeButton(ElaIconType::Thumbtack, Action::Pin, "钉图置顶"));
    layout->addWidget(makeButton(ElaIconType::Language, Action::Translate, "在独立窗口翻译截图"));
    layout->addWidget(makeButton(ElaIconType::Text, Action::Ocr, "在独立窗口识别文字（OCR）"));
    layout->addWidget(makeSeparator());
    layout->addWidget(makeButton(ElaIconType::Xmark, Action::Cancel, "取消截图（Esc）"));
}

void SnipToolbar::showAtSelection(const QRect& area)
{
    // 颜色、字号等内容变化不影响布局。拖动标注期间工具栏会隐藏，松手时仍需恢复。
    const bool expanded = m_edit->expanded();
    if (!isHidden() && m_lastSelection == area && m_wasExpanded == expanded) return;
    m_lastSelection = area;
    m_wasExpanded = expanded;

    show();
    layout()->activate();
    resize(sizeHint());
    const int right = qMax(4, parentWidget()->width() - width() - 4);
    const int bottom = qMax(4, parentWidget()->height() - height() - 4);
    QPoint target = pos();
    if (!m_manuallyPlaced) {
        target = QPoint(area.right() - width() + 1, area.bottom() + 10);
        if (target.y() > bottom) target.setY(area.top() - height() - 10);
        if (target.y() < 4) target.setY(area.bottom() - height() - 8);
    }
    move(qBound(4, target.x(), right), qBound(4, target.y(), bottom));
    raise();
    m_edit->positionStyle(area);
}

void SnipToolbar::mousePressEvent(QMouseEvent* event)
{
    if (event->button() != Qt::LeftButton || !parentWidget()) return;
    dismissMenu();
    m_moving = true;
    m_offset = event->globalPosition().toPoint() - mapToGlobal(QPoint());
}

void SnipToolbar::mouseMoveEvent(QMouseEvent* event)
{
    if (!m_moving) return;
    const QPoint pos = parentWidget()->mapFromGlobal(event->globalPosition().toPoint() - m_offset);
    move(qBound(0, pos.x(), qMax(0, parentWidget()->width() - width())),
         qBound(0, pos.y(), qMax(0, parentWidget()->height() - height())));
    m_manuallyPlaced = true;
}

void SnipToolbar::mouseReleaseEvent(QMouseEvent*)
{
    m_moving = false;
}

void SnipToolbar::choose(Actions actions)
{
    dismissMenu();
    emit actionChosen(actions);
}

void SnipToolbar::toggleMenu(bool effects)
{
    auto* menu = effects ? m_effectMenu.data() : m_menu.data();
    const bool open = menu && menu->isVisible();
    dismissMenu();
    if (open || !parentWidget()) return;
    if (effects) {
        if (!m_effectMenu) {
            m_effectMenu = new MenuPanel(this);
            m_effectMenu->setObjectName("captureEffectMenu");
            for (const auto& def : Capture::annotationTools) {
                if (!def.isEffect()) continue;
                auto* item = new MenuItem(def.icon, def.label, def.shortcut(), m_effectMenu, def.tool);
                item->setObjectName(def.menuName);
                connect(item, &QPushButton::clicked, this, [this, tool = def.tool] {
                    dismissMenu();
                    m_edit->activate(tool);
                });
                m_effectMenu->add(item);
            }
        }
        m_effectMenu->open(this, m_edit->effect());
        m_edit->effectArrow()->setChecked(true);
        return;
    }
    if (!m_menu) {
        m_menu = new MenuPanel(this);
        m_menu->setObjectName("captureActionMenu");
        auto add = [&](ElaIconType::IconName icon, const QString& label, const QString& keys, Actions actions) {
            auto* item = new MenuItem(icon, label, keys, m_menu);
            connect(item, &QPushButton::clicked, this, [this, actions] { choose(actions); });
            m_menu->add(item);
        };
        const auto main = m_plan.confirm;
        const auto keys = main == Action::Copy ? "Enter / Ctrl+C" : main == Action::Save ? "Enter / Ctrl+S" : "Enter";
        add(ElaIconType::CameraViewfinder, m_plan.description(), keys, main);
        if (main.testFlag(Action::Pick) && main != Action::Pick)
            add(ElaIconType::ArrowTurnDownLeft, "仅" + m_plan.pageLabel(), {}, Action::Pick);
        if (main != Action::Copy) add(ElaIconType::Copy, "仅复制", "Ctrl+C", Action::Copy);
        if (main != Action::Save) add(ElaIconType::FloppyDisk, "仅保存到默认目录", "Ctrl+S", Action::Save);
        add(ElaIconType::FloppyDiskPen, "另存为…", "Ctrl+Shift+S", Action::SaveAs);
    }
    m_menu->open(this);
    m_arrow->setChecked(true);
}

bool SnipToolbar::dismissMenu()
{
    if (m_edit->dismissStyle()) return true;
    if (m_effectMenu && m_effectMenu->isVisible()) {
        m_effectMenu->hide();
        m_edit->effectArrow()->setChecked(false);
        return true;
    }
    if (!m_menu || !m_menu->isVisible()) return false;
    m_menu->hide();
    m_arrow->setChecked(false);
    return true;
}

bool SnipToolbar::handleMenuKey(QKeyEvent* event)
{
    const auto key = event->key();
    if (key == Qt::Key_Down && event->modifiers() == Qt::AltModifier) {
        if (!event->isAutoRepeat()) toggleMenu(false);
        return true;
    }
    if (m_effectMenu && m_effectMenu->isVisible()) return m_effectMenu->handleKey(key);
    if (m_menu && m_menu->isVisible()) return m_menu->handleKey(key);
    return m_edit->handleStyleKey(event);
}

void SnipToolbar::paintEvent(QPaintEvent*)
{
    QPainter painter(this);
    SnapUi::paintPanel(painter, rect(), SnapUi::Dim::ToolbarRadius,
                       SnapUi::OverlayColor::panel, SnapUi::OverlayColor::border);
}

ElaIconButton* SnipToolbar::makeButton(ElaIconType::IconName icon, Action action, const QString& tooltip)
{
    auto* btn = new ElaIconButton(icon, SnapUi::Dim::ToolbarIcon, SnapUi::Dim::ToolbarButton, SnapUi::Dim::ToolbarButton, this);
    btn->setBorderRadius(6);
    btn->setLightIconColor(Qt::white);
    btn->setDarkIconColor(Qt::white);
    btn->setLightHoverIconColor(Qt::white);
    btn->setDarkHoverIconColor(Qt::white);
    btn->setLightHoverColor(SnapUi::OverlayColor::hover);
    btn->setDarkHoverColor(SnapUi::OverlayColor::hover);
    btn->setToolTip(tooltip);
    btn->setAccessibleName(tooltip);
    btn->setFocusPolicy(Qt::NoFocus);
    btn->setCursor(Qt::PointingHandCursor);
    connect(btn, &QPushButton::clicked, this, [this, action] { choose(action); });
    return btn;
}

QWidget* SnipToolbar::makeSeparator()
{
    auto* line = new SnapUi::Separator(Qt::Vertical, this, SnapUi::OverlayColor::separator);
    line->setFixedHeight(22);
    auto* host = new QWidget(this);
    auto* layout = new QHBoxLayout(host);
    layout->setContentsMargins(5, 0, 5, 0);
    layout->setSpacing(0);
    layout->addWidget(line);
    return host;
}
