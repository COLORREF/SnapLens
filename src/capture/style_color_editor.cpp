#include "style_color_editor.h"
#include "ui/widgets/surfaces.h"

#include <QLineEdit>
#include <QMouseEvent>
#include <QPainter>
#include <QToolButton>
#include <functional>

namespace Capture {
void addHueStops(QGradient& gradient)
{
    for (int i = 0; i <= 6; ++i) gradient.setColorAt(i / 6., QColor::fromHsv(i * 60 % 360, 255, 255));
}

class ColorPlane final : public QWidget {
public:
    explicit ColorPlane(QWidget* parent) : QWidget(parent)
    {
        setObjectName("styleColorPlane");
        setAccessibleName("饱和度、亮度和色相");
        setCursor(Qt::CrossCursor);
        setFixedSize(parent->width() - 28, 118);
    }
    std::function<void(QColor)> picked;
    void setColor(QColor c)
    {
        if (c.hue() >= 0) m_hue = c.hue();
        m_saturation = c.saturation();
        m_value = c.value();
        update();
    }
private:
    int m_hue = 0, m_saturation = 0, m_value = 0;
    bool m_hueDrag = false;
    QRect plane() const { return rect().adjusted(5, 5, -5, -29); }
    QRect strip() const { return {5, height() - 17, width() - 10, 10}; }
    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const auto area = plane();
        QLinearGradient saturation(area.topLeft(), area.topRight());
        saturation.setColorAt(0, Qt::white);
        saturation.setColorAt(1, QColor::fromHsv(m_hue, 255, 255));
        QLinearGradient brightness(area.topLeft(), area.bottomLeft());
        brightness.setColorAt(0, Qt::transparent);
        brightness.setColorAt(1, Qt::black);
        QLinearGradient hues(strip().topLeft(), strip().topRight());
        addHueStops(hues);
        p.setPen(Qt::NoPen);
        for (const auto& gradient : {saturation, brightness}) {
            p.setBrush(gradient);
            p.drawRoundedRect(area, 4, 4);
        }
        p.setBrush(hues);
        p.drawRoundedRect(strip(), 5, 5);
        p.setBrush(Qt::NoBrush);
        const QPoint sv(area.left() + qRound((area.width() - 1) * m_saturation / 255.),
                        area.bottom() - qRound((area.height() - 1) * m_value / 255.));
        const int x = strip().left() + qRound((strip().width() - 1) * m_hue / 359.);
        for (int stroke : {3, 2}) {
            p.setPen(QPen(stroke == 3 ? Qt::black : Qt::white, stroke));
            p.drawEllipse(sv, 5, 5);
            p.drawRoundedRect(QRect(x - 3, strip().top() - 2, 6, 14), 2, 2);
        }
    }
    void pick(QPoint point)
    {
        const auto area = plane();
        const qreal x = qBound(0., (point.x() - area.left()) / qreal(area.width() - 1), 1.);
        if (m_hueDrag) {
            m_hue = qRound(x * 359);
        } else {
            m_saturation = qRound(x * 255);
            m_value = qBound(0, qRound(255. * (area.bottom() - point.y()) / (area.height() - 1)), 255);
        }
        picked(QColor::fromHsv(m_hue, m_saturation, m_value).toRgb());
        update();
    }
    void mousePressEvent(QMouseEvent* e) override
    {
        if (e->button() != Qt::LeftButton) return;
        m_hueDrag = e->pos().y() > plane().bottom() + 5;
        pick(e->pos());
    }
    void mouseMoveEvent(QMouseEvent* e) override
    {
        if (e->buttons().testFlag(Qt::LeftButton)) pick(e->pos());
    }
};

namespace {
class ColorAction final : public QToolButton {
public:
    ColorAction(QString label, bool primary, QWidget* parent) : QToolButton(parent), m_primary(primary)
    {
        setText(label);
        setFocusPolicy(Qt::NoFocus);
        setCursor(Qt::PointingHandCursor);
        setAttribute(Qt::WA_Hover);
    }
    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        if (!isEnabled()) p.setOpacity(.45);
        const QColor fill = m_primary ? QColor(131, 211, 252) : QColor(64, 64, 64);
        SnapUi::paintPanel(p, rect(), 5, underMouse() ? fill.lighter(114) : fill, Qt::transparent);
        p.setPen(m_primary ? QColor(16, 41, 56) : Qt::white);
        p.drawText(rect(), Qt::AlignCenter, text());
    }
private:
    bool m_primary;
};
} // namespace

StyleColorEditor::StyleColorEditor(QWidget* parent) : QWidget(parent)
{
    setFixedSize(280, 198);
    m_plane = new ColorPlane(this);
    m_plane->move(14, 32);
    m_hex = new QLineEdit(this);
    m_hex->setObjectName("styleHex");
    m_hex->setAccessibleName("十六进制颜色");
    m_hex->setPlaceholderText("#RRGGBB");
    m_hex->setContextMenuPolicy(Qt::NoContextMenu);
    m_hex->setFrame(false);
    m_hex->setAlignment(Qt::AlignCenter);
    m_hex->setGeometry(44, 157, 91, 28);
    auto pal = m_hex->palette();
    pal.setColor(QPalette::Base, QColor("#414141"));
    pal.setColor(QPalette::Text, Qt::white);
    m_hex->setPalette(pal);
    auto* cancel = new ColorAction("取消", false, this);
    cancel->setGeometry(144, 157, 57, 28);
    m_accept = new ColorAction("确定", true, this);
    m_accept->setObjectName("styleAccept");
    m_accept->setGeometry(207, 157, 59, 28);
    m_plane->picked = [this](QColor c) { setCandidate(c); };
    connect(m_hex, &QLineEdit::textEdited, this, [this](QString text) {
        text = text.trimmed();
        if (text.startsWith('#')) text.remove(0, 1);
        m_candidate = text.size() == 6 ? QColor("#" + text) : QColor();
        m_accept->setEnabled(m_candidate.isValid());
        if (m_candidate.isValid()) m_plane->setColor(m_candidate);
        update();
    });
    connect(m_hex, &QLineEdit::returnPressed, m_accept, &QToolButton::click);
    connect(cancel, &QToolButton::clicked, this, &StyleColorEditor::cancelled);
    connect(m_accept, &QToolButton::clicked, this, [this] { emit accepted(m_candidate); });
}

void StyleColorEditor::begin(QColor color)
{
    setCandidate(color);
    m_plane->setColor(color);
    m_hex->setFocus();
    m_hex->selectAll();
}

void StyleColorEditor::setCandidate(QColor color)
{
    m_candidate = color;
    m_hex->setText(color.name().toUpper());
    m_accept->setEnabled(true);
    update();
}

void StyleColorEditor::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::white);
    p.drawText(QRect(14, 8, width() - 28, 22), Qt::AlignVCenter, "自定义颜色");
    SnapUi::paintPanel(p, {14, 160, 22, 22}, 5, m_candidate.isValid() ? m_candidate : Qt::transparent, QColor("#888888"));
}
} // namespace Capture
