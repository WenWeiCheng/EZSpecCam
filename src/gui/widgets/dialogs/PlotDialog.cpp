#include "PlotDialog.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QVBoxLayout>

PlotDialog::PlotDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle("Plot");
    setModal(false);
    setMinimumWidth(320);

    setupUi();
}

PlotDialog::~PlotDialog()
{
}

void PlotDialog::setupUi()
{
    QVBoxLayout *mainLayout = new QVBoxLayout(this);

    createImageGroup();
    createSpectrumGroup();

    mainLayout->addWidget(m_imageGroup);
    mainLayout->addWidget(m_spectrumGroup);
    mainLayout->addStretch();
}

void PlotDialog::createImageGroup()
{
    m_imageGroup = new QGroupBox("Image", this);
    m_imageGroup->setObjectName(QStringLiteral("plotImageGroup"));

    QFormLayout *layout = new QFormLayout(m_imageGroup);

    m_imageFillWindowCheck = new QCheckBox("Fill Window", m_imageGroup);
    m_imageFillWindowCheck->setObjectName(QStringLiteral("plotImageFillWindowCheck"));
    layout->addRow(m_imageFillWindowCheck);

    m_imageColorMapCombo = new QComboBox(m_imageGroup);
    m_imageColorMapCombo->setObjectName(QStringLiteral("plotImageColorMapCombo"));
    m_imageColorMapCombo->addItem("Grayscale", 0);
    m_imageColorMapCombo->addItem("Hot", 1);
    m_imageColorMapCombo->addItem("Cold", 2);
    m_imageColorMapCombo->addItem("Night", 3);
    m_imageColorMapCombo->addItem("Candy", 4);
    m_imageColorMapCombo->addItem("Geography", 5);
    m_imageColorMapCombo->addItem("Ion", 6);
    m_imageColorMapCombo->addItem("Thermal", 7);
    m_imageColorMapCombo->addItem("Polar", 8);
    m_imageColorMapCombo->addItem("Spectrum", 9);
    m_imageColorMapCombo->addItem("Jet", 10);
    layout->addRow("Color Map:", m_imageColorMapCombo);

    m_showColorScaleCheck = new QCheckBox("Show Color Scale", m_imageGroup);
    m_showColorScaleCheck->setObjectName(QStringLiteral("plotColorScaleVisibleCheck"));
    m_showColorScaleCheck->setChecked(true);
    layout->addRow(m_showColorScaleCheck);

    m_imageIntensityScaleCombo = new QComboBox(m_imageGroup);
    m_imageIntensityScaleCombo->setObjectName(QStringLiteral("plotImageIntensityScaleCombo"));
    m_imageIntensityScaleCombo->addItem("Linear", 0);
    m_imageIntensityScaleCombo->addItem("Log", 1);
    layout->addRow("Intensity Scale:", m_imageIntensityScaleCombo);

    m_imageColorScaleModeCombo = new QComboBox(m_imageGroup);
    m_imageColorScaleModeCombo->setObjectName(QStringLiteral("plotImageColorScaleModeCombo"));
    m_imageColorScaleModeCombo->addItem("Auto (min-max)", 0);
    m_imageColorScaleModeCombo->addItem("8-bit (0-255)", 1);
    m_imageColorScaleModeCombo->addItem("16-bit (0-65535)", 2);
    layout->addRow("Color Scale Range:", m_imageColorScaleModeCombo);

    connect(m_imageFillWindowCheck, &QCheckBox::toggled,
            this, &PlotDialog::imageFillWindowChanged);
    connect(m_showColorScaleCheck, &QCheckBox::toggled,
            this, &PlotDialog::colorScaleToggled);
    connect(m_imageColorMapCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [this](int) { emit imageColorMapChanged(imageColorMap()); });
    connect(m_imageIntensityScaleCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [this](int) { emit imageIntensityScaleChanged(imageIntensityScale()); });
    connect(m_imageColorScaleModeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [this](int) { emit imageColorScaleModeChanged(imageColorScaleMode()); });
}

