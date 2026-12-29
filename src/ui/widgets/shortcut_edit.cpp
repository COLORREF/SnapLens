#include "shortcut_edit.h"
#include "surfaces.h"
#include "ui/theme/metrics.h"
#include "ui/theme/theme.h"
#include <QLineEdit>
#include <QPainter>
#include <QLayout>

namespace SnapUi {

ShortcutEdit::ShortcutEdit(const QString& sequence, QWidget* parent)
    : QKeySequenceEdit(QKeySequence(sequence), parent)
{
    setMaximumSequenceLength(1);
    setClearButtonEnabled(true);
    setToolTip("点击后直接按下想要的组合键");
    setMinimumSize(Dim::ShortcutWidth, Dim::InputHeight);
    layout()->setContentsMargins(8, 2, 8, 2);
    auto* line = findChild<QLineEdit*>();
    line->setFrame(false);
    auto pal = line->palette();
    pal.setColor(QPalette::Base, Qt::transparent);
    line->setPalette(pal);
    bindTheme(this, [this] { update(); });
}

void ShortcutEdit::paintEvent(QPaintEvent*)
{
    QPainter painter(this);
    paintPanel(painter, rect(), Dim::InputRadius, colorSurface(),
               hasFocus() ? colorPrimary() : colorBorder(),
               hasFocus() ? Dim::FocusWidth : Dim::FrameWidth);
}

} // namespace SnapUi
