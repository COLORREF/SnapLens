#pragma once

#include "snapkit.h"
#include "capture/capture_destination.h"
#include <QPixmap>

class CaptureOptions;
class QMimeData;
class QPushButton;

// 截图、文件与剪贴板共用同一个输入目标，不依赖具体的预览控件。
class ImageInput : public QObject
{
    Q_OBJECT
public:
    enum class Mode { Single, Multiple, Screenshot };
    ImageInput(QWidget* host, Mode mode);
    bool isScreenshot() const { return m_mode == Mode::Screenshot; }
    Capture::Destination captureDestination() const;
    QPushButton* createCopyButton(QWidget* parent);
    void chooseFile();
    bool loadFile(const QString& path);
    enum class Payload { Other, Bitmap, LocalFiles, Rejected };
    Payload classify(const QMimeData* data) const;
    bool accepts(const QMimeData* data) const;
    bool importImage(const QMimeData* data);
    void setImage(const QPixmap& image);
    const QPixmap& image() const { return m_image; }
    void setBusy(bool busy);
    bool isBusy() const { return m_busy; }
    void requestCapture();

signals:
    void captureRequested(ImageInput* target);
    void imageChanged();
    void busyChanged(bool busy);

private:
    QWidget* m_host;
    QPixmap m_image;
    const Mode m_mode;
    bool m_busy = false;
};

class ImagePanel : public SnapUi::PanelCard
{
public:
    explicit ImagePanel(CaptureOptions* options, QWidget* parent);
    ImageInput* input() const { return m_input; }

protected:
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dropEvent(QDropEvent* event) override;

private:
    void pasteImage();
    ImageInput* m_input;
};
