#include "AxisDialog.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QSpinBox>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <set>

#include "../../services/AppSettings.h"
#include "../../widgets/display/LineViewWidget.h"

namespace
{

QString cellText(const QTableWidget *table, int row, int column)
{
    const QTableWidgetItem *item = table->item(row, column);
    return item ? item->text().trimmed() : QString();
}

} // namespace

AxisDialog::AxisDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(QStringLiteral("Axis"));
    setModal(false);
    setMinimumWidth(560);
    resize(700, 840);

    setupUi();
    updateUnitUi();
    updatePreview();
}

AxisDialog::~AxisDialog()
{
}

void AxisDialog::setupUi()
{
    QVBoxLayout *mainLayout = new QVBoxLayout(this);

    QGroupBox *imageGroup = new QGroupBox(QStringLiteral("Image"), this);
    imageGroup->setObjectName(QStringLiteral("axisImageGroup"));
    QFormLayout *imageLayout = new QFormLayout(imageGroup);
    m_showImageAxesCheck = new QCheckBox(QStringLiteral("Show Image Axes"), imageGroup);
    m_showImageAxesCheck->setObjectName(QStringLiteral("showImageAxesCheck"));
    imageLayout->addRow(m_showImageAxesCheck);
    mainLayout->addWidget(imageGroup);

    QGroupBox *axisGroup = new QGroupBox(QStringLiteral("Spectrum X Axis"), this);
    QFormLayout *axisLayout = new QFormLayout(axisGroup);

    m_unitCombo = new QComboBox(axisGroup);
    m_unitCombo->setObjectName(QStringLiteral("xAxisUnitCombo"));
    m_unitCombo->addItem(AxisCalibration::unitName(AxisCalibration::Unit::Index),
                         static_cast<int>(AxisCalibration::Unit::Index));
    m_unitCombo->addItem(AxisCalibration::unitName(AxisCalibration::Unit::Wavenumber),
                         static_cast<int>(AxisCalibration::Unit::Wavenumber));
    m_unitCombo->addItem(AxisCalibration::unitName(AxisCalibration::Unit::Wavelength),
                         static_cast<int>(AxisCalibration::Unit::Wavelength));
    axisLayout->addRow(QStringLiteral("Unit:"), m_unitCombo);

    m_degreeSpin = new QSpinBox(axisGroup);
    m_degreeSpin->setObjectName(QStringLiteral("polynomialDegreeSpin"));
    m_degreeSpin->setRange(1, AxisCalibration::kMaxDegree);
    m_degreeSpin->setValue(5);
    m_degreeSpin->setToolTip(QStringLiteral("Degree of the least-squares polynomial"));
    m_degreeLabel = new QLabel(QStringLiteral("Polynomial Degree:"), axisGroup);
    m_degreeLabel->setObjectName(QStringLiteral("polynomialDegreeLabel"));
    axisLayout->addRow(m_degreeLabel, m_degreeSpin);

    m_xRangeModeCombo = new QComboBox(axisGroup);
    m_xRangeModeCombo->setObjectName(QStringLiteral("spectrumXRangeModeCombo"));
    m_xRangeModeCombo->addItem("Auto", 0);
    m_xRangeModeCombo->addItem("Manual", 1);
    axisLayout->addRow(QStringLiteral("Range:"), m_xRangeModeCombo);

    m_xRangeMinSpin = new QDoubleSpinBox(axisGroup);
    m_xRangeMinSpin->setObjectName(QStringLiteral("spectrumXMinSpin"));
    m_xRangeMinSpin->setDecimals(2);
    m_xRangeMinSpin->setRange(-1000000.0, 1000000.0);
    m_xRangeMinSpin->setValue(0.0);
    m_xRangeMaxSpin = new QDoubleSpinBox(axisGroup);
    m_xRangeMaxSpin->setObjectName(QStringLiteral("spectrumXMaxSpin"));
    m_xRangeMaxSpin->setDecimals(2);
    m_xRangeMaxSpin->setRange(-1000000.0, 1000000.0);
    m_xRangeMaxSpin->setValue(100.0);
    QHBoxLayout *xRangeLayout = new QHBoxLayout();
    xRangeLayout->addWidget(m_xRangeMinSpin);
    xRangeLayout->addWidget(m_xRangeMaxSpin);
    axisLayout->addRow(QStringLiteral("Min / Max:"), xRangeLayout);
    mainLayout->addWidget(axisGroup);

    QGroupBox *yAxisGroup = new QGroupBox(QStringLiteral("Spectrum Y Axis"), this);
    QFormLayout *yAxisLayout = new QFormLayout(yAxisGroup);

    m_yRangeModeCombo = new QComboBox(yAxisGroup);
    m_yRangeModeCombo->setObjectName(QStringLiteral("spectrumYRangeModeCombo"));
    m_yRangeModeCombo->addItem("Auto", 0);
    m_yRangeModeCombo->addItem("Manual", 1);
    yAxisLayout->addRow(QStringLiteral("Range:"), m_yRangeModeCombo);

    m_yRangeMinSpin = new QDoubleSpinBox(yAxisGroup);
    m_yRangeMinSpin->setObjectName(QStringLiteral("spectrumYMinSpin"));
    m_yRangeMinSpin->setDecimals(2);
    m_yRangeMinSpin->setRange(-1000000.0, 1000000.0);
    m_yRangeMinSpin->setValue(0.0);
    m_yRangeMaxSpin = new QDoubleSpinBox(yAxisGroup);
    m_yRangeMaxSpin->setObjectName(QStringLiteral("spectrumYMaxSpin"));
    m_yRangeMaxSpin->setDecimals(2);
    m_yRangeMaxSpin->setRange(-1000000.0, 1000000.0);
    m_yRangeMaxSpin->setValue(100.0);
    QHBoxLayout *yRangeLayout = new QHBoxLayout();
    yRangeLayout->addWidget(m_yRangeMinSpin);
    yRangeLayout->addWidget(m_yRangeMaxSpin);
    yAxisLayout->addRow(QStringLiteral("Min / Max:"), yRangeLayout);

    m_yScaleFactorSpin = new QDoubleSpinBox(yAxisGroup);
    m_yScaleFactorSpin->setObjectName(QStringLiteral("spectrumYScaleFactorSpin"));
    m_yScaleFactorSpin->setDecimals(2);
    m_yScaleFactorSpin->setRange(1.0, 1e15);
    m_yScaleFactorSpin->setValue(1.0);
    m_yScaleFactorSpin->setToolTip(
        QStringLiteral("Only shrinks Y values: displayed values are divided by this "
                       "factor (must be >= 1). The stored data is unchanged."));
    yAxisLayout->addRow(QStringLiteral("Scale Factor:"), m_yScaleFactorSpin);
    mainLayout->addWidget(yAxisGroup);

    m_calibrationGroup = new QGroupBox(QStringLiteral("Calibration Points"), this);
    m_calibrationGroup->setObjectName(QStringLiteral("axisCalibrationGroup"));
    QVBoxLayout *calibrationLayout = new QVBoxLayout(m_calibrationGroup);

    m_table = new QTableWidget(0, 2, m_calibrationGroup);
    m_table->setObjectName(QStringLiteral("axisCalibrationTable"));
    m_table->setHorizontalHeaderLabels(
        QStringList{QStringLiteral("Pixel"),
                    AxisCalibration::valueName(AxisCalibration::Unit::Wavelength)});
    m_table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::ExtendedSelection);
    // 默认布局会把表格压到只剩表头，五行数据都看不全；保证初始就能看到至少
    // 五行（表头、边框另算），数据更多时仍然由滚动条处理。
    constexpr int kVisibleRows = 5;
    m_table->setMinimumHeight(
        kVisibleRows * m_table->verticalHeader()->defaultSectionSize()
        + m_table->horizontalHeader()->sizeHint().height()
        + 2 * m_table->frameWidth());
    calibrationLayout->addWidget(m_table);

    setupPreview();
    calibrationLayout->addWidget(m_preview);

    m_hintLabel = new QLabel(
        QStringLiteral("At least %1 points are required. The polynomial degree must be "
                       "less than the number of points.")
            .arg(AxisCalibration::kMinPoints),
        m_calibrationGroup);
    m_hintLabel->setObjectName(QStringLiteral("axisHintLabel"));
    m_hintLabel->setWordWrap(true);
    calibrationLayout->addWidget(m_hintLabel);

    QHBoxLayout *tableButtons = new QHBoxLayout();
    m_addRowButton = new QPushButton(QStringLiteral("Add Row"), m_calibrationGroup);
    m_addRowButton->setObjectName(QStringLiteral("addAxisRowButton"));
    m_removeRowButton = new QPushButton(QStringLiteral("Remove Row"), m_calibrationGroup);
    m_removeRowButton->setObjectName(QStringLiteral("removeAxisRowButton"));
    m_importButton = new QPushButton(QStringLiteral("Import CSV..."), m_calibrationGroup);
    m_importButton->setObjectName(QStringLiteral("importAxisCsvButton"));
    m_exportButton = new QPushButton(QStringLiteral("Export CSV..."), m_calibrationGroup);
    m_exportButton->setObjectName(QStringLiteral("exportAxisCsvButton"));
    tableButtons->addWidget(m_addRowButton);
    tableButtons->addWidget(m_removeRowButton);
    tableButtons->addStretch();
    tableButtons->addWidget(m_importButton);
    tableButtons->addWidget(m_exportButton);
    calibrationLayout->addLayout(tableButtons);

    mainLayout->addWidget(m_calibrationGroup);

    QHBoxLayout *buttonLayout = new QHBoxLayout();
    buttonLayout->addStretch();
    m_okButton = new QPushButton(QStringLiteral("OK"), this);
    m_okButton->setObjectName(QStringLiteral("axisOkButton"));
    m_applyButton = new QPushButton(QStringLiteral("Apply"), this);
    m_applyButton->setObjectName(QStringLiteral("axisApplyButton"));
    m_cancelButton = new QPushButton(QStringLiteral("Cancel"), this);
    m_cancelButton->setObjectName(QStringLiteral("axisCancelButton"));
    buttonLayout->addWidget(m_okButton);
    buttonLayout->addWidget(m_applyButton);
    buttonLayout->addWidget(m_cancelButton);
    mainLayout->addLayout(buttonLayout);

    connect(m_unitCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &AxisDialog::onUnitChanged);
    connect(m_addRowButton, &QPushButton::clicked, this, &AxisDialog::onAddRow);
    connect(m_removeRowButton, &QPushButton::clicked, this, &AxisDialog::onRemoveRow);
    connect(m_importButton, &QPushButton::clicked, this, &AxisDialog::onImportCsv);
    connect(m_exportButton, &QPushButton::clicked, this, &AxisDialog::onExportCsv);
    connect(m_okButton, &QPushButton::clicked, this, &AxisDialog::onOk);
    connect(m_applyButton, &QPushButton::clicked, this, &AxisDialog::onApply);
    connect(m_cancelButton, &QPushButton::clicked, this, &QDialog::reject);
    connect(m_table, &QTableWidget::itemChanged, this, [this](QTableWidgetItem *) {
        updatePreview();
    });
    connect(m_degreeSpin, QOverload<int>::of(&QSpinBox::valueChanged),
            this, [this](int) { updatePreview(); });
    connect(m_xRangeModeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [this](int) { updateRangeUi(); });
    connect(m_yRangeModeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [this](int) { updateRangeUi(); });

    updateRangeUi();
}

