#ifndef SNAPLENS_OCR_OCR_WINDOW_H
#define SNAPLENS_OCR_OCR_WINDOW_H

#include "ui/ela_widgets.h"

#include <QImage>
#include <QPixmap>
#include <QString>

class QPlainTextEdit;
class QPushButton;
class QLabel;
class QSplitter;
class Settings;
class NotifyManager;
class CaptureOptions;
class ImageInput;

/** @brief 后台识别任务，持有图像与配置快照，不读取界面状态。 */
class OcrWorker : public QObject {
    Q_OBJECT
public:
    explicit OcrWorker(const QImage& image, const QString& ocrLangs,
                       const QString& tessdataDir,
                       QObject* parent = nullptr);

public slots:
    void process();

signals:
    void finished(const QString& text);
    void error(const QString& message);

private:
    QImage  m_image;
    QString m_ocrLangs;
    QString m_tessdataDir;
};

class OcrPage : public QWidget {
    Q_OBJECT
public:
    OcrPage(Settings* settings, NotifyManager* notifyManager, CaptureOptions* options, QWidget* parent);
    bool isBusy() const { return m_busy; }
    ImageInput* input() const { return m_input; }

signals:
    void settingsRequested(const QString& category);

private slots:
    void onResult(const QString& text);
    void onError(const QString& msg);
    void copyResult();

private:
    void startOcr();
    void setBusy(bool busy);

    bool m_busy = false;
    ImageInput* m_input = nullptr;
    QPushButton* m_retry = nullptr;
    Settings*      m_settings = nullptr;
    NotifyManager* m_notifyManager = nullptr;

    QPushButton*   m_copyBtn = nullptr;
    QPlainTextEdit* m_textEdit = nullptr;
    QLabel*        m_statusLabel = nullptr;
    ElaProgressRing* m_progressRing = nullptr;

};

class OcrWindow : public ElaWindow {
    Q_OBJECT
public:
    explicit OcrWindow(const QPixmap& pixmap, Settings* settings,
                       NotifyManager* notifyManager = nullptr, QWidget* parent = nullptr);
    bool isBusy() const { return m_page->isBusy(); }

signals:
    void closed();

protected:
    void closeEvent(QCloseEvent* event) override;

private:
    OcrPage* m_page;
};

#endif // SNAPLENS_OCR_OCR_WINDOW_H
