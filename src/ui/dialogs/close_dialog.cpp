#include "close_dialog.h"
#include "ui/snapkit.h"
#include <QSystemTrayIcon>

using namespace SnapUi;

CloseDialog::CloseDialog(QWidget* parent)
    : ElaDialog(parent)
{
    setWindowTitle("关闭 SnapLens");
    setIsDefaultClosed(false);
    setWindowButtonFlags(ElaAppBarType::CloseButtonHint);

    auto* layout = new QVBoxLayout(this);
    layout->setSizeConstraint(QLayout::SetFixedSize);
    layout->setContentsMargins(16, 12, 16, 16);
    layout->setSpacing(8);
    layout->addWidget(pageSubtitle("后台运行可保留截图快捷键和托盘入口。\n"
                                   "退出程序将停止所有任务。", this));
    m_remember = new ElaCheckBox("记住我的选择，下次不再询问", this);
    layout->addWidget(m_remember);

    auto* actions = new QHBoxLayout();
    actions->setSpacing(8);
    auto* cancel = secondaryButton("取消", this);
    auto* exitButton = secondaryButton("退出程序", this);
    auto* tray = primaryButton("后台运行", this);
    tray->setEnabled(QSystemTrayIcon::isSystemTrayAvailable());
    actions->addWidget(cancel);
    actions->addWidget(exitButton);
    actions->addWidget(tray);
    layout->addLayout(actions);

    connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
    connect(exitButton, &QPushButton::clicked, this, [this] { done(false); });
    connect(tray, &QPushButton::clicked, this, [this] { done(true); });
    connect(this, &ElaDialog::closeButtonClicked, this, &QDialog::reject);
}

void CloseDialog::done(bool toTray)
{
    m_decided = true;
    m_result = toTray;
    accept();
}

std::pair<QVariant, bool> CloseDialog::ask(QWidget* parent)
{
    CloseDialog dlg(parent);
    dlg.exec();
    if (!dlg.m_decided)
        return {QVariant(), false};
    return {QVariant(dlg.m_result), dlg.m_remember->isChecked()};
}