void AxisDialog::setupPreview()
{
    m_preview = new LineViewWidget(m_calibrationGroup);
    m_preview->setObjectName(QStringLiteral("axisCalibrationPreview"));
    m_preview->setMinimumHeight(240);
    m_preview->setXAxisLabel(QStringLiteral("Pixel"));
    m_preview->setYAxisLabel(
        AxisCalibration::valueName(AxisCalibration::Unit::Wavelength));
}

void AxisDialog::updatePreview()
{
    if (!m_preview)
    {
        return;
    }

    const bool needsCalibration = m_unit != AxisCalibration::Unit::Index;
    m_preview->setVisible(needsCalibration);
    m_preview->setYAxisLabel(AxisCalibration::valueName(m_unit));

    if (!needsCalibration)
    {
        m_preview->clearScatterData();
        m_preview->clearData();
        return;
    }

    QString error;
    const QVector<AxisCalibration::Point> points = tablePoints(&error);
    if (!error.isEmpty())
    {
        m_preview->clearScatterData();
        m_preview->clearData();
        m_hintLabel->setText(error);
        return;
    }
    if (points.isEmpty())
    {
        m_preview->clearScatterData();
        m_preview->clearData();
        m_hintLabel->setText(
            QStringLiteral("At least %1 points are required. The polynomial degree must be "
                           "less than the number of points.")
                .arg(AxisCalibration::kMinPoints));
        return;
    }

    QVector<AxisCalibration::Point> sortedPoints = points;
    std::sort(sortedPoints.begin(), sortedPoints.end(),
              [](const AxisCalibration::Point &a, const AxisCalibration::Point &b) {
                  return a.index < b.index;
              });

    QVector<double> pointX;
    QVector<double> pointY;
    pointX.reserve(sortedPoints.size());
    pointY.reserve(sortedPoints.size());
    double minIndex = sortedPoints.first().index;
    double maxIndex = sortedPoints.first().index;
    for (const AxisCalibration::Point &point : sortedPoints)
    {
        pointX.append(point.index + 1.0);
        pointY.append(point.value);
        minIndex = std::min(minIndex, point.index);
        maxIndex = std::max(maxIndex, point.index);
    }

    AxisCalibration preview;
    if (sortedPoints.size() < AxisCalibration::kMinPoints)
    {
        m_hintLabel->setText(
            QStringLiteral("%1 point(s) entered; at least %2 are required.")
                .arg(sortedPoints.size())
                .arg(AxisCalibration::kMinPoints));
        m_preview->clearScatterData();
        m_preview->setLineStyle(LineViewWidget::LineStyle::Points);
        m_preview->setData(pointX, pointY);
        return;
    }

    if (!preview.fit(m_unit, points, m_degreeSpin->value(), &error))
    {
        m_hintLabel->setText(error);
        m_preview->clearScatterData();
        m_preview->setLineStyle(LineViewWidget::LineStyle::Points);
        m_preview->setData(pointX, pointY);
        return;
    }

    const double span = maxIndex - minIndex;
    constexpr int kMaxPreviewIntervals = 20000;
    const double cappedSpan = std::min(span, static_cast<double>(kMaxPreviewIntervals));
    const int intervals = qMax(200, static_cast<int>(std::ceil(cappedSpan)));
    QVector<double> sampleIndices;
    sampleIndices.reserve(intervals + 1 + sortedPoints.size());
    if (span > 0.0)
    {
        for (int i = 0; i <= intervals; ++i)
        {
            sampleIndices.append(minIndex + span * static_cast<double>(i) / intervals);
        }
    }
    else
    {
        sampleIndices.append(minIndex);
    }
    // 正常索引范围内每个像素至少采样一次，跨度特别大时限制在 20001 点；
    // 拟合点本身也必须落在采样点上，否则光标吸附到最近的采样点时，会显示
    // 旁边采样点的拟合值而不是用户输入的像素位置。
    for (const AxisCalibration::Point &point : sortedPoints)
    {
        sampleIndices.append(point.index);
    }
    std::sort(sampleIndices.begin(), sampleIndices.end());

    QVector<double> curveX;
    QVector<double> curveY;
    curveX.reserve(sampleIndices.size());
    curveY.reserve(sampleIndices.size());
    for (double index : sampleIndices)
    {
        if (!curveX.isEmpty() && index + 1.0 <= curveX.last())
        {
            continue;
        }
        curveX.append(index + 1.0);
        curveY.append(preview.mapIndex(index));
    }

    m_preview->setLineStyle(LineViewWidget::LineStyle::Line);
    m_preview->setData(curveX, curveY);
    m_preview->setScatterData(pointX, pointY);

    double sumSquared = 0.0;
    for (const AxisCalibration::Point &point : sortedPoints)
    {
        const double residual = preview.mapIndex(point.index) - point.value;
        sumSquared += residual * residual;
    }
    const double rms = std::sqrt(sumSquared / sortedPoints.size());
    m_hintLabel->setText(
        QStringLiteral("Degree %1 fit: RMS residual %2. "
                       "Use the preview to compare polynomial degrees.")
            .arg(m_degreeSpin->value())
            .arg(rms, 0, 'g', 6));
}