void PlotDialog::createSpectrumGroup()
{
    m_spectrumGroup = new QGroupBox("Spectrum", this);
    m_spectrumGroup->setObjectName(QStringLiteral("plotSpectrumGroup"));

    QFormLayout *layout = new QFormLayout(m_spectrumGroup);

    m_spectrumLineStyleCombo = new QComboBox(m_spectrumGroup);
    m_spectrumLineStyleCombo->setObjectName(QStringLiteral("plotSpectrumLineStyleCombo"));
    m_spectrumLineStyleCombo->addItem("Line", 0);
    m_spectrumLineStyleCombo->addItem("Line + Points", 1);
    m_spectrumLineStyleCombo->addItem("Points", 2);
    layout->addRow("Line Style:", m_spectrumLineStyleCombo);

    m_spectrumScaleTypeCombo = new QComboBox(m_spectrumGroup);
    m_spectrumScaleTypeCombo->setObjectName(QStringLiteral("plotSpectrumScaleTypeCombo"));
    m_spectrumScaleTypeCombo->addItem("Linear", 0);
    m_spectrumScaleTypeCombo->addItem("Log", 1);
    layout->addRow("Intensity Scale:", m_spectrumScaleTypeCombo);

    connect(m_spectrumLineStyleCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [this](int) { emit spectrumLineStyleChanged(spectrumLineStyle()); });
    connect(m_spectrumScaleTypeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [this](int) { emit spectrumScaleTypeChanged(spectrumScaleType()); });
}

void PlotDialog::setImageFillWindow(bool fill)
{
    m_imageFillWindowCheck->blockSignals(true);
    m_imageFillWindowCheck->setChecked(fill);
    m_imageFillWindowCheck->blockSignals(false);
}

bool PlotDialog::imageFillWindow() const
{
    return m_imageFillWindowCheck->isChecked();
}

void PlotDialog::setColorScaleVisible(bool visible)
{
    m_showColorScaleCheck->blockSignals(true);
    m_showColorScaleCheck->setChecked(visible);
    m_showColorScaleCheck->blockSignals(false);
}

bool PlotDialog::isColorScaleVisible() const
{
    return m_showColorScaleCheck->isChecked();
}

void PlotDialog::setImageColorMap(int map)
{
    const int index = m_imageColorMapCombo->findData(map);
    if (index >= 0) {
        m_imageColorMapCombo->blockSignals(true);
        m_imageColorMapCombo->setCurrentIndex(index);
        m_imageColorMapCombo->blockSignals(false);
    }
}

int PlotDialog::imageColorMap() const
{
    return m_imageColorMapCombo->currentData().toInt();
}

void PlotDialog::setImageIntensityScale(int type)
{
    const int index = m_imageIntensityScaleCombo->findData(type);
    if (index >= 0) {
        m_imageIntensityScaleCombo->blockSignals(true);
        m_imageIntensityScaleCombo->setCurrentIndex(index);
        m_imageIntensityScaleCombo->blockSignals(false);
    }
}

int PlotDialog::imageIntensityScale() const
{
    return m_imageIntensityScaleCombo->currentData().toInt();
}

void PlotDialog::setImageColorScaleMode(int mode)
{
    const int index = m_imageColorScaleModeCombo->findData(mode);
    if (index >= 0) {
        m_imageColorScaleModeCombo->blockSignals(true);
        m_imageColorScaleModeCombo->setCurrentIndex(index);
        m_imageColorScaleModeCombo->blockSignals(false);
    }
}

int PlotDialog::imageColorScaleMode() const
{
    return m_imageColorScaleModeCombo->currentData().toInt();
}

void PlotDialog::setSpectrumLineStyle(int style)
{
    const int index = m_spectrumLineStyleCombo->findData(style);
    if (index >= 0) {
        m_spectrumLineStyleCombo->blockSignals(true);
        m_spectrumLineStyleCombo->setCurrentIndex(index);
        m_spectrumLineStyleCombo->blockSignals(false);
    }
}

int PlotDialog::spectrumLineStyle() const
{
    return m_spectrumLineStyleCombo->currentData().toInt();
}

void PlotDialog::setSpectrumScaleType(int type)
{
    const int index = m_spectrumScaleTypeCombo->findData(type);
    if (index >= 0) {
        m_spectrumScaleTypeCombo->blockSignals(true);
        m_spectrumScaleTypeCombo->setCurrentIndex(index);
        m_spectrumScaleTypeCombo->blockSignals(false);
    }
}

int PlotDialog::spectrumScaleType() const
{
    return m_spectrumScaleTypeCombo->currentData().toInt();
}
