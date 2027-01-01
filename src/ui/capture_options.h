#pragma once

#include <QObject>

class QAction;
class Settings;

// 主页、图片输入区和托盘共用同一个勾选状态。它独立于设置页尚未保存的编辑。
class CaptureOptions : public QObject
{
    Q_OBJECT
public:
    CaptureOptions(Settings* settings, QObject* parent);
    QAction* hideAction() const { return m_hide; }
    const QString& shortcut() const { return m_shortcut; }
    void refresh();

signals:
    void changed();

private:
    Settings* m_settings;
    QAction* m_hide;
    QString m_shortcut;
};
