// pdfblpainter.cpp | Pdf4QtLibCore/sources/pdfblpainter.cpp | rev 1.10.0
// MIT License
//
// Copyright (c) 2018-2026 Jakub Melka and Contributors
//
// Permission is hereby granted, free of charge, to any person obtaining a copy
// of this software and associated documentation files (the "Software"), to deal
// in the Software without restriction, including without limitation the rights
// to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
// copies of the Software, and to permit persons to whom the Software is
// furnished to do so, subject to the following conditions:
//
// The above copyright notice and this permission notice shall be included in all
// copies or substantial portions of the Software.
//
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
// IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
// FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
// AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
// LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
// OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
// SOFTWARE.

#include "pdfblpainter.h"
#include "pdfpathboolean.h"

#include <QThread>
#include <QPainterPath>
#include <QPaintEngine>
#include <QPainterPathStroker>

#include <utility>

#include <blend2d/blend2d.h>

namespace pdf
{

class PDFBLPaintEngine : public QPaintEngine
{
public:
    explicit PDFBLPaintEngine(QImage& qtOffscreenBuffer, bool isMultithreaded);

    virtual bool begin(QPaintDevice*) override;
    virtual bool end() override;
    virtual void updateState(const QPaintEngineState& updatedState) override;
    virtual void drawRects(const QRect* rects, int rectCount) override;
    virtual void drawRects(const QRectF* rects, int rectCount) override;
    virtual void drawLines(const QLine* lines, int lineCount) override;
    virtual void drawLines(const QLineF* lines, int lineCount) override;
    virtual void drawEllipse(const QRectF& r) override;
    virtual void drawEllipse(const QRect& r) override;
    virtual void drawPath(const QPainterPath& path) override;
    virtual void drawPoints(const QPointF* points, int pointCount) override;
    virtual void drawPoints(const QPoint* points, int pointCount) override;
    virtual void drawPolygon(const QPointF* points, int pointCount, PolygonDrawMode mode) override;
    virtual void drawPolygon(const QPoint* points, int pointCount, PolygonDrawMode mode) override;
    virtual void drawPixmap(const QRectF& r, const QPixmap& pm, const QRectF& sr) override;
    virtual void drawTextItem(const QPointF& p, const QTextItem& textItem) override;
    virtual void drawTiledPixmap(const QRectF& r, const QPixmap& pixmap, const QPointF& s) override;
    virtual void drawImage(const QRectF& r, const QImage& pm, const QRectF& sr, Qt::ImageConversionFlags flags) override;
    virtual Type type() const override;

    static PaintEngineFeatures getStaticFeatures();

private:

    /// Get BL matrix from transformation
    static BLMatrix2D getBLMatrix(QTransform transform);

    static BLPoint getBLPoint(const QPointF& point);

    /// Get BL rect from regular rect
    static BLRectI getBLRect(QRect rect);

    /// Get BL rect from regular rect
    static BLRect getBLRect(QRectF rect);

    /// Get BL path from path
    static BLPath getBLPath(const QPainterPath& path);

    /// Set pen to the context. The context never gets a dash array: the stroker
    /// of Blend2D does not draw dashes, and its asynchronous rendering copies the
    /// stroke options into a shared state of the render jobs, which is never
    /// destroyed, so the dash array of every dashed stroke leaked. The dashes are
    /// stroked by strokeDashedPath.
    static void setBLPen(BLContext& context, const QPen& pen);

    /// Strokes the path by the current dashed or cosmetic pen: the outline of the
    /// dashes (QPainterPathStroker) is filled by the color of the pen. A cosmetic pen
    /// (width 0, or QPen::setCosmetic) has its width and its dashes in device pixels at
    /// every zoom, as QPainter draws it: the outline is made of the path mapped to the
    /// device and it is filled without the transform. A solid cosmetic pen is stroked
    /// natively in the device space (no outline).
    void strokeDashedPath(const QPainterPath& path);

    /// Largest number of dashes of one dashed stroke (a stroke of more dashes is solid)
    static constexpr qreal MAXIMUM_DASH_COUNT = 100000.0;

    /// The current pen is dashed
    bool isStrokeDashed() const { return m_currentPen.style() > Qt::SolidLine && m_currentPen.style() <= Qt::CustomDashLine; }

    /// The current pen is stroked by its outline (strokeDashedPath): a dashed pen, or a
    /// cosmetic pen - the stroker of Blend2D draws nothing for the width 0 and it would
    /// scale a cosmetic width by the zoom
    bool isStrokeOutlined() const { return isStrokeDashed() || m_currentPen.isCosmetic(); }

    /// Set brush to the context
    static void setBLBrush(BLContext& context, const QBrush& brush);

    /// Returns composition operator
    static BLCompOp getBLCompOp(QPainter::CompositionMode mode);

    /// Creates a Blend2D image, which shares the pixels of the image (in the format
    /// QImage::Format_ARGB32_Premultiplied) instead of copying them. The image is held
    /// by Blend2D until it does not need the pixels anymore - a multithreaded context
    /// draws them later, in its worker threads, after the image has been passed to it.
    /// \param blImage Created Blend2D image
    /// \param image Image to be shared
    static bool createSharedBLImage(BLImage& blImage, const QImage& image);

    /// Releases the image held by the Blend2D image \sa createSharedBLImage
    static void BL_CDECL destroySharedBLImage(void* impl, void* externalData, void* userData) noexcept;

    void drawPathImpl(const QPainterPath& path, bool enableStroke, bool enableFill, bool forceFill = false);

    void setFillRule(Qt::FillRule fillRule);
    void setPathFillMode(PolygonDrawMode mode, QPainterPath& path);
    void updateClipping(std::optional<QRegion> clipRegion,
                        std::optional<QPainterPath> clipPath,
                        Qt::ClipOperation clipOperation);
    void applyNativeClip();

    bool isStrokeActive() const { return m_currentPen.style() != Qt::NoPen; }
    bool isFillActive() const { return m_currentBrush.style() != Qt::NoBrush; }

