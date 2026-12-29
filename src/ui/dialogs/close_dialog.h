#pragma once
#include <ElaDialog.h>
#include <utility>

class QCheckBox;
class CloseDialog : public ElaDialog
{
    Q_OBJECT
public:
    explicit CloseDialog(QWidget* parent = nullptr);

    /// Returns (toTray, remember). toTray is invalid if cancelled.
    static std::pair<QVariant, bool> ask(QWidget* parent);

private:
    void done(bool toTray);
    QCheckBox*   m_remember   = nullptr;
    bool         m_result     = false;    // true = to tray
    bool         m_decided    = false;    // false = cancelled
};
