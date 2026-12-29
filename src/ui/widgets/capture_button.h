#pragma once
#include <ElaToolButton.h>

class CaptureOptions;

class CaptureButton : public ElaToolButton
{
    Q_OBJECT
public:
    CaptureButton(CaptureOptions* options, const QString& label, QWidget* parent);

signals:
    void captureRequested();

protected:
    bool hitButton(const QPoint& pos) const override;
    void keyPressEvent(QKeyEvent* event) override;
};
