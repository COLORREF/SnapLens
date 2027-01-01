#pragma once

#include "pixel_info.h"
#include "selection_renderer.h"
#include <QParallelAnimationGroup>

namespace Capture {

// 每个屏幕独立维护放大倍数和标签动画。只读取覆盖层传入的光标位置。
class Magnifier final : public QObject {
    Q_OBJECT
public:
    Magnifier(const ScreenShot& shot, PixelInfo& info, const Settings* settings);
    void draw(QPainter& painter, QSize viewport, QPoint pixel);
    void zoom(int delta);

signals:
    void repaintRequested();

private:
    const ScreenShot& m_shot;
    PixelInfo& m_info;
    QSize m_viewport;
    struct MgFrame {
        double zoom = 4.0;
        int    half = 15;
        double dispW = 0, dispH = 0;     // display size in logical px
        double mgX = 0, mgY = 0;         // target position in logical px
        int    srcLeft = 0, srcTop = 0, srcW = 0, srcH = 0;
        int    physCx = 0, physCy = 0;
        bool   isPad = false;
        int    fullLeft = 0, fullTop = 0, fullW = 0, fullH = 0;
        bool   hasLabels = false;
        QString coordText, colorText;
        double zoomLabelH = 0;
    };
    MgFrame prepareMgFrame(qreal cx, qreal cy);
    void drawMgPixels(QPainter &painter, const MgFrame &f);
    void drawMgOverlays(QPainter &painter, const MgFrame &f);
    void drawMgLabels(QPainter &painter, const MgFrame &f);
    void drawZoomLabel(QPainter &painter, double mgX, double mgY, double zoom);

    // ---- 放大镜动画 ----
    void animateLabels(const MgFrame &f);
    void computeLabelTargets(const MgFrame &f, QPainter &painter);
    void applyMgDisplayPos(MgFrame &f);

    // ---- 放大镜动画状态 ----
    QPointF m_mgPos{-1, -1};       // current animated mag position
    QPointF m_coordPos{-1, -1};    // current animated coord label pos
    QPointF m_colorPos{-1, -1};    // current animated color label pos
    QPointF m_hintPos{-1, -1};
    QPointF m_hintTarget;
    QSizeF m_hintSize;
    QPointF m_coordTarget;         // target coord label pos
    QPointF m_colorTarget;         // target color label pos
    QSizeF  m_coordSize;           // coord label size
    QSizeF  m_colorSize;           // color label size
    int     m_mgSideX = 0;         // previous mag side X (±1)
    int     m_mgSideY = 0;         // previous mag side Y (±1)
    bool    m_labelNeedsAnim = false; // zoom-change → animate labels
    bool    m_flipAnim = false;       // side-flip → animate mag+labels
    QParallelAnimationGroup m_animation;

    // 放大镜
    bool   m_magnifierEnabled = true;
    double m_magnifierZoom = 4.0;
    int    m_magnifierSize = 15;
    bool   m_magnifierWheelZoom = true;
    Capture::CrosshairStyle m_magnifierCross{QColor(220, 20, 20), false, 1};
    bool   m_gridEnabled = true;
    QString m_gridColorStr = QStringLiteral("#FFFFFF");
    int    m_gridAlpha = 8;
    QString m_edgeMode = QStringLiteral("pad");
    QString m_edgeColorStr = QStringLiteral("#000000");
    bool   m_zoomLabelEnabled = true;
    QString m_zoomLabelTextColorStr = QStringLiteral("#FFFFFF");
    int    m_zoomLabelTextAlpha = 100;
    QString m_zoomLabelBgColorStr = QStringLiteral("#000000");
    int    m_zoomLabelBgAlpha = 67;
};

} // namespace Capture
