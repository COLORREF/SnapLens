#ifndef SNAPLENS_CAPTURE_OVERLAY_H
#define SNAPLENS_CAPTURE_OVERLAY_H

#include <QWidget>
#include <QPoint>
#include <QRect>
#include <QRectF>
#include <QPointF>
#include <QSizeF>
#include <QString>
#include "rendering/magnifier.h"

#include "screen_capture.h"
#include "capture_destination.h"
#include "editor.h"
#include "rendering/annotations.h"
#include "rendering/selection_renderer.h"
#include "platform/platform_base.h"

class SnipToolbar;
namespace Capture { class EditorInteraction; class TextInput; }
class Settings;
class ICursorProvider;

class SnipOverlay : public QWidget
{
    Q_OBJECT

public:
    enum State { Idle, Dragging, Selected };

    SnipOverlay(const ScreenShot &shot,
                const QVector<WindowInfo> &windows,
                ICursorProvider *cursorProvider,
                const Settings *settings,
                QWidget *parent = nullptr);

    void setPlan(const Capture::Plan& plan) { m_plan = plan; }
    void setCanRepeat(bool available) { m_canRepeat = available; }
    bool dismissMenu();
    void restoreSelection(const QRect& pixels);
    QRect selectionPixels() const { return m_editor.crop(); }
    QPixmap image() const;
    bool hasPrivacy() const { return m_editor.hasPrivacy(); }
    void clearSelection();
    void syncCursorPosition();

    const ScreenShot& shot() const { return m_shot; }

signals:
    void repeatRequested();
    void selectionStarted(SnipOverlay *overlay);
    void regionSelected(SnipOverlay *overlay, QRect rect);
    void cancelled();
    void actionChosen(Capture::Actions actions);
    void cursorNudged();
    void copyColorRequested(const QString& text);

protected:
    void closeEvent(QCloseEvent* event) override;
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void keyReleaseEvent(QKeyEvent *event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    // ---- 坐标换算 ----
    qreal dpr() const;

    // ---- 状态管理 ----
    void enterSelected(const QRect& logical, const QRect& pixels);
    QRect dragPixels() const;
    void removeToolbar();
    void showToolbar();
    void syncEditor();
    void updateEditCursor();
    bool editPress(QMouseEvent* event);
    void beginText(QPoint point, bool replace);
    void syncText();
    void finishText(bool commit);
    void confirm(Capture::Actions actions);
    void updateHover();

    // ---- 绘制层 ----
    void drawHint(QPainter &painter);
    void drawSizeLabel(QPainter &painter, const QRect &crop, const QRect &cross);
    bool moveCursorWithKey(QKeyEvent* event);

    bool matchCopyColorKey(QKeyEvent* event) const;

    // ---- 数据 ----
    const ScreenShot m_shot;
    Capture::PixelInfo m_info;
    Capture::Magnifier m_magnifier;
    QVector<WindowInfo> m_windows;
    ICursorProvider    *m_cursorProvider = nullptr;

    // ---- 状态 ----
    State  m_state = Idle;
    bool m_canRepeat = false;
    QPointF m_anchor;
    QPoint m_cursorPixel;  // 相对于本屏截图的物理像素，同一帧的所有图层共用
    QRect m_hoverPixels;
    Capture::Plan m_plan;
    Capture::Editor m_editor;
    Capture::SceneCache m_sceneCache;
    Capture::TextInput* m_text = nullptr;
    bool m_selectingText = false;
    int m_cursorBrushWidth = 0;
    SnipToolbar* m_toolbar = nullptr;
    Capture::EditorInteraction* m_interaction = nullptr;

    // ---- 设置（快照） ----
    double m_toolbarOpacity = 1.0;
    // 十字准星
    Capture::CrosshairStyle m_crosshair;
    bool   m_cursorEnabled = false;
    bool m_cursorKeyboardEnabled = true;
    QString m_cursorKeyboardMode = QStringLiteral("arrows");
    bool m_colorShiftPending = false;

    static const int MIN_DRAG = 4;
};

#endif // SNAPLENS_CAPTURE_OVERLAY_H
