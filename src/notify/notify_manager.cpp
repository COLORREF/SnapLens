#include "notify_manager.h"

#include "../settings.h"
#include "../log/log_manager.h"

#include <QSystemTrayIcon>
#include <QApplication>
#include <QVBoxLayout>

#include "ui/snapkit.h"
#include <QDialog>
#include <QWidget>
#include <QScrollArea>
#include <QScrollBar>
#include <QScreen>

// ============================================================================
// NotifyManager 实现
// ============================================================================

void NotifyManager::setSettings(Settings* settings)
{
    m_settings = settings;
}

void NotifyManager::setTray(QSystemTrayIcon* tray)
{
    m_tray = tray;
}

void NotifyManager::setDefaultParent(QWidget* parent)
{
    m_defaultParent = parent;
}

// ============================================================================
// 通道分发
// ============================================================================

void NotifyManager::sendToLog(NotifyLevel level, const QString& title,
                              const QString& message)
{
    QString fullMsg = QStringLiteral("[Notify] %1: %2").arg(title, message);
    switch (level) {
    case NotifyLevel::Info:
        SNAP_LOG_INFO(fullMsg);
        break;
    case NotifyLevel::Warning:
        SNAP_LOG_WARNING(fullMsg);
        break;
    case NotifyLevel::Error:
        SNAP_LOG_ERROR(fullMsg);
        break;
    }
}

void NotifyManager::sendToTray(NotifyLevel level, const QString& title,
                               const QString& message)
{
    if (!m_tray) {
        SNAP_LOG_INFO(QStringLiteral("[Notify][FALLBACK] tray 未绑定，降级为日志: %1: %2")
                      .arg(title, message));
        return;
    }

    QSystemTrayIcon::MessageIcon icon = QSystemTrayIcon::Information;
    switch (level) {
    case NotifyLevel::Info:    icon = QSystemTrayIcon::Information; break;
    case NotifyLevel::Warning: icon = QSystemTrayIcon::Warning;     break;
    case NotifyLevel::Error:   icon = QSystemTrayIcon::Critical;    break;
    }

    m_tray->showMessage(title, message, icon, 3000);
}

// ============================================================================
// 弹窗（全部使用 ElaWidgetTools，不使用 Qt 原生 QMessageBox）
//
// QMessageBox 在本应用里观感割裂：它跟随系统调色板而不是 ElaTheme，
// 在系统深色模式 + 应用浅色主题的组合下会出现「浅色底 + 浅色字」的
// 不可读情况（按钮文字直接看不见）。因此：
//   · 需要用户决策 → ElaContentDialog（WinUI3 ContentDialog 形态，模态 + 遮罩）
//   · 纯提示/警告   → ElaMessageBar（WinUI3 InfoBar 形态，非阻塞）
// ============================================================================

namespace {

/// 取一个可用于承载模态对话框的窗口：显式 parent → 默认 parent → 当前活动窗口。
QWidget* dialogHost(QWidget* explicitParent, QWidget* fallback)
{
    QWidget* host = explicitParent ? explicitParent : fallback;
    if (!host) host = QApplication::activeWindow();
    return host ? host->window() : nullptr;
}

/// 统一构造一个「标题 + 正文 + 取消/确定」的 ContentDialog。
/// 返回 true 表示用户点了右侧主按钮。
bool runContentDialog(QWidget* host, const QString& title, const QString& message,
                      const QString& acceptText, QWidget* details)
{
    if (!host) {
        SNAP_LOG_WARNING("NotifyManager: 没有可用的父窗口，无法弹出确认对话框");
        return false;
    }

    // 使用 ElaContentDialog 承载所有需要用户决策的提示。它自带主题背景、
    // 按钮区和父窗口遮罩，不会显示与应用主题割裂的系统原生标题栏。
    // ElaContentDialog 会在按钮处理结束后以零延迟信号完成收尾，因此放在堆上，
    // 待该事件执行后再释放，避免同步 exec() 返回时析构造成悬空回调。
    auto* dialog = new ElaContentDialog(host);
    dialog->setObjectName(QStringLiteral("confirmContentDialog"));
    dialog->setWindowTitle(title);
    dialog->setLeftButtonText(QStringLiteral("取消"));
    dialog->setMiddleButtonText(QString());
    dialog->setRightButtonText(acceptText);

    // ElaContentDialog 固定提供三个按钮；二选一确认框隐藏中间按钮。
    for (auto* button : dialog->findChildren<ElaPushButton*>()) {
        if (button->text().isEmpty()) button->hide();
    }

    auto* content = new QWidget(dialog);
    content->setAttribute(Qt::WA_TranslucentBackground);
    auto* layout = new QVBoxLayout(content);
    layout->setContentsMargins(24, 16, 24, 16);
    layout->setSpacing(8);
    auto* heading = SnapUi::sectionHeader(title, content);
    layout->addWidget(heading);

    auto* body = new SnapUi::TextLabel(message, content);
    body->setTextFormat(Qt::PlainText);
    body->setTextPixelSize(13);
    body->setTextInteractionFlags(Qt::TextSelectableByMouse);

    // 短提示沿用 QLabel 原生绘制，便于拖选文字。长提示才启用任意位置换行。
    const auto metrics = body->fontMetrics();
    const int naturalWidth = qMax(heading->sizeHint().width(), metrics.size(0, message).width() + 4);
    const int width = qMax(qBound(256, naturalWidth, 400), details ? details->minimumSizeHint().width() : 0);
    body->setWordWrap(naturalWidth > width);
    const auto textHeight = [&metrics, &message](int lineWidth) {
        return metrics.boundingRect(QRect(0, 0, lineWidth, 0),
            Qt::TextWordWrap | Qt::TextWrapAnywhere, message).height();
    };
    const int height = textHeight(width);
    const int maxHeight = qMin(220, host->screen()->availableGeometry().height() / 2);
    if (height <= maxHeight) {
        body->setFixedSize(width, height);
        layout->addWidget(body);
    } else {
        auto* scroll = new QScrollArea(content);
        scroll->setFrameShape(QFrame::NoFrame);
        scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        scroll->viewport()->setAutoFillBackground(false);
        scroll->setFixedSize(width, maxHeight);
        const int lineWidth = width - scroll->verticalScrollBar()->sizeHint().width() - 4;
        body->setFixedSize(lineWidth, textHeight(lineWidth));
        scroll->setWidget(body);
        body->setAutoFillBackground(false);
        layout->addWidget(scroll);
    }
    if (details) layout->addWidget(details);
    dialog->setCentralWidget(content);
    dialog->layout()->setSizeConstraint(QLayout::SetFixedSize);
    const bool accepted = dialog->exec() == QDialog::Accepted;
    dialog->deleteLater();
    return accepted;
}

/// 非阻塞提示条（WinUI3 InfoBar）。用于不需要用户决策的提示与警告。
void showInfoBar(QWidget* host, NotifyLevel level,
                 const QString& title, const QString& message, int durationMs)
{
    if (!host) return;
    switch (level) {
    case NotifyLevel::Info:
        ElaMessageBar::information(ElaMessageBarType::TopRight, title, message,
                                   durationMs, host);
        break;
    case NotifyLevel::Warning:
        ElaMessageBar::warning(ElaMessageBarType::TopRight, title, message,
                               durationMs, host);
        break;
    case NotifyLevel::Error:
        ElaMessageBar::error(ElaMessageBarType::TopRight, title, message,
                             durationMs, host);
        break;
    }
}

} // namespace

