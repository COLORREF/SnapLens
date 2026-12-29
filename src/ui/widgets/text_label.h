#pragma once

#include <QLabel>
#include "ElaWidgetToolsDef.h"

namespace SnapUi {

enum class TextTone { Primary, Secondary, Tertiary, Accent, Error, Hint };

class TextLabel final : public QLabel
{
    Q_OBJECT
public:
    explicit TextLabel(QWidget* parent = nullptr);
    TextLabel(const QString& text, QWidget* parent);
    void setTone(TextTone tone);
    void setTextPixelSize(int size);
    void setElaIcon(ElaIconType::IconName icon);
    int heightForWidth(int width) const override;
    QSize minimumSizeHint() const override;

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    void refreshColors();
    TextTone m_tone = TextTone::Primary;
    ElaIconType::IconName m_icon = ElaIconType::None;
};

/// 把 TextLabel 设为次要文本色（灰色说明文字），并随主题自动更新。
void makeSecondaryText(TextLabel* text);
/// 把 TextLabel 设为三级文本色（更弱的提示文字）。
void makeTertiaryText(TextLabel* text);

// ---------------------------------------------------------------------------
// 文本构件（统一的字号层级）
// ---------------------------------------------------------------------------
TextLabel* pageTitle(const QString& text, QWidget* parent = nullptr);      // 页面大标题
TextLabel* pageSubtitle(const QString& text, QWidget* parent = nullptr);   // 页面副标题
TextLabel* sectionHeader(const QString& text, QWidget* parent = nullptr);  // 分区标题
TextLabel* cardTitle(const QString& text, QWidget* parent = nullptr);      // 卡片标题
TextLabel* detailText(const QString& text, QWidget* parent = nullptr);     // 卡片说明文字
TextLabel* caption(const QString& text, QWidget* parent = nullptr);        // 脚注

/// 字号可调的图标字形（ElaAwesome 字体），用于空状态、卡片图示等。
TextLabel* iconGlyph(ElaIconType::IconName icon, int pixelSize,
                   QWidget* parent = nullptr);

} // namespace SnapUi