AxisDialog::Dataset &AxisDialog::datasetFor(AxisCalibration::Unit unit)
{
    if (unit == AxisCalibration::Unit::Wavenumber)
    {
        return m_wavenumberDataset;
    }
    return m_wavelengthDataset;
}

void AxisDialog::onUnitChanged(int index)
{
    const AxisCalibration::Unit newUnit = static_cast<AxisCalibration::Unit>(
        m_unitCombo->itemData(index).toInt());
    if (newUnit == m_unit)
    {
        return;
    }

    if (m_unit != AxisCalibration::Unit::Index)
    {
        QString error;
        const QVector<AxisCalibration::Point> points = tablePoints(&error);
        if (!error.isEmpty())
        {
            QMessageBox::warning(this, QStringLiteral("Invalid Calibration"), error);
            m_unitCombo->blockSignals(true);
            const int previousIndex = m_unitCombo->findData(static_cast<int>(m_unit));
            m_unitCombo->setCurrentIndex(previousIndex);
            m_unitCombo->blockSignals(false);
            return;
        }
        Dataset &previous = datasetFor(m_unit);
        previous.points = points;
        previous.degree = m_degreeSpin->value();
    }

    m_unit = newUnit;
    loadCurrentDataset();
    updateUnitUi();
    updatePreview();
}

