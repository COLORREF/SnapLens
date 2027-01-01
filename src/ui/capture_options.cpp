#include "capture_options.h"
#include "snapkit.h"
#include "settings.h"

#include <QAction>
#include <QApplication>
#include <QMessageBox>

using namespace SnapUi;

CaptureOptions::CaptureOptions(Settings* settings, QObject* parent)
    : QObject(parent), m_settings(settings), m_hide(new QAction("截图时隐藏主窗口和结果窗口", this))
{
    m_shortcut = hotkeyText(settings->hotkey);
    m_hide->setObjectName("hideMainOnCapture");
    m_hide->setCheckable(true);
    m_hide->setChecked(settings->hide_main_on_capture);
    connect(m_hide, &QAction::triggered, this, [this](bool checked) {
        const bool previous = m_settings->hide_main_on_capture;
        m_settings->hide_main_on_capture = checked;
        if (!m_settings->save()) {
            m_settings->hide_main_on_capture = previous;
            m_hide->setChecked(previous);
            QMessageBox::warning(QApplication::activeWindow(), "保存失败", "无法保存截图偏好，请检查配置目录权限。");
        }
        emit changed();
    });
}

void CaptureOptions::refresh()
{
    // 菜单项也能即时修改。按上次展示的值同步，不能只比较设置表单保存前后的字段。
    const auto key = hotkeyText(m_settings->hotkey);
    if (m_shortcut == key && m_hide->isChecked() == m_settings->hide_main_on_capture) return;
    m_shortcut = key;
    m_hide->setChecked(m_settings->hide_main_on_capture);
    emit changed();
}
