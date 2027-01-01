#pragma once

#include "ui/widgets/cards.h"
#include <QSlider>
#include <QSpinBox>

namespace SnapUi {

/// 程序化回填开关，避免将初始化或重置误判为用户操作。
void setToggle(ElaToggleSwitch* toggle, bool value);

SettingsCard* row(const QString& title, const QString& description,
                  QWidget* control, QWidget* parent = nullptr,
                  ElaIconType::IconName icon = ElaIconType::None);

SettingsCard* toggleRow(const QString& title, const QString& description,
                        bool checked, ElaToggleSwitch** toggleOut = nullptr,
                        QWidget* parent = nullptr,
                        ElaIconType::IconName icon = ElaIconType::None);

SettingsCard* sliderRow(const QString& title, const QString& description,
                        int value, int lo, int hi, const QString& suffix,
                        QSlider** sliderOut = nullptr, QWidget* parent = nullptr,
                        ElaIconType::IconName icon = ElaIconType::None);

SettingsCard* decimalSliderRow(const QString& title, const QString& description,
                               double value, double lo, double hi, int decimals,
                               const QString& suffix = QString(),
                               QSlider** sliderOut = nullptr, QWidget* parent = nullptr,
                               ElaIconType::IconName icon = ElaIconType::None);

SettingsCard* comboRow(const QString& title, const QString& description,
                       const QStringList& items, int currentIndex,
                       QComboBox** comboOut = nullptr, QWidget* parent = nullptr,
                       ElaIconType::IconName icon = ElaIconType::None);

/// 整数输入行（QSpinBox）。用于值域过大、滑块不合适的参数（如输出 token 上限）。
SettingsCard* spinRow(const QString& title, const QString& description,
                      int value, int lo, int hi, int step,
                      const QString& suffix = QString(),
                      QSpinBox** spinOut = nullptr, QWidget* parent = nullptr,
                      ElaIconType::IconName icon = ElaIconType::None);

/// 选项带 data 的下拉行（如「跟随系统 / 浅色 / 深色」）。
/// 与 QStringList 版分开命名，避免花括号初始化列表在两者间产生二义性。
SettingsCard* comboRowData(const QString& title, const QString& description,
                           const QList<QPair<QString, QVariant>>& items, int currentIndex,
                           QComboBox** comboOut = nullptr, QWidget* parent = nullptr,
                           ElaIconType::IconName icon = ElaIconType::None);

/// 「输入框 + 浏览…」这一类带辅助按钮的行。
SettingsCard* pathRow(const QString& title, const QString& description,
                      const QString& value, const QString& placeholder,
                      const QStringList& actionTexts, QWidget* parent = nullptr,
                      ElaIconType::IconName icon = ElaIconType::None);
/// 取出 pathRow 创建的输入框与第 actionIndex 个按钮。
QLineEdit* pathRowEdit(QWidget* card);
QPushButton* pathRowButton(QWidget* card, int actionIndex);

} // namespace SnapUi
