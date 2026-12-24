#ifndef AXISDIALOG_H
#define AXISDIALOG_H

#include <QDialog>
#include <QVector>

#include "../../services/AxisCalibration.h"

class QComboBox;
class QGroupBox;
class QLabel;
class LineViewWidget;
class QPushButton;
class QSpinBox;
class QTableWidget;

//! View -> Axis：目前只编辑光谱 X 轴单位与标定点。
//!
//! 波数和波长各自保留一份标定点，切换单位不会把一份数据当成另一份用。
//! 对话框只负责编辑和校验；多项式拟合与 CSV 读写都在 AxisCalibration 服务里。
class AxisDialog : public QDialog
{
    Q_OBJECT
public:
    explicit AxisDialog(QWidget *parent = nullptr);
    ~AxisDialog() override;

signals:
    void calibrationApplied(const AxisCalibration &calibration);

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
    Dataset &datasetFor(AxisCalibration::Unit unit);
    void storeCurrentDataset();
    void loadCurrentDataset();
    void setTablePoints(const QVector<AxisCalibration::Point> &points);
    QVector<AxisCalibration::Point> tablePoints(QString *error) const;
    bool buildCalibration(AxisCalibration *calibration);

    QComboBox *m_unitCombo = nullptr;
    QLabel *m_degreeLabel = nullptr;
    QSpinBox *m_degreeSpin = nullptr;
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

#endif // AXISDIALOG_H
