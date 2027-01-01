#pragma once

#include "settings_page.h"

class Settings;
class ColorPickerButton;
class QKeySequenceEdit;
class QComboBox;
class QSlider;

class CaptureSettingsPage final : public SnapUi::SettingsPage
{
public:
    explicit CaptureSettingsPage(const Settings& s);
    void load(const Settings& s);
    void collect(Settings& draft) const;
    QString validationError() const;

private:
    void refreshRows();
    QKeySequenceEdit* m_hotkeyEdit = nullptr;
    QSlider* m_toolbarOpacity = nullptr;
    QComboBox* m_captureOutput = nullptr;
    QComboBox* m_ocrCaptureOutput = nullptr;
    QComboBox* m_translationCaptureOutput = nullptr;
    void loadCaptureOutputs(const Settings& settings);
    ColorPickerButton* m_crosshairColor = nullptr;
    QSlider* m_crosshairAlpha = nullptr;
    QSlider* m_crosshairThickness = nullptr;
    ElaToggleSwitch* m_crosshairInvert = nullptr;
    ElaToggleSwitch* m_crosshairEnabled = nullptr;
    ElaToggleSwitch* m_cursorKeyboardEnabled = nullptr;
    QComboBox* m_cursorKeyboardMode = nullptr;
    ElaToggleSwitch* m_cursorEnabled = nullptr;
    QList<QWidget*> m_screenshotCrosshairRows;
    QList<QWidget*> m_screenshotCrosshairColorRows;
};

class MagnifierSettingsPage final : public SnapUi::SettingsPage
{
public:
    explicit MagnifierSettingsPage(const Settings& s);
    void load(const Settings& s);
    void collect(Settings& draft) const;

private:
    void refreshRows();
    ElaToggleSwitch* m_magnifierEnabled = nullptr;
    QSlider* m_magnifierZoom = nullptr;
    QSlider* m_magnifierFixedZoom = nullptr;
    ElaToggleSwitch* m_magnifierWheelZoom = nullptr;
    QSlider* m_magnifierSize = nullptr;
    ColorPickerButton* m_magCrossColor = nullptr;
    QSlider* m_magCrossAlpha = nullptr;
    QSlider* m_magCrossThickness = nullptr;
    ElaToggleSwitch* m_magCrossInvert = nullptr;
    ElaToggleSwitch* m_gridEnabled = nullptr;
    ColorPickerButton* m_gridColor = nullptr;
    QSlider* m_gridAlpha = nullptr;
    QComboBox* m_edgeModeCombo = nullptr;
    ColorPickerButton* m_edgeColor = nullptr;
    ElaToggleSwitch* m_zoomLabelEnabled = nullptr;
    ColorPickerButton* m_zoomLabelTextColor = nullptr;
    QSlider* m_zoomLabelTextAlpha = nullptr;
    ColorPickerButton* m_zoomLabelBgColor = nullptr;
    QSlider* m_zoomLabelBgAlpha = nullptr;

    QList<QWidget*> m_magnifierRows;      // 放大镜页全部从属行
    QList<QWidget*> m_wheelZoomRows;
    QList<QWidget*> m_fixedZoomRows;
    QList<QWidget*> m_gridRows;
    QList<QWidget*> m_edgeColorRows;
    QList<QWidget*> m_zoomLabelRows;
    QList<QWidget*> m_magCrossColorRows;
};

class ColorSettingsPage final : public SnapUi::SettingsPage
{
public:
    explicit ColorSettingsPage(const Settings& s);
    void load(const Settings& s);
    void collect(Settings& draft) const;
    QString validationError() const;

private:
    QString formatKey() const;
    void refreshRows();
    ElaToggleSwitch* m_coordLabelEnabled = nullptr;
    ColorPickerButton* m_coordTextColor = nullptr;
    QSlider* m_coordTextAlpha = nullptr;
    ColorPickerButton* m_coordBgColor = nullptr;
    QSlider* m_coordBgAlpha = nullptr;
    ElaToggleSwitch* m_colorLabelEnabled = nullptr;
    ColorPickerButton* m_colorTextColor = nullptr;
    QSlider* m_colorTextAlpha = nullptr;
    ColorPickerButton* m_colorBgColor = nullptr;
    QSlider* m_colorBgAlpha = nullptr;
    QComboBox* m_colorFormatCombo = nullptr;
    QKeySequenceEdit* m_copyColorKeyEdit = nullptr;
    QComboBox* m_colorFormatKeyMode = nullptr;
    QKeySequenceEdit* m_colorFormatKeyEdit = nullptr;
    ElaToggleSwitch* m_colorSwatchEnabled = nullptr;
    ElaToggleSwitch* m_copyHexPrefix = nullptr;
    ElaToggleSwitch* m_copyRgbPrefix = nullptr;

    QList<QWidget*> m_coordLabelRows;
    QList<QWidget*> m_colorLabelRows;
};