void NotifyManager::sendToDialog(NotifyLevel level, const QString& title,
                                 const QString& message)
{
    QString dedupKey = QStringLiteral("notify:") + title;
    if (m_activeDedupKey == dedupKey)
        return;
    m_activeDedupKey = dedupKey;

    showInfoBar(dialogHost(nullptr, m_defaultParent), level, title, message, 3200);

    m_activeDedupKey.clear();
}

// ============================================================================
// checkSettingEnabled
// ============================================================================

bool NotifyManager::checkSettingEnabled(const NotifyDef& ndef) const
{
    if (!m_settings)
        return true; // settings 未加载时允许所有通知通过

    if (!ndef.setting)
        return true; // 无关联设置项，始终发送

    // 成员指针直接解引用：NOTIFY_DEFS 中绑定的开关即为唯一来源，
    // 不存在字符串 key 与字段名双轨（对齐 Python `getattr(settings, ndef.setting)`）
    return m_settings->*(ndef.setting);
}

// ============================================================================
// notify
// ============================================================================

void NotifyManager::notify(const QString& notifyId, const QString& title,
                           const QString& message)
{
    // 查找 NotifyDef
    const NotifyDef* ndef = nullptr;
    for (const auto& d : NOTIFY_DEFS) {
        if (d.id == notifyId) {
            ndef = &d;
            break;
        }
    }

    if (!ndef) {
        sendToLog(NotifyLevel::Warning, title,
                  QStringLiteral("%1 [未注册的通知类型: %2]").arg(message, notifyId));
        return;
    }

    // 检查设置开关
    if (!checkSettingEnabled(*ndef))
        return;

    // 分发到各通道
    const Channels channels = ndef->channels;

    if (channels.testFlag(Channel::Log))
        sendToLog(ndef->level, title, message);

    if (channels.testFlag(Channel::Tray))
        sendToTray(ndef->level, title, message);

    if (channels.testFlag(Channel::Dialog))
        sendToDialog(ndef->level, title, message);
}

// ============================================================================
// 不受设置控制的弹窗
// ============================================================================

bool NotifyManager::confirm(const QString& title, const QString& message,
                            QWidget* parent, const QString& acceptText, QWidget* details)
{
    return runContentDialog(dialogHost(parent, m_defaultParent), title, message, acceptText, details);
}

void NotifyManager::warn(const QString& title, const QString& message,
                         QWidget* parent)
{
    sendToLog(NotifyLevel::Warning, title, message);
    showInfoBar(dialogHost(parent, m_defaultParent), NotifyLevel::Warning,
                title, message, 3600);
}

void NotifyManager::info(const QString& title, const QString& message,
                         QWidget* parent)
{
    showInfoBar(dialogHost(parent, m_defaultParent), NotifyLevel::Info,
                title, message, 2800);
}

int NotifyManager::askCustom(QDialog* dialog)
{
    return dialog->exec();
}
