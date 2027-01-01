#include "pixel_info.h"
#include "selection_renderer.h"
#include "capture/screen_capture.h"
#include "settings.h"
#include <QKeySequence>
#include <QPainter>

namespace Capture {

PixelInfo::PixelInfo(const ScreenShot& shot, const Settings* settings) : m_shot(shot)
{
    if (!settings) return;
    const auto& s = *settings;
    m_coordLabelEnabled       = s.coord_label_enabled;
    m_coordLabelTextColorStr  = s.coord_label_text_color;
    m_coordLabelTextAlpha     = s.coord_label_text_alpha;
    m_coordLabelBgColorStr    = s.coord_label_bg_color;
    m_coordLabelBgAlpha       = s.coord_label_bg_alpha;
    m_colorLabelEnabled       = s.color_label_enabled;
    m_colorLabelTextColorStr  = s.color_label_text_color;
    m_colorLabelTextAlpha     = s.color_label_text_alpha;
    m_colorLabelBgColorStr    = s.color_label_bg_color;
    m_colorLabelBgAlpha       = s.color_label_bg_alpha;
    m_colorFormat             = s.color_format;
    m_copyColorKey            = s.copy_color_key;
    m_colorFormatKey          = s.color_format_key;
    m_colorSwatchEnabled      = s.color_swatch_enabled;
    m_copyHexPrefix           = s.copy_hex_prefix;
    m_copyRgbPrefix           = s.copy_rgb_prefix;
}

void PixelInfo::toggleFormat()
{
    m_colorFormat = m_colorFormat == QStringLiteral("rgb") ? QStringLiteral("hex") : QStringLiteral("rgb");
}

QPoint PixelInfo::samplePixel() const
{
    const QPixmap &pm = m_shot.pixmap;
    return {qBound(0, m_cursorPixel.x(), pm.width() - 1),
            qBound(0, m_cursorPixel.y(), pm.height() - 1)};
}

QString PixelInfo::coordText() const
{
    if (!m_coordLabelEnabled)
        return {};
    const auto pos = m_shot.physicalOrigin().toPoint() + m_cursorPixel;
    return QStringLiteral("坐标：%1, %2").arg(pos.x()).arg(pos.y());
}

QString PixelInfo::colorText() const
{
    if (!m_colorLabelEnabled)
        return {};
    const QColor c = cursorColor();
    return QStringLiteral("色值：%1").arg(formatColorText(c.red(), c.green(), c.blue()));
}

QString PixelInfo::colorShortcutText() const
{
    const QString key = QKeySequence(m_copyColorKey).toString(QKeySequence::NativeText);
    const QString formatKey = m_colorFormatKey == QStringLiteral("Shift") ? m_colorFormatKey
        : QKeySequence(m_colorFormatKey).toString(QKeySequence::NativeText);
    QStringList hints;
    if (!key.isEmpty()) hints << QStringLiteral("按 %1 复制色值").arg(key);
    if (!formatKey.isEmpty()) hints << QStringLiteral("%1 切换格式").arg(formatKey);
    return hints.join(QStringLiteral(" · "));
}

QSizeF PixelInfo::colorLabelSize(const QFontMetrics& metrics, const QString& color) const
{
    if (color.isEmpty()) return {};
    const int rowHeight = metrics.height() + 8;
    return QSizeF(metrics.horizontalAdvance(color) + 12
                      + (m_colorSwatchEnabled ? metrics.height() + 6 : 0), rowHeight);
}

QColor PixelInfo::cursorColor() const
{
    return m_shot.pixmap.toImage().pixelColor(samplePixel());
}

QString PixelInfo::formatColorText(int r, int g, int b) const
{
    if (m_colorFormat == QStringLiteral("rgb"))
        return QStringLiteral("%1, %2, %3").arg(r).arg(g).arg(b);
    else
        return QStringLiteral("#%1%2%3")
            .arg(r, 2, 16, QLatin1Char('0'))
            .arg(g, 2, 16, QLatin1Char('0'))
            .arg(b, 2, 16, QLatin1Char('0'));
}

QString PixelInfo::copyText(QPoint pixel)
{
    setPixel(pixel);
    const auto sample = cursorColor();
    const auto value = formatColorText(sample.red(), sample.green(), sample.blue());
    if (m_colorFormat == QStringLiteral("rgb"))
        return m_copyRgbPrefix ? QStringLiteral("rgb(%1)").arg(value) : value;
    return m_copyHexPrefix ? value : value.mid(1);
}

void PixelInfo::drawInfoLabel(QPainter &painter, QSize viewport, qreal cx, qreal cy, int gap)
{
    QString coord = coordText();
    QString color = colorText();
    if (coord.isEmpty() && color.isEmpty())
        return;

    QFontMetrics metrics = painter.fontMetrics();
    double textH = metrics.height() + 8;
    double coordW = coord.isEmpty() ? 0 : metrics.horizontalAdvance(coord) + 12;
    const QSizeF colorSize = colorLabelSize(metrics, color);
    double colorW = color.isEmpty() ? 0 : qMax(colorSize.width(), qreal(metrics.horizontalAdvance(colorShortcutText()) + 12));
    double labelW = qMax(coordW, colorW);
    double totalH = (coord.isEmpty() ? 0 : textH) + colorSize.height() + (color.isEmpty() ? 0 : textH);

    double x = cx + gap;
    double y = cy + gap;
    if (x + labelW > viewport.width())
        x = cx - labelW - gap;
    if (y + totalH > viewport.height())
        y = cy - totalH - gap;
    x = qBound(0.0, x, viewport.width() - labelW);
    y = qBound(0.0, y, viewport.height() - totalH);

    QPointF coordPos(x, y);
    QPointF colorPos(x, y + (coord.isEmpty() ? 0 : textH));
    drawInfoLabelRects(painter, coord, color,
                       coordPos, colorPos,
                       QSizeF(labelW, textH), QSizeF(labelW, colorSize.height()),
                       colorPos + QPointF(0, colorSize.height()), QSizeF(labelW, textH));
}

void PixelInfo::drawInfoLabelRects(QPainter &painter,
                                     const QString &coord, const QString &color,
                                     QPointF coordPos, QPointF colorPos,
                                     QSizeF coordSize, QSizeF colorSize,
                                     QPointF hintPos, QSizeF hintSize)
{
    if (!coord.isEmpty()) {
        QColor bg(m_coordLabelBgColorStr);
        bg.setAlphaF(m_coordLabelBgAlpha / 100.0);
        painter.fillRect(QRectF(coordPos, coordSize), bg);
        QColor textC(m_coordLabelTextColorStr);
        textC.setAlphaF(m_coordLabelTextAlpha / 100.0);
        painter.setPen(textC);
        painter.drawText(QRectF(coordPos, coordSize),
                         Qt::AlignLeft | Qt::AlignVCenter, coord);
    }
    if (!color.isEmpty()) {
        QColor bg(m_colorLabelBgColorStr);
        bg.setAlphaF(m_colorLabelBgAlpha / 100.0);
        painter.fillRect(QRectF(colorPos, colorSize), bg);
        QColor textC(m_colorLabelTextColorStr);
        textC.setAlphaF(m_colorLabelTextAlpha / 100.0);
        painter.setPen(textC);
        const qreal rowHeight = painter.fontMetrics().height() + 8;
        const qreal swatchSize = painter.fontMetrics().height();
        if (m_colorSwatchEnabled)
            Capture::drawColorSwatch(painter, m_shot.dpr(), colorPos + QPointF(6, 4), swatchSize, cursorColor(), textC);
        const qreal textOffset = m_colorSwatchEnabled ? swatchSize + 12 : 6;
        painter.drawText(QRectF(colorPos.x() + textOffset, colorPos.y(),
                               colorSize.width() - textOffset - 6, rowHeight),
                         Qt::AlignLeft | Qt::AlignVCenter, color);
        painter.fillRect(QRectF(hintPos, hintSize), bg);
        painter.drawText(QRectF(hintPos, hintSize), Qt::AlignCenter, colorShortcutText());
    }
}

} // namespace Capture
