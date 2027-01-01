#include "translation_image_card.h"
#include "ui/image_input.h"
#include "ui/snapkit.h"
#include "ui/widgets/translation_edit.h"
#include "ui/zoomable_view.h"
#include <QClipboard>
#include <QGuiApplication>
#include <QPainter>
#include <QSignalBlocker>

using namespace SnapUi;

namespace {
// 即使截图是纯白或透明的，也保留完整的预览命中区域和焦点边框。
class ThumbnailButton final : public QToolButton
{
public:
    using QToolButton::QToolButton;

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter painter(this);
        const bool active = underMouse() || hasFocus();
        paintPanel(painter, rect(), Dim::CardRadius, colorRail(),
                   active ? colorPrimary() : colorBorder(), active ? 2 : 1);
        icon().paint(&painter, rect().adjusted(4, 4, -4, -4), Qt::AlignCenter);
    }
};
} // namespace

TranslationImageCard::TranslationImageCard(const QPixmap& source, ImageInput* images, QWidget* parent)
    : Card(parent), m_image(source)
{
    m_layout = new QBoxLayout(QBoxLayout::TopToBottom, this);
    m_layout->setContentsMargins(8, 7, 8, 7);
    m_layout->setSpacing(6);
    auto* row = new QHBoxLayout();
    row->setSpacing(4);
    auto* thumbnail = new ThumbnailButton(this);
    thumbnail->setObjectName("translationThumbnail");
    thumbnail->setFixedSize(84, 54);
    thumbnail->setFocusPolicy(Qt::StrongFocus);
    thumbnail->setAccessibleName("预览原图");
    thumbnail->setToolTip("点击查看完整图片");
    thumbnail->setCursor(Qt::PointingHandCursor);
    thumbnail->setIcon(QIcon(m_image));
    connect(thumbnail, &QToolButton::clicked, this, [this] { showImageViewer(m_image, this); });
    row->addWidget(thumbnail);
    auto* meta = new QVBoxLayout();
    meta->setSpacing(2);
    m_number = detailText({}, this);
    meta->addWidget(m_number);
    auto* size = caption(QString("%1 × %2").arg(m_image.width()).arg(m_image.height()), this);
    meta->addWidget(size);
    row->addLayout(meta, 1);
    if (!images->isScreenshot()) {
        m_up = actionIcon(ElaIconType::ArrowUp, "前移图片", this);
        m_down = actionIcon(ElaIconType::ArrowDown, "后移图片", this);
        m_remove = actionIcon(ElaIconType::Xmark, "移除图片", this);
        m_up->setObjectName("moveImageUp");
        m_down->setObjectName("moveImageDown");
        m_remove->setObjectName("removeTranslationImage");
        row->addWidget(m_up);
        row->addWidget(m_down);
        row->addWidget(m_remove);
        connect(m_up, &QToolButton::clicked, this, [this] { emit moveRequested(-1); });
        connect(m_down, &QToolButton::clicked, this, [this] { emit moveRequested(1); });
        connect(m_remove, &QToolButton::clicked, this, &TranslationImageCard::removeRequested);
    }
    m_layout->addLayout(row);

    m_panel = new QWidget(this);
    auto* group = new QVBoxLayout(m_panel);
    group->setContentsMargins(0, 0, 0, 0);
    group->setSpacing(1);
    auto* tools = new QHBoxLayout();
    tools->setSpacing(3);
    tools->addWidget(caption("OCR 原文 · 可编辑", m_panel), 1);
    m_retry = actionIcon(ElaIconType::ArrowRotateRight, "重新识别", m_panel);
    m_copy = actionIcon(ElaIconType::Copy, "复制 OCR 原文", m_panel);
    m_copy->setEnabled(false);
    tools->addWidget(m_retry);
    tools->addWidget(m_copy);
    group->addLayout(tools);
    m_ocr = new TranslationEdit(images, m_panel);
    m_ocr->setObjectName("translationOcrText");
    m_ocr->setSection(true, false);
    group->addWidget(m_ocr);
    m_layout->addWidget(m_panel, 1);
    connect(m_ocr, &TranslationEdit::activated, this, &TranslationImageCard::activated);
    connect(m_ocr, &QTextEdit::textChanged, this, [this] {
        m_copy->setEnabled(!m_ocr->document()->isEmpty());
        emit ocrEdited(m_ocr->toPlainText());
    });
    connect(m_copy, &QToolButton::clicked, this, [this] {
        QGuiApplication::clipboard()->setText(m_ocr->toPlainText());
        ElaMessageBar::success(ElaMessageBarType::TopRight, "已复制", "OCR 原文已复制", 1600, this);
    });
    connect(m_retry, &QToolButton::clicked, this, &TranslationImageCard::retryRequested);
}

QWidget* TranslationImageCard::focusEditor() const { return m_ocr; }

void TranslationImageCard::setLabel(const QString& label)
{
    m_number->setText(label);
    m_ocr->setAccessibleName(label + "的 OCR 原文");
}

void TranslationImageCard::setBottomLayout(bool bottom)
{
    m_layout->setDirection(bottom ? QBoxLayout::LeftToRight : QBoxLayout::TopToBottom);
}

void TranslationImageCard::setMoveEnabled(bool up, bool down)
{
    if (!m_up) return;
    m_up->setEnabled(up);
    m_down->setEnabled(down);
}

void TranslationImageCard::setOcrVisible(bool visible) { m_panel->setVisible(visible); }

void TranslationImageCard::updateControls(bool busy, bool pending)
{
    if (m_remove) m_remove->setEnabled(!busy);
    m_retry->setEnabled(!busy && !pending);
    m_ocr->setReadOnly(busy || pending);
}

void TranslationImageCard::showQueued(bool ready)
{
    m_retry->setToolTip(ready ? "重新识别" : "配置 OCR 语言包");
    m_retry->setAccessibleName(m_retry->toolTip());
    m_ocr->setPlaceholderText(ready ? "等待本地识别…" :
        "缺少 OCR 语言包，点击刷新按钮配置，或手动输入原文。");
}

void TranslationImageCard::showRecognizing()
{
    m_ocr->setPlaceholderText("正在本地识别…");
}

void TranslationImageCard::showResult(const QString& text, const QString& error)
{
    if (!error.isEmpty()) {
        m_ocr->setPlaceholderText(error + "，可手动输入或重新识别。");
        return;
    }
    const QSignalBlocker block(m_ocr);
    m_ocr->setPlainText(text);
    m_copy->setEnabled(!m_ocr->document()->isEmpty());
    m_ocr->setPlaceholderText("输入识别到的原文…");
}
