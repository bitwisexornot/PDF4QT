// readersettings.h | Pdf4QtApp/readersettings.h | rev 1.10.0
#ifndef READERSETTINGS_H
#define READERSETTINGS_H

#include "pdfimagefilter.h"

#include <QByteArray>
#include <QString>

namespace pdf
{

struct ReaderSettings
{
    enum class Layout { Single, Continuous, Facing };
    enum class Zoom { Width, Height, Page, Percent };

    bool maximized = true;
    bool fullScreen = false;
    bool showContents = false;
    int rotationDegrees = 0;
    Layout layout = Layout::Single;
    bool right = false;
    bool autoCrop = false;
    bool selectText = false;
    Zoom zoom = Zoom::Width;
    int zoomPercent = 100;
    PDFImageFilter filter;

    bool operator==(const ReaderSettings&) const = default;
};

/// Only the main executable opens its settings. Tests can supply a temporary file.
class ReaderSettingsFile
{
public:
    explicit ReaderSettingsFile(QString path);
    ReaderSettings settings() const { return m_settings; }
    bool save(const ReaderSettings& current) const;

private:
    QString m_path;
    QByteArray m_original;
    ReaderSettings m_settings;
    bool m_exists = false;
    bool m_canSave = false;
};

} // namespace pdf

#endif
