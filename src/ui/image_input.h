#pragma once

#include "snapkit.h"
#include <QPixmap>

class CaptureOptions;
class QStackedWidget;
class ZoomableView;

// 两个工具共享选图和预览。导入只在本地解码，不触发网络请求。
class ImageInput : public SnapUi::PanelCard
{
    Q_OBJECT
public:
    explicit ImageInput(CaptureOptions* options, QWidget* parent);
    bool loadFile(const QString& path);
    void setImage(const QPixmap& image);
    const QPixmap& image() const { return m_image; }
    void setBusy(bool busy);

signals:
    void captureRequested(ImageInput* target);
    void imageChanged();

protected:
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dropEvent(QDropEvent* event) override;

private:
    QPixmap m_image;
    QStackedWidget* m_stack;
    ZoomableView* m_preview;
    QWidget* m_actions = nullptr;
};
