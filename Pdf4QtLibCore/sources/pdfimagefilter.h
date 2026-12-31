// pdfimagefilter.h | Pdf4QtLibCore/sources/pdfimagefilter.h | rev 1.10.0
#ifndef PDFIMAGEFILTER_H
#define PDFIMAGEFILTER_H

#include "pdfglobal.h"

#include <QImage>

namespace pdf
{

/// A display effect applied to decoded source pixels before any zoom resampling.
struct PDF4QTLIBCORESHARED_EXPORT PDFImageFilter
{
    enum class Type
    {
        None,
        Box,
        FastGuided,
        FastBilateral,
        PermutohedralBilateral,
        Propagated,
        ContrastAdaptiveSharpening,
        DomainTransformSharpening
    };

    enum class Strength { Low, Medium, High };

    Type type = Type::None;
    Strength strength = Strength::Medium;
    auto operator<=>(const PDFImageFilter&) const = default;

    /// Returns a filtered copy or the unchanged input when no effect can be applied.
    QImage apply(const QImage& image) const;
};

} // namespace pdf

#endif // PDFIMAGEFILTER_H
