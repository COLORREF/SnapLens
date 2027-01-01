#include "style_preview.h"
#include "rendering/image_filter.h"

#include <QPainter>
#include <cmath>

namespace Capture {
namespace {
QImage sampleImage(QSize pixels)
{
    QImage image(pixels, QImage::Format_RGB32);
    image.fill(QColor("#e6f2fa"));
    QPainter p(&image);
    p.setRenderHint(QPainter::TextAntialiasing);
    p.setPen(QColor("#18344c"));
    const int size = qMin(qRound(pixels.width() * .277), qRound(pixels.height() * .66));
    QFont font("Microsoft YaHei UI");
    font.setPixelSize(size);
    font.setWeight(QFont::DemiBold);
    p.setFont(font);
    const int left = (pixels.width() - qRound(3.2 * size)) / 2;
    const QRect words(left, 0, 2 * size, pixels.height());
    p.drawText(words, Qt::AlignCenter | Qt::TextDontClip, QStringLiteral("你好"));

    font.setFamily("Segoe UI Emoji");
    font.setWeight(QFont::Normal);
    p.setFont(font);
    const QRect face(left + qRound(2.1 * size), 0, qRound(1.1 * size), pixels.height());
    p.drawText(face, Qt::AlignCenter | Qt::TextDontClip, QStringLiteral("🥰"));
    return image;
}
} // namespace

QPainterPath previewStroke(const QRectF& area, qreal width)
{
    const auto center = area.center();
    const qreal span = area.width() / 2. - width / 2. - 4;
    const qreal bend = qMin(33., qMax(0., (area.height() - width - 2) * 1.6));
    QPainterPath stroke(center - QPointF(span, 0));
    stroke.cubicTo(center - QPointF(.4 * span, bend), center + QPointF(.4 * span, bend), center + QPointF(span, 0));
    return stroke;
}

FilterPreview::FilterPreview(QWidget* parent) : QWidget(parent)
{
    setObjectName("styleFilterPreview");
    setAttribute(Qt::WA_TransparentForMouseEvents);
    setAccessibleName("左侧原图，右侧为滤镜效果");
}

void FilterPreview::setFilter(Tool tool, int strength, int brushWidth)
{
    if (m_tool == tool && m_strength == strength && m_brushWidth == brushWidth) return;
    if (m_tool != tool || m_strength != strength) m_result = {};
    if (bool(m_brushWidth) != bool(brushWidth))
        setAccessibleName(brushWidth ? "原图上仅 S 形笔迹内显示滤镜效果" : "左侧原图，右侧为滤镜效果");
    m_tool = tool;
    m_strength = strength;
    m_brushWidth = brushWidth;
    update();
}

void FilterPreview::paintEvent(QPaintEvent*)
{
    const int w = m_brushWidth ? width() / 2 : (width() - 20) / 2;
    const qreal scale = devicePixelRatioF();
    const auto pixels = QSize(w, height()) * scale;
    if (m_source.size() != pixels || m_scale != scale) {
        m_scale = scale;
        m_source = sampleImage(pixels);
        m_result = {};
    }
    if (m_result.isNull()) {
        m_result = QImage(pixels, QImage::Format_RGB32);
        QPainter filter(&m_result);
        drawImageFilter(filter, m_source, m_result.rect(), m_tool, qMax(1, qRound(m_strength * scale)));
    }

    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    if (m_brushWidth) {
        // 两层使用同一原点和缩放，只有 S 形笔迹覆盖的像素显示滤镜结果。
        const auto transform = QTransform::fromScale(qreal(w) / pixels.width(), qreal(height()) / pixels.height());
        QBrush original(m_source), filtered(m_result);
        original.setTransform(transform);
        filtered.setTransform(transform);
        QPainterPath background;
        background.addRoundedRect(rect(), 5., 5.);
        p.fillPath(background, original);

        // 笔宽可达 160 px。小笔保留实际直径，粗笔压缩显示，为弯曲和圆头留出空间。
        const qreal ratio = qreal(m_brushWidth) / BrushWidthRange.maximum;
        const qreal diameter = qMin(qreal(m_brushWidth), height() * .65 * std::sqrt(ratio));
        p.setPen(QPen(filtered, diameter, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawPath(previewStroke(rect(), diameter));
        return;
    }
    QPainterPath clip;
    const QRect left(0, 0, w, height()), right(width() - w, 0, w, height());
    clip.addRoundedRect(left, 5., 5.);
    clip.addRoundedRect(right, 5., 5.);
    p.setClipPath(clip);
    p.drawImage(left, m_source);
    p.drawImage(right, m_result);
    p.setClipping(false);
    p.translate(width() / 2., height() / 2.);
    p.setPen(QPen(QColor("#b8b8be"), 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.drawLine(QPointF(-5., 0.), QPointF(5., 0.));
    const QPointF tip[]{{1., -4.}, {5., 0.}, {1., 4.}};
    p.drawPolyline(tip, 3);
}

} // namespace Capture
