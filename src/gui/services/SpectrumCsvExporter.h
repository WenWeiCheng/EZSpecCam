#ifndef SPECTRUMCSVEXPORTER_H
#define SPECTRUMCSVEXPORTER_H

#include <QString>
#include <QVector>

//! Write the currently displayed spectrum (x axis coordinate + intensity) to CSV.
//!
//! Kept out of MainWindow so the file format can be tested without constructing
//! a window. The x values are whatever the spectrum view is displaying, so an
//! axis calibration is already reflected in the exported file.
namespace SpectrumCsvExporter
{

//! @p xLabel is the CSV header of the x column ("Index", "Wavelength", ...).
bool write(const QString &filePath, const QVector<double> &xValues,
           const QVector<double> &intensity, const QString &xLabel,
           QString *error = nullptr);

} // namespace SpectrumCsvExporter

#endif // SPECTRUMCSVEXPORTER_H
