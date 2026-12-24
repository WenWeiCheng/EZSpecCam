#ifndef AXISDIALOG_H
#define AXISDIALOG_H

#include <QDialog>
#include <QMetaType>
#include <QVector>

#include "../../services/AxisCalibration.h"

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QGroupBox;
class QLabel;
class LineViewWidget;
class QPushButton;
class QSpinBox;
class QTableWidget;

//! View -> Axis：在一个窗口里设置图像坐标轴显示与光谱 X/Y 轴。
//!
//! 光谱 X 轴支持 Index / Wavenumber / Wavelength 以及标定点多项式拟合；
//! X、Y 轴各自可选 Auto / Manual 范围。所有改动在 Apply / OK 时通过
//! settingsApplied() 一次性交给 MainWindow，Cancel 丢弃尚未应用的改动。
class AxisDialog : public QDialog
{
    Q_OBJECT
public:
    struct Settings
    {
        bool showImageAxes = false;
        AxisCalibration calibration;
        //! 0 = Auto，1 = Manual
        int spectrumXRangeMode = 0;
        double spectrumXMin = 0.0;
        double spectrumXMax = 0.0;
        int spectrumYRangeMode = 0;
        double spectrumYMin = 0.0;
        double spectrumYMax = 0.0;
        //! 只缩小显示值：显示 Y = 原始 Y / factor，factor >= 1
        double spectrumYScaleFactor = 1.0;
    };

    explicit AxisDialog(QWidget *parent = nullptr);
    ~AxisDialog() override;

    void setImageAxesVisible(bool visible);
    bool imageAxesVisible() const;

    void setSpectrumXRangeMode(int mode);
    int spectrumXRangeMode() const;
    void setSpectrumYRangeMode(int mode);
    int spectrumYRangeMode() const;
    void setSpectrumManualXRange(double min, double max);
    void setSpectrumManualYRange(double min, double max);
    double spectrumXMin() const;
    double spectrumXMax() const;
    double spectrumYMin() const;
    double spectrumYMax() const;
    void setSpectrumYScaleFactor(double factor);
    double spectrumYScaleFactor() const;

signals:
    void settingsApplied(const AxisDialog::Settings &settings);

private slots:
    void onUnitChanged(int index);
    void onAddRow();
    void onRemoveRow();
    void onImportCsv();
    void onExportCsv();
    void onApply();
    void onOk();

private:
    struct Dataset
    {
        QVector<AxisCalibration::Point> points;
        int degree = 2;
    };

    void setupUi();
    void setupPreview();
    void updatePreview();
    void updateUnitUi();
    void updateRangeUi();
    Dataset &datasetFor(AxisCalibration::Unit unit);
    void storeCurrentDataset();
    void loadCurrentDataset();
    void setTablePoints(const QVector<AxisCalibration::Point> &points);
    QVector<AxisCalibration::Point> tablePoints(QString *error) const;
    bool buildCalibration(AxisCalibration *calibration);
    bool buildSettings(Settings *settings);

    QComboBox *m_unitCombo = nullptr;
    QLabel *m_degreeLabel = nullptr;
    QSpinBox *m_degreeSpin = nullptr;
    QCheckBox *m_showImageAxesCheck = nullptr;
    QComboBox *m_xRangeModeCombo = nullptr;
    QComboBox *m_yRangeModeCombo = nullptr;
    QDoubleSpinBox *m_xRangeMinSpin = nullptr;
    QDoubleSpinBox *m_xRangeMaxSpin = nullptr;
    QDoubleSpinBox *m_yRangeMinSpin = nullptr;
    QDoubleSpinBox *m_yRangeMaxSpin = nullptr;
    QDoubleSpinBox *m_yScaleFactorSpin = nullptr;
    QGroupBox *m_calibrationGroup = nullptr;
    QTableWidget *m_table = nullptr;
    QLabel *m_hintLabel = nullptr;
    LineViewWidget *m_preview = nullptr;
    QPushButton *m_addRowButton = nullptr;
    QPushButton *m_removeRowButton = nullptr;
    QPushButton *m_importButton = nullptr;
    QPushButton *m_exportButton = nullptr;
    QPushButton *m_okButton = nullptr;
    QPushButton *m_applyButton = nullptr;
    QPushButton *m_cancelButton = nullptr;

    AxisCalibration::Unit m_unit = AxisCalibration::Unit::Index;
    Dataset m_wavenumberDataset;
    Dataset m_wavelengthDataset;
};

Q_DECLARE_METATYPE(AxisDialog::Settings)

#endif // AXISDIALOG_H