void AxisDialog::updateUnitUi()
{
    // 只有波数/波长才需要标定；Index 下把整块标定区域收起来，而不是留一片灰色禁用控件
    const bool needsCalibration = m_unit != AxisCalibration::Unit::Index;
    const bool visibilityChanged = m_calibrationGroup->isHidden() == needsCalibration;

    m_calibrationGroup->setVisible(needsCalibration);
    m_degreeLabel->setVisible(needsCalibration);
    m_degreeSpin->setVisible(needsCalibration);
    m_table->setHorizontalHeaderLabels(
        QStringList{QStringLiteral("Pixel"), AxisCalibration::valueName(m_unit)});
    if (m_preview)
    {
        m_preview->setVisible(needsCalibration);
    }

    if (visibilityChanged)
    {
        // 收起/展开后让对话框贴合内容，但保持用户当前的宽度
        const int previousWidth = width();
        adjustSize();
        resize(qMax(previousWidth, width()), height());
    }
}

void AxisDialog::updateRangeUi()
{
    const bool xManual = spectrumXRangeMode() == 1;
    m_xRangeMinSpin->setEnabled(xManual);
    m_xRangeMaxSpin->setEnabled(xManual);

    const bool yManual = spectrumYRangeMode() == 1;
    m_yRangeMinSpin->setEnabled(yManual);
    m_yRangeMaxSpin->setEnabled(yManual);
}