    enum class ClipMode
    {
        NoClip,
        NotVisible,
        NeedsResolve
    };

    ClipMode resolveClipping(const QLineF& line) const;
    ClipMode resolveClipping(const QPointF& point) const;
    ClipMode resolveClipping(const QRectF& rect) const;
    ClipMode resolveClipping(const QPainterPath& path) const;

    QImage& m_qtOffscreenBuffer;
    std::optional<BLContext> m_blContext;
    std::optional<BLImage> m_blOffscreenBuffer;
    bool m_isMultithreaded;

    QPen m_currentPen;
    QBrush m_currentBrush;
    QTransform m_currentTransform;

    bool m_currentIsClipEnabled = false;
    bool m_clipSingleRect = false;
    std::optional<QPainterPath> m_finalClipPath;
    QRectF m_finalClipPathBoundingBox;
};

PDFBLPaintDevice::PDFBLPaintDevice(QImage& offscreenBuffer, bool isMultithreaded) :
    m_offscreenBuffer(offscreenBuffer),
    m_paintEngine(new PDFBLPaintEngine(offscreenBuffer, isMultithreaded))
{

}

PDFBLPaintDevice::~PDFBLPaintDevice()
{
    delete m_paintEngine;
    m_paintEngine = nullptr;
}

int PDFBLPaintDevice::devType() const
{
    return QInternal::CustomRaster;
}

QPaintEngine* PDFBLPaintDevice::paintEngine() const
{
    return m_paintEngine;
}

int PDFBLPaintDevice::metric(PaintDeviceMetric metric) const
{
    switch (metric)
    {
    case QPaintDevice::PdmWidth:
        return m_offscreenBuffer.width();
    case QPaintDevice::PdmHeight:
        return m_offscreenBuffer.height();
    case QPaintDevice::PdmWidthMM:
        return m_offscreenBuffer.widthMM();
    case QPaintDevice::PdmHeightMM:
        return m_offscreenBuffer.heightMM();
    case QPaintDevice::PdmNumColors:
        return m_offscreenBuffer.colorCount();
    case QPaintDevice::PdmDepth:
        return m_offscreenBuffer.depth();
    case QPaintDevice::PdmDpiX:
        return m_offscreenBuffer.logicalDpiX();
    case QPaintDevice::PdmDpiY:
        return m_offscreenBuffer.logicalDpiY();
    case QPaintDevice::PdmPhysicalDpiX:
        return m_offscreenBuffer.physicalDpiX();
    case QPaintDevice::PdmPhysicalDpiY:
        return m_offscreenBuffer.physicalDpiY();
    case QPaintDevice::PdmDevicePixelRatio:
        return m_offscreenBuffer.devicePixelRatio();
    case QPaintDevice::PdmDevicePixelRatioScaled:
        // Jakub Melka: the metric is the device pixel ratio multiplied by the scale, not
        // the scale itself. QPainter divides it back by the scale, so reporting the scale
        // alone would tell the painter, that the ratio is one, and the painting would then
        // happen in the logical pixels instead of in the real ones.
        return qRound(m_offscreenBuffer.devicePixelRatioF() * QPaintDevice::devicePixelRatioFScale());
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
    case QPaintDevice::PdmDevicePixelRatioF_EncodedA:
    case QPaintDevice::PdmDevicePixelRatioF_EncodedB:
        return QPaintDevice::encodeMetricF(metric, m_offscreenBuffer.devicePixelRatio());
#endif
    default:
        Q_ASSERT(false);
        break;
    }

    return 0;
}

PDFBLPaintEngine::PDFBLPaintEngine(QImage& qtOffscreenBuffer, bool isMultithreaded) :
    QPaintEngine(getStaticFeatures()),
    m_qtOffscreenBuffer(qtOffscreenBuffer),
    m_isMultithreaded(isMultithreaded)
{

}

bool PDFBLPaintEngine::begin(QPaintDevice*)
{
    if (isActive() || m_qtOffscreenBuffer.format() != QImage::Format_ARGB32_Premultiplied)
    {
        return false;
    }

    // Detach before borrowing the storage. A failed allocation must never
    // leave a paint context referring to an empty or shared buffer.
    uchar* pixels = m_qtOffscreenBuffer.bits();
    if (!pixels)
    {
        return false;
    }

    m_blContext.emplace();
    m_blOffscreenBuffer.emplace();

    BLContextCreateInfo info{};

    if (m_isMultithreaded)
    {
        info.flags = BL_CONTEXT_CREATE_FLAG_FALLBACK_TO_SYNC;
        info.thread_count = qMax(1, QThread::idealThreadCount());
    }

    if (m_blOffscreenBuffer->create_from_data_mut(m_qtOffscreenBuffer.width(), m_qtOffscreenBuffer.height(),
                                                 BL_FORMAT_PRGB32, pixels, m_qtOffscreenBuffer.bytesPerLine()) == BL_SUCCESS &&
        m_blContext->begin(m_blOffscreenBuffer.value(), info) == BL_SUCCESS &&
        m_blContext->clear_all() == BL_SUCCESS)
    {
        m_blContext->set_rendering_quality(BL_RENDERING_QUALITY_ANTIALIAS);
        // Blend2D samples image patterns independently of Qt's SmoothPixmapTransform.
        // Keep fractional placement and any remaining transform filtered.
        m_blContext->set_pattern_quality(BL_PATTERN_QUALITY_BILINEAR);

        // Jakub Melka: the device pixel ratio is deliberately not applied here. The paint
        // device reports it to the painter (see PDFBLPaintDevice::metric), so the painter
        // already delivers the transformations in the real pixels of the offscreen buffer.
        // Applying it here as well would scale everything twice.

        setBLPen(m_blContext.value(), m_currentPen);
        setBLBrush(m_blContext.value(), m_currentBrush);
        return true;
    }
    else
    {
        m_blContext.reset();
        m_blOffscreenBuffer.reset();
    }

    return false;
}

bool PDFBLPaintEngine::end()
{
    if (!isActive())
    {
        return false;
    }

    const bool success = m_blContext->end() == BL_SUCCESS;
    m_blContext.reset();
    m_blOffscreenBuffer.reset();
    return success;
}

void PDFBLPaintEngine::updateState(const QPaintEngineState& updatedState)
{
    if (updatedState.state().testFlag(QPaintEngine::DirtyPen))
    {
        m_currentPen = updatedState.pen();
        setBLPen(m_blContext.value(), updatedState.pen());
    }

    if (updatedState.state().testFlag(QPaintEngine::DirtyBrush))
    {
        m_currentBrush = updatedState.brush();
        setBLBrush(m_blContext.value(), updatedState.brush());
    }

    if (updatedState.state().testFlag(QPaintEngine::DirtyCompositionMode))
    {
        m_blContext->set_comp_op(getBLCompOp(updatedState.compositionMode()));
    }

    if (updatedState.state().testFlag(QPaintEngine::DirtyOpacity))
    {
        m_blContext->set_global_alpha(updatedState.opacity());
    }

    if (updatedState.state().testFlag(QPaintEngine::DirtyTransform))
    {
        m_currentTransform = updatedState.transform();
        m_blContext->set_transform(getBLMatrix(updatedState.transform()));
    }

    if (updatedState.state().testFlag(QPaintEngine::DirtyClipEnabled))
    {
        m_currentIsClipEnabled = updatedState.isClipEnabled();
    }

    if (updatedState.state().testFlag(QPaintEngine::DirtyHints))
    {
        // Do nothing
    }

    if (updatedState.state().testAnyFlags(QPaintEngine::DirtyClipPath | QPaintEngine::DirtyClipRegion))
    {
        std::optional<QRegion> clipRegion;
        std::optional<QPainterPath> clipPath;

        if (updatedState.state().testFlag(QPaintEngine::DirtyClipRegion))
        {
            clipRegion = updatedState.clipRegion();
        }

        if (updatedState.state().testFlag(QPaintEngine::DirtyClipPath))
        {
            clipPath = updatedState.clipPath();
        }

        updateClipping(std::move(clipRegion), std::move(clipPath), updatedState.clipOperation());
    }

    if (updatedState.state().testAnyFlags(QPaintEngine::DirtyClipEnabled | QPaintEngine::DirtyClipPath | QPaintEngine::DirtyClipRegion))
    {
        applyNativeClip();
    }
}

void PDFBLPaintEngine::drawRects(const QRect* rects, int rectCount)
{
    QRect boundingRect;

    BLArray<BLRectI> blRects;
    blRects.reserve(rectCount);

    for (int i = 0; i < rectCount; ++i)
    {
        boundingRect = boundingRect.united(rects[i]);
        blRects.append(getBLRect(rects[i]));
    }

    QRect mappedBoundingRect = m_currentTransform.mapRect(boundingRect);
    ClipMode clipMode = resolveClipping(mappedBoundingRect);
    switch (clipMode)
    {
        case ClipMode::NoClip:
            break;

        case ClipMode::NotVisible:
            return;

        case ClipMode::NeedsResolve:
        {
            for (int i = 0; i < rectCount; ++i)
            {
                QPainterPath path;
                path.addRect(rects[i]);
                drawPathImpl(path, true, true);
            }
            return;
        }
    }

    if (isFillActive())
    {
        m_blContext->fill_rect_array(blRects.span());
    }

    if (isStrokeActive())
    {
        if (isStrokeOutlined())
        {
            QPainterPath path;
            for (int i = 0; i < rectCount; ++i)
            {
                path.addRect(rects[i]);
            }
            strokeDashedPath(path);
        }
        else
        {
            m_blContext->stroke_rect_array(blRects.span());
        }
    }
}

void PDFBLPaintEngine::drawRects(const QRectF* rects, int rectCount)
{
    QRectF boundingRect;

    BLArray<BLRect> blRects;
    blRects.reserve(rectCount);

    for (int i = 0; i < rectCount; ++i)
    {
        boundingRect = boundingRect.united(rects[i]);
        blRects.append(getBLRect(rects[i]));
    }

    QRectF mappedBoundingRect = m_currentTransform.mapRect(boundingRect);
    ClipMode clipMode = resolveClipping(mappedBoundingRect);
    switch (clipMode)
    {
        case ClipMode::NoClip:
            break;

        case ClipMode::NotVisible:
            return;

        case ClipMode::NeedsResolve:
        {
            for (int i = 0; i < rectCount; ++i)
            {
                QPainterPath path;
                path.addRect(rects[i]);
                drawPathImpl(path, true, true);
            }
            return;
        }
    }

    if (isFillActive())
    {
        m_blContext->fill_rect_array(blRects.span());
    }

    if (isStrokeActive())
    {
        if (isStrokeOutlined())
        {
            QPainterPath path;
            for (int i = 0; i < rectCount; ++i)
            {
                path.addRect(rects[i]);
            }
            strokeDashedPath(path);
        }
        else
        {
            m_blContext->stroke_rect_array(blRects.span());
        }
    }
}

void PDFBLPaintEngine::drawLines(const QLine* lines, int lineCount)
{
    if (!isStrokeActive())
    {
        return;
    }

    for (int i = 0; i < lineCount; ++i)
    {
        const QLine& line = lines[i];
        ClipMode clipMode = resolveClipping(m_currentTransform.map(line));

        switch (clipMode)
        {
            case ClipMode::NoClip:
                // Do as normal
                break;

            case ClipMode::NotVisible:
                // Graphics is not visible
                return;

            case ClipMode::NeedsResolve:
            {
                QLineF lineF = line.toLineF();
                if (m_finalClipPath->isEmpty() || qFuzzyIsNull(lineF.length()))
                {
                    return;
                }

                QLineF normalVectorLine = lineF.normalVector().unitVector();
                QPointF normalVector = normalVectorLine.p2() - normalVectorLine.p1();
                qreal widthF = m_currentPen.widthF() * 0.5;

                QPainterPath path;
                path.moveTo(lineF.p1() + normalVector * widthF);
                path.lineTo(lineF.p2() + normalVector * widthF);
                path.lineTo(lineF.p2() - normalVector * widthF);
                path.lineTo(lineF.p1() - normalVector * widthF);
                path.closeSubpath();

                drawPathImpl(path, true, false);
                return;
            }
        }

        if (isStrokeOutlined())
        {
            QPainterPath path;
            path.moveTo(line.p1());
            path.lineTo(line.p2());
            strokeDashedPath(path);
        }
        else
        {
            m_blContext->stroke_line(line.x1(), line.y1(), line.x2(), line.y2());
        }
    }
}

void PDFBLPaintEngine::drawLines(const QLineF* lines, int lineCount)
{
    if (!isStrokeActive())
    {
        return;
    }

    for (int i = 0; i < lineCount; ++i)
    {
        const QLineF& line = lines[i];

        ClipMode clipMode = resolveClipping(m_currentTransform.map(line));
        switch (clipMode)
        {
            case ClipMode::NoClip:
                // Do as normal
                break;

            case ClipMode::NotVisible:
                // Graphics is not visible
                return;

            case ClipMode::NeedsResolve:
            {
                if (m_finalClipPath->isEmpty() || qFuzzyIsNull(line.length()))
                {
                    return;
                }

                QLineF normalVectorLine = line.normalVector().unitVector();
                QPointF normalVector = normalVectorLine.p2() - normalVectorLine.p1();
                qreal widthF = m_currentPen.widthF() * 0.5;

                QPainterPath path;
                path.moveTo(line.p1() + normalVector * widthF);
                path.lineTo(line.p2() + normalVector * widthF);
                path.lineTo(line.p2() - normalVector * widthF);
                path.lineTo(line.p1() - normalVector * widthF);
                path.closeSubpath();

                drawPathImpl(path, true, false);
                return;
            }
        }

        if (isStrokeOutlined())
        {
            QPainterPath path;
            path.moveTo(line.p1());
            path.lineTo(line.p2());
            strokeDashedPath(path);
        }
        else
        {
            m_blContext->stroke_line(line.x1(), line.y1(), line.x2(), line.y2());
        }
    }
}

void PDFBLPaintEngine::drawEllipse(const QRectF& r)
{
    QPainterPath path;
    path.addEllipse(r);
    drawPathImpl(path, true, true);
}

void PDFBLPaintEngine::drawEllipse(const QRect& r)
{
    QPainterPath path;
    path.addEllipse(r);
    drawPathImpl(path, true, true);
}

void PDFBLPaintEngine::drawPath(const QPainterPath& path)
{
    drawPathImpl(path, true, true);
}

void PDFBLPaintEngine::drawPathImpl(const QPainterPath& path, bool enableStroke, bool enableFill, bool forceFill)
{
    QPainterPath transformedPath = m_currentTransform.map(path);
    ClipMode clipMode = resolveClipping(transformedPath);

    setFillRule(path.fillRule());

    switch (clipMode)
    {
        case ClipMode::NoClip:
            // Do as normal
            break;

        case ClipMode::NotVisible:
            // Graphics is not visible
            return;

        case ClipMode::NeedsResolve:
        {
            if (m_finalClipPath->isEmpty())
            {
                return;
            }

            if ((isFillActive() && enableFill) || forceFill)
            {
                QPainterPath fillPath = PDFPathBoolean::intersect(transformedPath, m_finalClipPath.value());

                if (!fillPath.isEmpty())
                {
                    m_blContext->save();
                    m_blContext->reset_transform();
                    m_blContext->fill_path(getBLPath(fillPath));
                    m_blContext->restore();
                }
            }

            if (isStrokeActive() && enableStroke)
            {
                // A cosmetic pen is stroked in the device space (its width in pixels)
                QPainterPathStroker stroker(m_currentPen);
                const bool isCosmetic = m_currentPen.isCosmetic();
                QPainterPath strokedPath = stroker.createStroke(isCosmetic ? transformedPath : path);
                QPainterPath transformedStrokedPath = isCosmetic ? strokedPath : m_currentTransform.map(strokedPath);
                QPainterPath finalTransformedStrokedPath = PDFPathBoolean::intersect(transformedStrokedPath, m_finalClipPath.value());

                if (!finalTransformedStrokedPath.isEmpty())
                {
                    m_blContext->save();
                    m_blContext->reset_transform();
                    setBLBrush(m_blContext.value(), m_currentPen.brush());
                    m_blContext->fill_path(getBLPath(finalTransformedStrokedPath));
                    m_blContext->restore();
                }
            }

            return;
        }
    }

    BLPath blPath = getBLPath(path);

    if ((isFillActive() && enableFill) || forceFill)
    {
        m_blContext->fill_path(blPath);
    }

    if (isStrokeActive() && enableStroke)
    {
        if (isStrokeOutlined())
        {
            strokeDashedPath(path);
        }
        else
        {
            m_blContext->stroke_path(blPath);
        }
    }
}

void PDFBLPaintEngine::drawPoints(const QPointF* points, int pointCount)
{
    m_blContext->save();
    m_blContext->set_fill_style(BLRgba32(m_currentPen.color().rgba()));

    for (int i = 0; i < pointCount; ++i)
    {
        const QPointF& c = points[i];

        if (resolveClipping(m_currentTransform.map(c)) == ClipMode::NotVisible)
        {
            continue;
        }

        BLEllipse blEllipse(c.x(), c.y(), m_currentPen.widthF() * 0.5, m_currentPen.widthF() * 0.5);
        m_blContext->fill_ellipse(blEllipse);
    }

    m_blContext->restore();
}

void PDFBLPaintEngine::drawPoints(const QPoint* points, int pointCount)
{
    m_blContext->save();
    m_blContext->set_fill_style(BLRgba32(m_currentPen.color().rgba()));

    for (int i = 0; i < pointCount; ++i)
    {
        const QPointF& c = points[i];

        if (resolveClipping(m_currentTransform.map(c)) == ClipMode::NotVisible)
        {
            continue;
        }

        BLEllipse blEllipse(c.x(), c.y(), m_currentPen.widthF() * 0.5, m_currentPen.widthF() * 0.5);
        m_blContext->fill_ellipse(blEllipse);
    }

    m_blContext->restore();
}

void PDFBLPaintEngine::drawPolygon(const QPointF* points, int pointCount, PolygonDrawMode mode)
{
    QPainterPath path;
    QPolygonF polygon;
    polygon.assign(points, points + pointCount);
    path.addPolygon(polygon);
    if (mode != QPaintEngine::PolylineMode)
    {
        // A polygon has the edge from its last point to the first one, addPolygon adds an open path
        path.closeSubpath();
    }

    setPathFillMode(mode, path);

    drawPathImpl(path, true, mode != QPaintEngine::PolylineMode);
}

void PDFBLPaintEngine::drawPolygon(const QPoint* points, int pointCount, PolygonDrawMode mode)
{
    QPainterPath path;
    QPolygonF polygon;
    polygon.assign(points, points + pointCount);
    path.addPolygon(polygon);
    if (mode != QPaintEngine::PolylineMode)
    {
        path.closeSubpath();
    }

    setPathFillMode(mode, path);

    drawPathImpl(path, true, mode != QPaintEngine::PolylineMode);
}

void PDFBLPaintEngine::drawPixmap(const QRectF& r, const QPixmap& pm, const QRectF& sr)
{
    drawImage(r, pm.toImage(), sr, Qt::ImageConversionFlags());
}

void PDFBLPaintEngine::drawTextItem(const QPointF& p, const QTextItem& textItem)
{
    // We will call the base implementation, which will
    // create paths from text and draw these paths.
    QPaintEngine::drawTextItem(p, textItem);
}

void PDFBLPaintEngine::drawTiledPixmap(const QRectF& r, const QPixmap& pixmap, const QPointF& s)
{
    QImage image = pixmap.toImage();

    if (image.format() != QImage::Format_ARGB32_Premultiplied)
    {
        image.convertTo(QImage::Format_ARGB32_Premultiplied);
    }

    int tilesX = qCeil(r.width() / pixmap.width());
    int tilesY = qCeil(r.height() / pixmap.height());

    BLImage blDrawImage;
    if (!createSharedBLImage(blDrawImage, image))
    {
        return;
    }

    for (int x = 0; x < tilesX; ++x)
    {
        for (int y = 0; y < tilesY; ++y)
        {
            QPointF tilePos = QPointF(r.left() + x * pixmap.width() + s.x(),
                                      r.top() + y * pixmap.height() + s.y());

            if (tilePos.x() < r.right() && tilePos.y() < r.bottom())
            {
                m_blContext->blit_image(getBLPoint(tilePos), blDrawImage);
            }
        }
    }
}

void PDFBLPaintEngine::drawImage(const QRectF& r, const QImage& pm, const QRectF& sr, Qt::ImageConversionFlags flags)
{
    Q_UNUSED(flags);

    QRectF transformedRect = m_currentTransform.mapRect(r);
    ClipMode clipMode = resolveClipping(transformedRect);

    if (clipMode == ClipMode::NotVisible)
    {
        return;
    }

    QImage image = pm;

    if (image.format() != QImage::Format_ARGB32_Premultiplied)
    {
        image.convertTo(QImage::Format_ARGB32_Premultiplied);
    }

    if (clipMode == ClipMode::NeedsResolve)
    {
        QImage mask(image.size(), QImage::Format_ARGB32);
        mask.fill(Qt::transparent);

        QPainter maskPainter(&mask);
        maskPainter.setCompositionMode(QPainter::CompositionMode_Source);

        QPainterPath path = m_finalClipPath.value();
        path = m_currentTransform.inverted().map(path);

        maskPainter.fillPath(path, Qt::white);
        maskPainter.end();

        QPainter imagePainter(&image);
        imagePainter.setCompositionMode(QPainter::CompositionMode_DestinationIn);
        imagePainter.drawImage(0, 0, mask);
        imagePainter.end();
    }

    const QRect sourceRect(int(sr.x()), int(sr.y()), int(sr.width()), int(sr.height()));
    if (sourceRect != image.rect())
    {
        image = image.copy(sourceRect);
    }

    if (image.isNull())
    {
        return;
    }

    BLImage blDrawImage;
    if (!createSharedBLImage(blDrawImage, image))
    {
        return;
    }

    // Jakub Melka: the image is drawn as a pattern and not by blit_image. When the clipping
    // is a rectangle with fractional left or top edge (the crop box of a page usually is),
    // the JIT pipeline of Blend2D blits an image, which is not scaled, with a wrong offset
    // of its rows - the image is sheared and the source data can even be read out of their
    // bounds (crash). The pattern is fetched by another pipeline, which is correct.
    BLMatrix2D patternTransform;
    patternTransform.reset(r.width() / image.width(), 0.0, 0.0, r.height() / image.height(), r.x(), r.y());

    BLPattern pattern;
    pattern.create(blDrawImage, BL_EXTEND_MODE_PAD, patternTransform);

    m_blContext->fill_rect(BLRect(r.x(), r.y(), r.width(), r.height()), pattern);
}

QPaintEngine::Type PDFBLPaintEngine::type() const
{
    return User;
}

QPaintEngine::PaintEngineFeatures PDFBLPaintEngine::getStaticFeatures()
{
    return PrimitiveTransform | PixmapTransform | LinearGradientFill |
           RadialGradientFill | ConicalGradientFill | AlphaBlend |
           PorterDuff | PainterPaths | Antialiasing | ConstantOpacity |
           BlendModes | PaintOutsidePaintEvent;
}


BLMatrix2D PDFBLPaintEngine::getBLMatrix(QTransform transform)
{
    BLMatrix2D matrix;
    matrix.reset(transform.m11(), transform.m12(), transform.m21(), transform.m22(), transform.dx(), transform.dy());
    return matrix;
}

BLPoint PDFBLPaintEngine::getBLPoint(const QPointF& point)
{
    return BLPoint(point.x(), point.y());
}

BLRectI PDFBLPaintEngine::getBLRect(QRect rect)
{
    return BLRectI(rect.x(), rect.y(), rect.width(), rect.height());
}

BLRect PDFBLPaintEngine::getBLRect(QRectF rect)
{
    return BLRect(rect.x(), rect.y(), rect.width(), rect.height());
}

BLPath PDFBLPaintEngine::getBLPath(const QPainterPath& path)
{
    BLPath blPath;

    int elementCount = path.elementCount();
    for (int i = 0; i < elementCount; ++i) {
        const QPainterPath::Element& element = path.elementAt(i);

        switch (element.type)
        {
        case QPainterPath::MoveToElement:
            blPath.move_to(element.x, element.y);
            break;

        case QPainterPath::LineToElement:
            blPath.line_to(element.x, element.y);
            break;

        case QPainterPath::CurveToElement:
            if (i + 2 < elementCount)
            {
                const QPainterPath::Element& ctrlPoint1 = path.elementAt(i++);
                const QPainterPath::Element& ctrlPoint2 = path.elementAt(i++);
                const QPainterPath::Element& endPoint = path.elementAt(i);
                blPath.cubic_to(ctrlPoint1.x, ctrlPoint1.y, ctrlPoint2.x, ctrlPoint2.y, endPoint.x, endPoint.y);
            }
            break;

        case QPainterPath::CurveToDataElement:
            Q_ASSERT(false);
            break;
        }
    }

    return blPath;
}

void PDFBLPaintEngine::setBLPen(BLContext& context, const QPen& pen)
{
    const Qt::PenCapStyle capStyle = pen.capStyle();
    const Qt::PenJoinStyle joinStyle = pen.joinStyle();
    const QColor color = pen.color();
    const qreal width = pen.widthF();
    const qreal miterLimit = pen.miterLimit();

    context.set_stroke_alpha(pen.color().alphaF());
    context.set_stroke_width(width);
    context.set_stroke_miter_limit(miterLimit);

    switch (capStyle)
    {
    case Qt::FlatCap:
        context.set_stroke_caps(BL_STROKE_CAP_BUTT);
        break;
    case Qt::SquareCap:
        context.set_stroke_caps(BL_STROKE_CAP_SQUARE);
        break;
    case Qt::RoundCap:
        context.set_stroke_caps(BL_STROKE_CAP_ROUND);
        break;
    default:
        Q_ASSERT(false);
        break;
    }

    switch (joinStyle)
    {
    case Qt::MiterJoin:
        context.set_stroke_join(BL_STROKE_JOIN_MITER_CLIP);
        break;
    case Qt::BevelJoin:
        context.set_stroke_join(BL_STROKE_JOIN_BEVEL);
        break;
    case Qt::RoundJoin:
        context.set_stroke_join(BL_STROKE_JOIN_ROUND);
        break;
    case Qt::SvgMiterJoin:
        context.set_stroke_join(BL_STROKE_JOIN_MITER_CLIP);
        break;
    default:
        Q_ASSERT(false);
        break;
    }

    context.set_stroke_style(BLRgba32(color.rgba()));
}

void PDFBLPaintEngine::strokeDashedPath(const QPainterPath& path)
{
    // The outline holds every dash: a path of a hostile document with long
    // segments and tiny dashes would need billions of elements (QDashStroker
    // limits only the repetitions of one segment). Above the limit the path
    // is stroked solid (the dashes are too dense to be seen anyway).
    const bool isCosmetic = m_currentPen.isCosmetic();
    const QPainterPath strokedPath = isCosmetic ? m_currentTransform.map(path) : path;
    const bool isDashed = isStrokeDashed();
    const QList<qreal> pattern = isDashed ? m_currentPen.dashPattern() : QList<qreal>();
    const qsizetype patternSize = qMin<qsizetype>(pattern.size(), 32);
    const qreal width = m_currentPen.widthF() > 0.0 ? m_currentPen.widthF() : 1.0;
    qreal patternLength = 0.0;
    for (qsizetype i = 0; i < patternSize; ++i)
    {
        patternLength += qMax(pattern[i], qreal(0.0)) * width;
    }

    // A solid cosmetic pen (the hairlines of CAD drawings) is stroked natively in the
    // device space - its outline by QPainterPathStroker would cost much more
    const qreal dashCount = isDashed && patternLength > 0.0 ? strokedPath.length() / patternLength * qreal(patternSize / 2) : 0.0;
    if (!isDashed || !qIsFinite(dashCount) || dashCount > MAXIMUM_DASH_COUNT)
    {
        if (isCosmetic)
        {
            // Solid in the device space (the width in pixels)
            m_blContext->save();
            m_blContext->reset_transform();
            m_blContext->set_stroke_width(width);
            m_blContext->stroke_path(getBLPath(strokedPath));
            m_blContext->restore();
        }
        else
        {
            m_blContext->stroke_path(getBLPath(path));
        }
        return;
    }

    // The outline of the dashes in the user space (the stroke options of the
    // context have the transform order "after"), or in the device space for
    // a cosmetic pen, filled by the color of the pen as the stroke draws it
    // (style and alpha)
    QPainterPathStroker stroker(m_currentPen);
    const QPainterPath outline = stroker.createStroke(strokedPath);
    if (outline.isEmpty())
    {
        return;
    }

    m_blContext->save();
    if (isCosmetic)
    {
        m_blContext->reset_transform();
    }
    m_blContext->set_fill_style(BLRgba32(m_currentPen.color().rgba()));
    m_blContext->set_fill_alpha(m_currentPen.color().alphaF());
    m_blContext->set_fill_rule(BL_FILL_RULE_NON_ZERO);
    m_blContext->fill_path(getBLPath(outline));
    m_blContext->restore();
}

void PDFBLPaintEngine::setBLBrush(BLContext& context, const QBrush& brush)
{
    auto setGradientStops = [](BLGradient& blGradient, const auto& qGradient)
    {
        QVector<BLGradientStop> stops;
        for (const auto& stop : qGradient.stops())
        {
            stops.append(BLGradientStop(stop.first, BLRgba32(stop.second.red(), stop.second.green(), stop.second.blue(), stop.second.alpha())));
        }
        blGradient.assign_stops(stops.constData(), stops.size());
    };

    switch (brush.style())
    {
        default:
        case Qt::SolidPattern:
        {
            QColor color = brush.color();
            BLRgba32 blColor = BLRgba32(color.red(), color.green(), color.blue(), color.alpha());
            context.set_fill_style(blColor);
            break;
        }
        case Qt::LinearGradientPattern:
        {
            const QGradient* gradient = brush.gradient();
            if (gradient && gradient->type() == QGradient::LinearGradient)
            {
                const QLinearGradient* linearGradient = static_cast<const QLinearGradient*>(gradient);
                BLLinearGradientValues blLinearGradient{};
                blLinearGradient.x0 = linearGradient->start().x();
                blLinearGradient.y0 = linearGradient->start().y();
                blLinearGradient.x1 = linearGradient->finalStop().x();
                blLinearGradient.y1 = linearGradient->finalStop().y();
                BLGradient blGradient(blLinearGradient);
                setGradientStops(blGradient, *gradient);
                context.set_fill_style(blGradient);
            }
            break;
        }
        case Qt::RadialGradientPattern:
        {
            const QGradient* gradient = brush.gradient();
            if (gradient && gradient->type() == QGradient::RadialGradient)
            {
                const QRadialGradient* radialGradient = static_cast<const QRadialGradient*>(gradient);
                // Value-initialized, so a field of a newer blend2d is never left
                // uninitialized. Blend2D and Qt agree: t = 0 at the focal circle
                // (x1, y1, r1 = focal point, focal radius), t = 1 at the center circle
                // (x0, y0, r0 = center, radius).
                BLRadialGradientValues blRadialGradientValues{};
                blRadialGradientValues.x0 = radialGradient->center().x();
                blRadialGradientValues.y0 = radialGradient->center().y();
                blRadialGradientValues.x1 = radialGradient->focalPoint().x();
                blRadialGradientValues.y1 = radialGradient->focalPoint().y();
                blRadialGradientValues.r0 = radialGradient->radius();
                blRadialGradientValues.r1 = radialGradient->focalRadius();
                BLGradient blGradient(blRadialGradientValues);
                setGradientStops(blGradient, *gradient);
                context.set_fill_style(blGradient);
            }
            break;
        }
    }
}

BLCompOp PDFBLPaintEngine::getBLCompOp(QPainter::CompositionMode mode)
{
    switch (mode)
    {
    case QPainter::CompositionMode_SourceOver:
        return BL_COMP_OP_SRC_OVER;
    case QPainter::CompositionMode_DestinationOver:
        return BL_COMP_OP_DST_OVER;
    case QPainter::CompositionMode_Clear:
        return BL_COMP_OP_CLEAR;
    case QPainter::CompositionMode_Source:
        return BL_COMP_OP_SRC_COPY;
    case QPainter::CompositionMode_Destination:
        return BL_COMP_OP_DST_COPY;
    case QPainter::CompositionMode_SourceIn:
        return BL_COMP_OP_SRC_IN;
    case QPainter::CompositionMode_DestinationIn:
        return BL_COMP_OP_DST_IN;
    case QPainter::CompositionMode_SourceOut:
        return BL_COMP_OP_SRC_OUT;
    case QPainter::CompositionMode_DestinationOut:
        return BL_COMP_OP_DST_OUT;
    case QPainter::CompositionMode_SourceAtop:
        return BL_COMP_OP_SRC_ATOP;
    case QPainter::CompositionMode_DestinationAtop:
        return BL_COMP_OP_DST_ATOP;
    case QPainter::CompositionMode_Xor:
        return BL_COMP_OP_XOR;
    case QPainter::CompositionMode_Plus:
        return BL_COMP_OP_PLUS;
    case QPainter::CompositionMode_Multiply:
        return BL_COMP_OP_MULTIPLY;
    case QPainter::CompositionMode_Screen:
        return BL_COMP_OP_SCREEN;
    case QPainter::CompositionMode_Overlay:
        return BL_COMP_OP_OVERLAY;
    case QPainter::CompositionMode_Darken:
        return BL_COMP_OP_DARKEN;
    case QPainter::CompositionMode_Lighten:
        return BL_COMP_OP_LIGHTEN;
    case QPainter::CompositionMode_ColorDodge:
        return BL_COMP_OP_COLOR_DODGE;
    case QPainter::CompositionMode_ColorBurn:
        return BL_COMP_OP_COLOR_BURN;
    case QPainter::CompositionMode_HardLight:
        return BL_COMP_OP_HARD_LIGHT;
    case QPainter::CompositionMode_SoftLight:
        return BL_COMP_OP_SOFT_LIGHT;
    case QPainter::CompositionMode_Difference:
        return BL_COMP_OP_DIFFERENCE;
    case QPainter::CompositionMode_Exclusion:
        return BL_COMP_OP_EXCLUSION;
    default:
        break;
    }

    return BL_COMP_OP_SRC_OVER;
}

bool PDFBLPaintEngine::createSharedBLImage(BLImage& blImage, const QImage& image)
{
    Q_ASSERT(image.format() == QImage::Format_ARGB32_Premultiplied);

    // Jakub Melka: the pixels are not copied, Blend2D holds a reference to the shared data
    // of the image instead. Blend2D only reads the pixels, so the constant pixels can be
    // passed to it (the nonconstant ones would detach the image and copy them). Whoever
    // modifies the image later detaches it, so the pixels held by Blend2D never change.
    QImage* heldImage = new QImage(image);
    if (blImage.create_from_data_const(heldImage->width(), heldImage->height(), BL_FORMAT_PRGB32,
                                       heldImage->constBits(), heldImage->bytesPerLine(),
                                       &PDFBLPaintEngine::destroySharedBLImage, heldImage) != BL_SUCCESS)
    {
        // Blend2D calls the destroy function only for an image, which has been created
        delete heldImage;
        return false;
    }

    return true;
}

void BL_CDECL PDFBLPaintEngine::destroySharedBLImage(void* impl, void* externalData, void* userData) noexcept
{
    Q_UNUSED(impl);
    Q_UNUSED(externalData);

    delete static_cast<QImage*>(userData);
}

void PDFBLPaintEngine::setPathFillMode(PolygonDrawMode mode, QPainterPath& path)
{
    switch (mode)
    {
    case QPaintEngine::OddEvenMode:
        path.setFillRule(Qt::OddEvenFill);
        break;
    case QPaintEngine::WindingMode:
        path.setFillRule(Qt::WindingFill);
        break;
    case QPaintEngine::ConvexMode:
        path.setFillRule(Qt::OddEvenFill);
        break;
    case QPaintEngine::PolylineMode:
        path.setFillRule(Qt::OddEvenFill);
        break;
    }
}

void PDFBLPaintEngine::updateClipping(std::optional<QRegion> clipRegion,
                                      std::optional<QPainterPath> clipPath,
                                      Qt::ClipOperation clipOperation)
{
    QPainterPath finalClipPath;

    if (clipRegion.has_value())
    {
        finalClipPath.addRegion(clipRegion.value());
    }

    if (clipPath.has_value())
    {
        finalClipPath.addPath(clipPath.value());
    }

    finalClipPath = m_currentTransform.map(finalClipPath);

    switch (clipOperation)
    {
        case Qt::NoClip:
            m_finalClipPath.reset();
            m_finalClipPathBoundingBox = QRectF();
            m_clipSingleRect = false;
            return;

        case Qt::ReplaceClip:
        {
            m_finalClipPath = std::move(finalClipPath);
            break;
        }

        case Qt::IntersectClip:
        {
            if (m_finalClipPath.has_value())
            {
                m_finalClipPath = m_finalClipPath->intersected(finalClipPath);
            }
            else
            {
                m_finalClipPath = std::move(finalClipPath);
            }
            break;
        }
    }

    m_clipSingleRect = false;
    m_finalClipPathBoundingBox = m_finalClipPath->controlPointRect();

    if (m_finalClipPath->elementCount() == 5)
    {
        QRectF testRect = m_finalClipPathBoundingBox.adjusted(1.0, 1.0, -2.0, -2.0);
        m_clipSingleRect = m_finalClipPath->contains(testRect);
    }
}

void PDFBLPaintEngine::applyNativeClip()
{
    // Blend2D intersects successive native clips. Qt can replace or temporarily
    // disable a clip, and updateClipping already computed the final intersection.
    m_blContext->restore_clipping();
    if (m_currentIsClipEnabled && m_clipSingleRect)
    {
        const BLMatrix2D matrix = m_blContext->user_transform();
        m_blContext->reset_transform();
        m_blContext->clip_to_rect(getBLRect(m_finalClipPathBoundingBox));
        m_blContext->set_transform(matrix);
    }
}

PDFBLPaintEngine::ClipMode PDFBLPaintEngine::resolveClipping(const QLineF& line) const
{
    if (!m_currentIsClipEnabled || m_clipSingleRect || !m_finalClipPath.has_value())
    {
        return ClipMode::NoClip;
    }

    if (m_finalClipPath->isEmpty())
    {
        return ClipMode::NotVisible;
    }

    QRectF clipRect = m_finalClipPathBoundingBox;

    qreal minX = qMin(line.x1(), line.x2());
    qreal maxX = qMax(line.x1(), line.x2());
    qreal minY = qMin(line.y1(), line.y2());
    qreal maxY = qMax(line.y1(), line.y2());

    QRectF rect(minX, minY, maxX - minX + 1.0, maxY - minY + 1.0);

    if (!rect.intersects(clipRect))
    {
        return ClipMode::NotVisible;
    }

    return ClipMode::NeedsResolve;
}

PDFBLPaintEngine::ClipMode PDFBLPaintEngine::resolveClipping(const QPointF& point) const
{
    if (!m_currentIsClipEnabled || m_clipSingleRect || !m_finalClipPath.has_value())
    {
        return ClipMode::NoClip;
    }

    if (m_finalClipPath->isEmpty())
    {
        return ClipMode::NotVisible;
    }

    if (!m_finalClipPath->contains(point))
    {
        return ClipMode::NotVisible;
    }

    return ClipMode::NoClip;
}

PDFBLPaintEngine::ClipMode PDFBLPaintEngine::resolveClipping(const QRectF& rect) const
{
    if (!m_currentIsClipEnabled || m_clipSingleRect || !m_finalClipPath.has_value())
    {
        return ClipMode::NoClip;
    }

    if (m_finalClipPath->isEmpty())
    {
        return ClipMode::NotVisible;
    }

    QRectF clipRect = m_finalClipPathBoundingBox;

    if (!rect.intersects(clipRect))
    {
        return ClipMode::NotVisible;
    }

    return ClipMode::NeedsResolve;
}

PDFBLPaintEngine::ClipMode PDFBLPaintEngine::resolveClipping(const QPainterPath& path) const
{
    if (!m_currentIsClipEnabled || m_clipSingleRect || !m_finalClipPath.has_value())
    {
        return ClipMode::NoClip;
    }

    if (m_finalClipPath->isEmpty())
    {
        return ClipMode::NotVisible;
    }

    QRectF clipRect = m_finalClipPathBoundingBox;
    QRectF pathRect = path.controlPointRect();

    if (!pathRect.intersects(clipRect))
    {
        return ClipMode::NotVisible;
    }

    return ClipMode::NeedsResolve;
}

void PDFBLPaintEngine::setFillRule(Qt::FillRule fillRule)
{
    BLFillRule blFillRule{};

    switch (fillRule)
    {
    case Qt::OddEvenFill:
        blFillRule = BL_FILL_RULE_EVEN_ODD;
        break;

    case Qt::WindingFill:
        blFillRule = BL_FILL_RULE_NON_ZERO;
        break;

    default:
        Q_ASSERT(false);
        break;
    }

    m_blContext->set_fill_rule(blFillRule);
}

}   // namespace pdf
