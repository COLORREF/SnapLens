#include "settings_rows.h"
#include "ui/snapkit.h"
#include "ui/widgets/settings_slider.h"
#include <QComboBox>
#include <QSignalBlocker>
#include <QLineEdit>
#include <cmath>

namespace SnapUi {

void setToggle(ElaToggleSwitch* toggle, bool value)
{
    const QSignalBlocker block(toggle);
    toggle->setIsToggled(value);
}

// 行首图标的兜底推断：按标题关键字选一个语义相近的字形。
// 调用方传入显式图标时以显式为准，因此这里只需要覆盖高频词。
static ElaIconType::IconName iconForTitle(const QString& title)
{
    struct Rule { const char* key; ElaIconType::IconName icon; };
    static const Rule rules[] = {
        {"快捷键",   ElaIconType::Keyboard},
        {"热键",     ElaIconType::Keyboard},
        {"主题",     ElaIconType::CircleHalf},
        {"颜色",     ElaIconType::Palette},
        {"色值",     ElaIconType::Palette},
        {"不透明度", ElaIconType::CircleHalfStroke},
        {"粗细",     ElaIconType::Sliders},
        {"倍率",     ElaIconType::MagnifyingGlassPlus},
        {"大小",     ElaIconType::Expand},
        {"半径",     ElaIconType::Expand},
        {"网格",     ElaIconType::TableCells},
        {"格式",     ElaIconType::FileImage},
        {"目录",     ElaIconType::FolderOpen},
        {"保存",     ElaIconType::FloppyDisk},
        {"语言",     ElaIconType::Language},
        {"模型",     ElaIconType::Robot},
        {"服务商",   ElaIconType::Cloud},
        {"API",      ElaIconType::Cloud},
        {"地址",     ElaIconType::Cloud},
        {"超时",     ElaIconType::ClockRotateLeft},
        {"Token",    ElaIconType::Text},
        {"温度",     ElaIconType::TemperatureArrowUp},
        {"Top P",    ElaIconType::Sliders},
        {"惩罚",     ElaIconType::Sliders},
        {"种子",     ElaIconType::Wand},
        {"提示词",   ElaIconType::Comment},
        {"翻译",     ElaIconType::RightLeft},
        {"目标语言", ElaIconType::Language},
        {"坐标",     ElaIconType::Compass},
        {"光标",     ElaIconType::ArrowPointer},
        {"十字线",   ElaIconType::CircleHalfStroke},
        {"放大镜",   ElaIconType::MagnifyingGlassPlus},
        {"复制",     ElaIconType::Copy},
        {"启动",     ElaIconType::Rocket},
        {"关闭",     ElaIconType::DoorOpen},
        {"通知",     ElaIconType::Bell},
        {"日志",     ElaIconType::ClipboardList},
        {"模式",     ElaIconType::Sliders},
        {"标签",     ElaIconType::Font},
        {"截图",     ElaIconType::CameraViewfinder},
    };
    for (const Rule& r : rules) {
        if (title.contains(QString::fromUtf8(r.key))) return r.icon;
    }
    return ElaIconType::None;
}

static void applyRowIcon(SettingsCard* card, const QString& title,
                         ElaIconType::IconName icon)
{
    if (!card) return;
    card->setIcon(icon != ElaIconType::None ? icon : iconForTitle(title));
}

SettingsCard* row(const QString& title, const QString& description,
                  QWidget* control, QWidget* parent, ElaIconType::IconName icon)
{
    auto* card = new SettingsCard(title, description, parent);
    if (control) card->addControl(control);
    applyRowIcon(card, title, icon);
    return card;
}

SettingsCard* toggleRow(const QString& title, const QString& description,
                        bool checked, ElaToggleSwitch** toggleOut, QWidget* parent,
                        ElaIconType::IconName icon)
{
    auto* card = new SettingsCard(title, description, parent);
    auto* toggle = toggleSwitch(checked, card);
    card->addControl(toggle);
    applyRowIcon(card, title, icon);
    if (toggleOut) *toggleOut = toggle;
    return card;
}

static QWidget* makeSliderControl(int value, int lo, int hi, const QString& suffix,
                                  QSlider** sliderOut, int decimals, double scale)
{
    auto* host = new QWidget();
    auto* layout = new QHBoxLayout(host);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(10);

    auto* slider = new SettingsSlider(host);
    slider->setRange(lo, hi);
    slider->setValue(value);

    auto* readout = new TextLabel(host);
    readout->setTextPixelSize(Dim::Caption);
    readout->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    readout->setFixedWidth(56);
    makeSecondaryText(readout);

    auto format = [readout, suffix, decimals, scale](int raw) {
        const double shown = decimals > 0 ? double(raw) / scale : double(raw);
        readout->setText(QString::number(shown, 'f', decimals) + suffix);
    };
    format(value);
    QObject::connect(slider, &QSlider::valueChanged, host,
                     [format](int raw) { format(raw); });

    layout->addWidget(slider, 1);
    layout->addWidget(readout);
    if (sliderOut) *sliderOut = slider;
    return host;
}

SettingsCard* sliderRow(const QString& title, const QString& description,
                        int value, int lo, int hi, const QString& suffix,
                        QSlider** sliderOut, QWidget* parent, ElaIconType::IconName icon)
{
    auto* card = new SettingsCard(title, description, parent);
    card->setControlStretch(1);
    card->addControl(makeSliderControl(value, lo, hi, suffix, sliderOut, 0, 1.0));
    applyRowIcon(card, title, icon);
    return card;
}

SettingsCard* decimalSliderRow(const QString& title, const QString& description,
                               double value, double lo, double hi, int decimals,
                               const QString& suffix, QSlider** sliderOut, QWidget* parent,
                               ElaIconType::IconName icon)
{
    const int mult = static_cast<int>(std::pow(10.0, decimals));
    auto* card = new SettingsCard(title, description, parent);
    card->setControlStretch(1);
    card->addControl(makeSliderControl(qRound(value * mult),
                                       static_cast<int>(lo * mult),
                                       static_cast<int>(hi * mult),
                                       suffix, sliderOut, decimals,
                                       static_cast<double>(mult)));
    applyRowIcon(card, title, icon);
    return card;
}

SettingsCard* comboRow(const QString& title, const QString& description,
                       const QStringList& items, int currentIndex,
                       QComboBox** comboOut, QWidget* parent, ElaIconType::IconName icon)
{
    auto* card = new SettingsCard(title, description, parent);
    auto* combo = new ElaComboBox(card);
    combo->addItems(items);
    if (currentIndex >= 0 && currentIndex < items.size())
        combo->setCurrentIndex(currentIndex);
    combo->setMinimumWidth(190);
    card->addControl(combo);
    applyRowIcon(card, title, icon);
    if (comboOut) *comboOut = combo;
    return card;
}

SettingsCard* comboRowData(const QString& title, const QString& description,
                           const QList<QPair<QString, QVariant>>& items, int currentIndex,
                           QComboBox** comboOut, QWidget* parent, ElaIconType::IconName icon)
{
    auto* card = new SettingsCard(title, description, parent);
    auto* combo = new ElaComboBox(card);
    for (const auto& item : items)
        combo->addItem(item.first, item.second);
    if (currentIndex >= 0 && currentIndex < items.size())
        combo->setCurrentIndex(currentIndex);
    combo->setMinimumWidth(190);
    card->addControl(combo);
    applyRowIcon(card, title, icon);
    if (comboOut) *comboOut = combo;
    return card;
}

SettingsCard* spinRow(const QString& title, const QString& description,
                      int value, int lo, int hi, int step,
                      const QString& suffix, QSpinBox** spinOut,
                      QWidget* parent, ElaIconType::IconName icon)
{
    auto* card = new SettingsCard(title, description, parent);
    auto* host = new QWidget(card);
    auto* layout = new QHBoxLayout(host);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(8);

    // 用 Ela 自带的 spinbox 以跟随主题；默认固定尺寸，这里放开以便随内容伸缩。
    auto* spin = new ElaSpinBox(host);
    spin->setButtonMode(ElaSpinBoxType::Side);
    spin->setRange(lo, hi);
    spin->setSingleStep(step > 0 ? step : 1);
    spin->setValue(qBound(lo, value, hi));
    // ElaSpinBox 构造时锁死 115x35，这里放开宽度以便显示 6~7 位 token 数。
    spin->setMinimumWidth(160);
    spin->setMaximumWidth(QWIDGETSIZE_MAX);
    spin->setAccelerated(true);
    spin->setGroupSeparatorShown(true);
    layout->addWidget(spin);
    if (!suffix.isEmpty()) {
        auto* unit = new TextLabel(suffix, host);
        unit->setTextPixelSize(Dim::Caption);
        layout->addWidget(unit);
    }
    card->addControl(host);
    applyRowIcon(card, title, icon);
    if (spinOut) *spinOut = spin;
    return card;
}

SettingsCard* pathRow(const QString& title, const QString& description,
                      const QString& value, const QString& placeholder,
                      const QStringList& actionTexts, QWidget* parent,
                      ElaIconType::IconName icon)
{
    auto* card = new SettingsCard(title, description, parent);
    card->setControlStretch(1);
    applyRowIcon(card, title, icon);

    auto* host = new QWidget(card);
    auto* layout = new QHBoxLayout(host);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(8);

    auto* edit = new ElaLineEdit(host);
    edit->setText(value);
    edit->setPlaceholderText(placeholder);
    edit->setMinimumWidth(120);
    edit->setObjectName(QStringLiteral("SnapPathEdit"));
    layout->addWidget(edit, 1);

    for (int i = 0; i < actionTexts.size(); ++i) {
        auto* button = secondaryButton(actionTexts.at(i), host);
        button->setMinimumWidth(56);
        // 用 objectName 记录序号，便于 pathRowButton() 反查。
        button->setObjectName(QStringLiteral("SnapPathButton%1").arg(i));
        layout->addWidget(button);
    }

    card->addControl(host);
    return card;
}

QLineEdit* pathRowEdit(QWidget* card)
{
    if (!card) return nullptr;
    return card->findChild<ElaLineEdit*>(QStringLiteral("SnapPathEdit"));
}

QPushButton* pathRowButton(QWidget* card, int actionIndex)
{
    if (!card) return nullptr;
    return card->findChild<QPushButton*>(
        QStringLiteral("SnapPathButton%1").arg(actionIndex));
}

} // namespace SnapUi