void AxisDialog::setImageAxesVisible(bool visible)
{
    const bool signalsBlocked = m_showImageAxesCheck->blockSignals(true);
    m_showImageAxesCheck->setChecked(visible);
    m_showImageAxesCheck->blockSignals(signalsBlocked);
}

bool AxisDialog::imageAxesVisible() const
{
    return m_showImageAxesCheck->isChecked();
}

void AxisDialog::setSpectrumXRangeMode(int mode)
{
    const int index = m_xRangeModeCombo->findData(mode);
    if (index < 0) {
        return;
    }
    const bool signalsBlocked = m_xRangeModeCombo->blockSignals(true);
    m_xRangeModeCombo->setCurrentIndex(index);
    m_xRangeModeCombo->blockSignals(signalsBlocked);
    updateRangeUi();
}

int AxisDialog::spectrumXRangeMode() const
{
    return m_xRangeModeCombo->currentData().toInt();
}

void AxisDialog::setSpectrumYRangeMode(int mode)
{
    const int index = m_yRangeModeCombo->findData(mode);
    if (index < 0) {
        return;
    }
    const bool signalsBlocked = m_yRangeModeCombo->blockSignals(true);
    m_yRangeModeCombo->setCurrentIndex(index);
    m_yRangeModeCombo->blockSignals(signalsBlocked);
    updateRangeUi();
}

int AxisDialog::spectrumYRangeMode() const
{
    return m_yRangeModeCombo->currentData().toInt();
}

void AxisDialog::setSpectrumManualXRange(double min, double max)
{
    const bool minBlocked = m_xRangeMinSpin->blockSignals(true);
    const bool maxBlocked = m_xRangeMaxSpin->blockSignals(true);
    m_xRangeMinSpin->setValue(min);
    m_xRangeMaxSpin->setValue(max);
    m_xRangeMinSpin->blockSignals(minBlocked);
    m_xRangeMaxSpin->blockSignals(maxBlocked);
}

void AxisDialog::setSpectrumManualYRange(double min, double max)
{
    const bool minBlocked = m_yRangeMinSpin->blockSignals(true);
    const bool maxBlocked = m_yRangeMaxSpin->blockSignals(true);
    m_yRangeMinSpin->setValue(min);
    m_yRangeMaxSpin->setValue(max);
    m_yRangeMinSpin->blockSignals(minBlocked);
    m_yRangeMaxSpin->blockSignals(maxBlocked);
}

double AxisDialog::spectrumXMin() const
{
    return m_xRangeMinSpin->value();
}

