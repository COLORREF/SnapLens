#pragma once

#include <QColor>
#include <QPoint>
#include <QSizeF>
#include <QString>

class QPainter;
class QFontMetrics;
class Settings;
struct ScreenShot;

namespace Capture {

// 坐标使用未裁剪的光标位置。色值、色块和复制共用同一个屏幕采样点。
class PixelInfo {
public:
    PixelInfo(const ScreenShot& shot, const Settings* settings);
    void setPixel(QPoint pixel) { m_cursorPixel = pixel; }
    QPoint samplePixel() const;
    bool colorEnabled() const { return m_colorLabelEnabled; }
    const QString& formatKey() const { return m_colorFormatKey; }
    const QString& copyKey() const { return m_copyColorKey; }
    void toggleFormat();
    QString copyText(QPoint pixel);
    void drawInfoLabel(QPainter &painter, QSize viewport, qreal cx, qreal cy, int gap = 12);
    void drawInfoLabelRects(QPainter &painter,
                            const QString &coord, const QString &color,
                            QPointF coordPos, QPointF colorPos,
                            QSizeF coordSize, QSizeF colorSize,
                            QPointF hintPos, QSizeF hintSize);
    QString coordText() const;
    QString colorText() const;
    QString colorShortcutText() const;
    QSizeF colorLabelSize(const QFontMetrics& metrics, const QString& color) const;
    QColor cursorColor() const;
    QString formatColorText(int r, int g, int b) const;

private:
    const ScreenShot& m_shot;
    QPoint m_cursorPixel;
    // 坐标 / 颜色
    bool   m_coordLabelEnabled = true;
    QString m_coordLabelTextColorStr = QStringLiteral("#FFFFFF");
    int    m_coordLabelTextAlpha = 100;
    QString m_coordLabelBgColorStr = QStringLiteral("#000000");
    int    m_coordLabelBgAlpha = 67;
    bool   m_colorLabelEnabled = true;
    QString m_colorLabelTextColorStr = QStringLiteral("#FFFFFF");
    int    m_colorLabelTextAlpha = 100;
    QString m_colorLabelBgColorStr = QStringLiteral("#000000");
    int    m_colorLabelBgAlpha = 67;
    bool m_colorSwatchEnabled = true;
    QString m_colorFormatKey = QStringLiteral("Shift");
    QString m_colorFormat = QStringLiteral("rgb");
    QString m_copyColorKey = QStringLiteral("C");
    bool   m_copyHexPrefix = true;
    bool   m_copyRgbPrefix = true;
};

} // namespace Capture
