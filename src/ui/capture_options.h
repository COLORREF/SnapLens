#pragma once

#include <ElaToolButton.h>

class QAction;
class Settings;

// 主页、图片输入区和托盘共用同一个勾选状态。它独立于设置页尚未保存的编辑。
class CaptureOptions : public QObject
{
    Q_OBJECT
public:
    CaptureOptions(Settings* settings, QObject* parent);
    QAction* hideAction() const { return m_hide; }
    QString shortcut() const;
    void refresh();

signals:
    void changed();

private:
    Settings* m_settings;
    QAction* m_hide;
};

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