double AxisDialog::spectrumXMax() const
{
    return m_xRangeMaxSpin->value();
}

double AxisDialog::spectrumYMin() const
{
    return m_yRangeMinSpin->value();
}

double AxisDialog::spectrumYMax() const
{
    return m_yRangeMaxSpin->value();
}

void AxisDialog::setSpectrumYScaleFactor(double factor)
{
    const bool signalsBlocked = m_yScaleFactorSpin->blockSignals(true);
    m_yScaleFactorSpin->setValue(factor);
    m_yScaleFactorSpin->blockSignals(signalsBlocked);
}

double AxisDialog::spectrumYScaleFactor() const
{
    return m_yScaleFactorSpin->value();
}

void AxisDialog::storeCurrentDataset()
{
    if (m_unit == AxisCalibration::Unit::Index)
    {
        return;
    }
    Dataset &dataset = datasetFor(m_unit);
    dataset.degree = m_degreeSpin->value();
    QString error;
    const QVector<AxisCalibration::Point> points = tablePoints(&error);
    if (error.isEmpty())
    {
        dataset.points = points;
    }
}

void AxisDialog::loadCurrentDataset()
{
    m_table->blockSignals(true);
    if (m_unit == AxisCalibration::Unit::Index)
    {
        m_table->setRowCount(0);
        m_table->blockSignals(false);
        m_degreeSpin->setValue(5);
        return;
    }
    const Dataset &dataset = datasetFor(m_unit);
    setTablePoints(dataset.points);
    m_degreeSpin->setValue(dataset.degree);
    m_table->blockSignals(false);
}

void AxisDialog::setTablePoints(const QVector<AxisCalibration::Point> &points)
{
    const bool signalsBlocked = m_table->blockSignals(true);
    m_table->setRowCount(points.size());
    for (int row = 0; row < points.size(); ++row)
    {
        const AxisCalibration::Point &point = points.at(row);
        // 表格里显示 1-based Pixel；内部 Point::index 仍是 0-based
        m_table->setItem(row, 0, new QTableWidgetItem(QString::number(point.index + 1.0, 'g', 15)));
        m_table->setItem(row, 1, new QTableWidgetItem(QString::number(point.value, 'g', 15)));
    }
    m_table->blockSignals(signalsBlocked);
}

QVector<AxisCalibration::Point> AxisDialog::tablePoints(QString *error) const
{
    QVector<AxisCalibration::Point> points;
    for (int row = 0; row < m_table->rowCount(); ++row)
    {
        const QString indexText = cellText(m_table, row, 0);
        const QString valueText = cellText(m_table, row, 1);
        if (indexText.isEmpty() && valueText.isEmpty())
        {
            continue;
        }
        bool indexOk = false;
        bool valueOk = false;
        const double pixel = indexText.toDouble(&indexOk);
        const double value = valueText.toDouble(&valueOk);
        if (!indexOk || !valueOk)
        {
            if (error)
            {
                *error = QStringLiteral("Row %1: both Pixel and %2 must be numbers.")
                             .arg(row + 1)
                             .arg(AxisCalibration::valueName(m_unit));
            }
            return {};
        }
        points.append(AxisCalibration::Point{pixel - 1.0, value});
    }
    return points;
}

void AxisDialog::onAddRow()
{
    const int row = m_table->rowCount();
    m_table->insertRow(row);
    m_table->setItem(row, 0, new QTableWidgetItem(QString()));
    m_table->setItem(row, 1, new QTableWidgetItem(QString()));
    m_table->setCurrentCell(row, 0);
    m_table->editItem(m_table->item(row, 0));
    updatePreview();
}

void AxisDialog::onRemoveRow()
{
    std::set<int> rows;
    const QModelIndexList selected = m_table->selectionModel()->selectedRows();
    for (const QModelIndex &index : selected)
    {
        rows.insert(index.row());
    }
    if (rows.empty() && m_table->currentRow() >= 0)
    {
        rows.insert(m_table->currentRow());
    }
    for (auto it = rows.rbegin(); it != rows.rend(); ++it)
    {
        m_table->removeRow(*it);
    }
    updatePreview();
}

