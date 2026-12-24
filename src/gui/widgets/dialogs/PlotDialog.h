#ifndef PLOTDIALOG_H
#define PLOTDIALOG_H

#include <QDialog>

class QCheckBox;
class QComboBox;
class QGroupBox;

//! View -> Plot：把原来分散在 Display Style 和 Scale 里的绘图外观设置
//! 集中到一个窗口，并按 Image / Spectrum 分组。改动立即生效。
class PlotDialog : public QDialog
{
    Q_OBJECT
public:
    explicit PlotDialog(QWidget *parent = nullptr);
    ~PlotDialog() override;

    void setImageFillWindow(bool fill);
    bool imageFillWindow() const;

    void setColorScaleVisible(bool visible);
    bool isColorScaleVisible() const;

    void setImageColorMap(int map);
    int imageColorMap() const;

    void setImageIntensityScale(int type);
    int imageIntensityScale() const;

    void setImageColorScaleMode(int mode);
    int imageColorScaleMode() const;

    void setSpectrumLineStyle(int style);
    int spectrumLineStyle() const;

    void setSpectrumScaleType(int type);
    int spectrumScaleType() const;

signals:
    void imageFillWindowChanged(bool fill);
    void colorScaleToggled(bool visible);
    void imageColorMapChanged(int map);
    void imageIntensityScaleChanged(int type);
    void imageColorScaleModeChanged(int mode);
    void spectrumLineStyleChanged(int style);
    void spectrumScaleTypeChanged(int type);

private:
    void setupUi();
    void createImageGroup();
    void createSpectrumGroup();

    QGroupBox *m_imageGroup = nullptr;
    QGroupBox *m_spectrumGroup = nullptr;
    QCheckBox *m_imageFillWindowCheck = nullptr;
    QCheckBox *m_showColorScaleCheck = nullptr;
    QComboBox *m_imageColorMapCombo = nullptr;
    QComboBox *m_imageIntensityScaleCombo = nullptr;
    QComboBox *m_imageColorScaleModeCombo = nullptr;
    QComboBox *m_spectrumLineStyleCombo = nullptr;
    QComboBox *m_spectrumScaleTypeCombo = nullptr;
};

#endif // PLOTDIALOG_H