void AxisDialog::onImportCsv()
{
    const QString directory = AppSettings::lastOpenDirectory();
    const QString path = QFileDialog::getOpenFileName(
        this, QStringLiteral("Import Axis Calibration"), directory,
        QStringLiteral("CSV files (*.csv);;All files (*)"));
    if (path.isEmpty())
    {
        return;
    }

    QVector<AxisCalibration::Point> points;
    QString error;
    if (!AxisCalibrationCsv::load(path, &points, &error))
    {
        QMessageBox::warning(this, QStringLiteral("Import Failed"), error);
        return;
    }

    AppSettings::setLastOpenDirectory(QFileInfo(path).absolutePath());
    setTablePoints(points);
    storeCurrentDataset();
    updatePreview();
}

void AxisDialog::onExportCsv()
{
    if (m_unit == AxisCalibration::Unit::Index)
    {
        return;
    }

    QString error;
    const QVector<AxisCalibration::Point> points = tablePoints(&error);
    if (!error.isEmpty())
    {
        QMessageBox::warning(this, QStringLiteral("Invalid Calibration"), error);
        return;
    }
    if (points.isEmpty())
    {
        QMessageBox::warning(this, QStringLiteral("Export Failed"),
                             QStringLiteral("There are no calibration points to export."));
        return;
    }

    QString path = QFileDialog::getSaveFileName(
        this, QStringLiteral("Export Axis Calibration"), AppSettings::lastSaveAsDirectory(),
        QStringLiteral("CSV files (*.csv);;All files (*)"));
    if (path.isEmpty())
    {
        return;
    }
    if (!path.endsWith(QStringLiteral(".csv"), Qt::CaseInsensitive))
    {
        path += QStringLiteral(".csv");
    }
    if (!AxisCalibrationCsv::save(path, points, m_unit, &error))
    {
        QMessageBox::warning(this, QStringLiteral("Export Failed"), error);
        return;
    }
    AppSettings::setLastSaveAsDirectory(QFileInfo(path).absolutePath());
    m_hintLabel->setText(
        QStringLiteral("Exported %1 calibration point(s).").arg(points.size()));
}

bool AxisDialog::buildCalibration(AxisCalibration *calibration)
{
    QString error;
    QVector<AxisCalibration::Point> points;
    int degree = 0;

    if (m_unit != AxisCalibration::Unit::Index)
    {
        points = tablePoints(&error);
        if (!error.isEmpty())
        {
            QMessageBox::warning(this, QStringLiteral("Invalid Calibration"), error);
            return false;
        }
        degree = m_degreeSpin->value();
    }

    if (!calibration->fit(m_unit, points, degree, &error))
    {
        QMessageBox::warning(this, QStringLiteral("Invalid Calibration"), error);
        return false;
    }

    if (m_unit != AxisCalibration::Unit::Index)
    {
        Dataset &dataset = datasetFor(m_unit);
        dataset.points = points;
        dataset.degree = degree;
    }
    return true;
}

bool AxisDialog::buildSettings(Settings *settings)
{
    AxisCalibration calibration;
    if (!buildCalibration(&calibration)) {
        return false;
    }

    const int xMode = spectrumXRangeMode();
    const int yMode = spectrumYRangeMode();
    if (xMode == 1 && spectrumXMin() >= spectrumXMax()) {
        QMessageBox::warning(this, QStringLiteral("Invalid Range"),
                             QStringLiteral("Spectrum X axis minimum must be less than maximum."));
        return false;
    }
    if (yMode == 1 && spectrumYMin() >= spectrumYMax()) {
        QMessageBox::warning(this, QStringLiteral("Invalid Range"),
                             QStringLiteral("Spectrum Y axis minimum must be less than maximum."));
        return false;
    }

    settings->showImageAxes = imageAxesVisible();
    settings->calibration = calibration;
    settings->spectrumXRangeMode = xMode;
    settings->spectrumXMin = spectrumXMin();
    settings->spectrumXMax = spectrumXMax();
    settings->spectrumYRangeMode = yMode;
    settings->spectrumYMin = spectrumYMin();
    settings->spectrumYMax = spectrumYMax();
    settings->spectrumYScaleFactor = spectrumYScaleFactor();
    return true;
}

void AxisDialog::onApply()
{
    Settings settings;
    if (!buildSettings(&settings)) {
        return;
    }
    emit settingsApplied(settings);
    m_hintLabel->setText(
        QStringLiteral("Applied X axis unit: %1.")
            .arg(AxisCalibration::unitName(settings.calibration.unit())));
}

void AxisDialog::onOk()
{
    Settings settings;
    if (!buildSettings(&settings)) {
        return;
    }
    emit settingsApplied(settings);
    accept();
}
