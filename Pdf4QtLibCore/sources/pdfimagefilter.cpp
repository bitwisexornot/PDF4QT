// pdfimagefilter.cpp | Pdf4QtLibCore/sources/pdfimagefilter.cpp | rev 1.10.0
#include "pdfimagefilter.h"
#include "pdfimagescaling.h"

#include "boxfilter/boxfilter.h"
#include "grid/fast_bilateral_filter.h"
#include "guided/fast_guided_filter.h"
#include "lattice/permutohedral_bilateral_filter.h"
#include "propagated/propagated_filter.h"
#include "sharpen/contrast_adaptive.h"
#include "sharpen/domain_transform.h"

#include <QFutureWatcher>
#include <QPointer>
#include <QPromise>
#include <QThreadPool>

#include <algorithm>
#include <cstring>
#include <new>
#include <vector>

namespace pdf
{
namespace
{
using Type = PDFImageFilter::Type;

// All kernels consume tightly packed gray or BGR samples. The guided API
// handles just one channel, so use each plane as its own guide.
bool filterTile(PDFImageFilter filter, uchar* src, uchar* dst, int w, int h, int channels)
{
    const int strength = int(filter.strength);
    if (strength < 0 || strength > 2)
        return false;

    constexpr float rangeScale = 255.0f * 255.0f;
    switch (filter.type)
    {
        case Type::Box:
            return !BoxfilterFilter(src, dst, w, h, channels, 1 << strength);

        case Type::FastGuided:
        {
            const int side = std::min(w, h);
            const int step = side >= 10 ? 2 : 1;
            const int radius = std::min(2 << strength, step * ((side / step - 1) / 2));
            if (radius < 1)
                return false;
            std::vector<uchar> plane(w * h);
            for (int c = 0; c < channels; ++c)
            {
                for (int i = 0; i < w * h; ++i)
                    plane[i] = src[i * channels + c];
                if (fast_guided_filter(plane.data(), plane.data(), plane.data(), w, h, 1,
                                       radius, 0.005f * (1 << strength), float(step)))
                    return false;
                for (int i = 0; i < w * h; ++i)
                    dst[i * channels + c] = plane[i];
            }
            return true;
        }

        case Type::FastBilateral:
            return !FastBilateralFilter(src, src, dst, w, h, channels,
                                        8.f + 4.f * strength, (48.f + 16.f * strength) / rangeScale);

        case Type::PermutohedralBilateral:
            return !permutohedral_bilateral_filter(src, src, dst, w, h, channels,
                                                   4.f + 4.f * strength, (32.f + 16.f * strength) / rangeScale);

        case Type::Propagated:
            return !PropagatedFilter(src, src, dst, w, h, channels, 1 + strength, 0.01f, 0.005f);

        case Type::ContrastAdaptiveSharpening:
            return !ContrastAdaptiveSharpen(src, dst, w, h, channels, 0.5f * strength);

        case Type::DomainTransformSharpening:
            return !DomainTransformSharpen(src, dst, w, h, channels, 2.f, 0.12f, 0.5f * (1 + strength));

        case Type::None:
            return false;
    }
    return false;
}

QImage filterImage(const QImage& image, PDFImageFilter filter, const QPromise<QImage>* job = nullptr)
{
    if (filter.type == Type::None || image.isNull() || image.format() == QImage::Format_Alpha8)
        return image;

    // Keep the original intact. Only color goes through the byte kernels.
    // Convert premultiplied samples to straight color and retain every alpha.
    const bool gray = image.format() == QImage::Format_Grayscale8;
    const int channels = gray ? 1 : 3;
    const QImage source = gray ? image : image.convertToFormat(
        image.hasAlphaChannel() ? QImage::Format_ARGB32 : QImage::Format_RGB32);
    QImage result = source.copy();
    if (result.isNull())
        return image;

    // Bound temporary grid/lattice allocation even for full-resolution scans.
    // Keep an overlapping neighborhood and write only each tile's interior.
    // Both offsets are multiples of the sampling and bilateral grid steps.
    constexpr int extent = 384;
    constexpr int margin = 48;
    try
    {
        std::vector<uchar> input;
        std::vector<uchar> output;
        for (qint64 y = 0; y < source.height(); y += extent)
        {
            for (qint64 x = 0; x < source.width(); x += extent)
            {
                if (job && job->isCanceled())
                    return {};
                const QRect inner(int(x), int(y), int(std::min<qint64>(extent, source.width() - x)),
                                  int(std::min<qint64>(extent, source.height() - y)));
                const QRect tile = inner.adjusted(-margin, -margin, margin, margin).intersected(source.rect());
                const int w = tile.width();
                const int h = tile.height();
                input.resize(w * h * channels);
                output.resize(input.size());
                for (int row = 0; row < h; ++row)
                {
                    const uchar* line = source.constScanLine(tile.top() + row);
                    uchar* dest = input.data() + row * w * channels;
                    if (gray)
                    {
                        std::memcpy(dest, line + tile.left(), w);
                        continue;
                    }
                    const QRgb* pixels = reinterpret_cast<const QRgb*>(line) + tile.left();
                    for (int i = 0; i < w; ++i)
                    {
                        // Hidden colors must not bleed into adjacent visible pixels.
                        const QRgb color = qAlpha(pixels[i]) ? pixels[i] : qRgb(255, 255, 255);
                        *dest++ = uchar(qBlue(color));
                        *dest++ = uchar(qGreen(color));
                        *dest++ = uchar(qRed(color));
                    }
                }
                if (!filterTile(filter, input.data(), output.data(), w, h, channels))
                    return image;

                for (int row = inner.top(); row <= inner.bottom(); ++row)
                {
                    uchar* line = result.scanLine(row);
                    const uchar* src = output.data() + ((row - tile.top()) * w + inner.left() - tile.left()) * channels;
                    if (gray)
                    {
                        std::memcpy(line + inner.left(), src, inner.width());
                        continue;
                    }
                    QRgb* pixels = reinterpret_cast<QRgb*>(line) + inner.left();
                    for (int i = 0; i < inner.width(); ++i, src += 3)
                        pixels[i] = qRgba(src[2], src[1], src[0], qAlpha(pixels[i]));
                }
            }
        }
    }
    catch (const std::bad_alloc&)
    {
        return image;
    }
    return result;
}
} // namespace

QImage PDFImageFilter::apply(const QImage& image) const
{
    return filterImage(image, *this);
}

struct PDFScaledImageCache::FilterState
{
    QPointer<QObject> context;
    std::function<void()> update;
    std::unique_ptr<QFutureWatcher<QImage>> watcher;
};

PDFScaledImageCache::PDFScaledImageCache() = default;

PDFScaledImageCache::~PDFScaledImageCache()
{
    cancelFilter();
}

void PDFScaledImageCache::cancelFilter()
{
    if (m_filterState && m_filterState->watcher)
    {
        // Disconnect queued results too. The worker owns its input and
        // checks cancellation at each tile, so closing a view never blocks.
        m_filterState->watcher->cancel();
        m_filterState->watcher.reset();
        m_pendingBytes = 0;
    }
}

void PDFScaledImageCache::setFilterUpdateCallback(QObject* context, std::function<void()> update)
{
    cancelFilter();
    m_filterState.reset();
    if (context && update)
    {
        m_filterState = std::make_unique<FilterState>();
        m_filterState->context = context;
        m_filterState->update = std::move(update);
    }
}

QImage PDFScaledImageCache::getFilteredImage(const QImage& image, PDFImageFilter filter, QSize rasterSize)
{
    if (filter.type == Type::None || image.isNull() || image.format() == QImage::Format_Alpha8)
        return image;
    // Only a live view in a drawing pass can retain a background result.
    if (m_filterState && (!m_filterState->context || m_passDepth == 0))
        return image;
    if (m_passDepth == 0)
        return filter.apply(image);

    Key key{ image.cacheKey(), 0, 0, filter };
    auto found = m_entries.find(key);
    if (found == m_entries.end() && !rasterSize.isEmpty())
        found = m_entries.find({ image.cacheKey(), rasterSize.width(), rasterSize.height(), filter });
    if (found != m_entries.end())
    {
        found->second.lastUsedPassId = m_currentPassId;
        return found->second.image;
    }

    const qint64 area = qint64(image.width()) * image.height();
    if (area < MINIMUM_SOURCE_PIXELS)
        return filter.apply(image);

    // The next repaint schedules the next visible image. Obsolete pages
    // are never queued behind an expensive scan when the reader scrolls.
    if (m_filterState && m_filterState->watcher)
        return image;

    // Prefer original filtered pixels to transient zoom variants. If the
    // full scan is larger than the remaining budget, retain just the current
    // scaled result. Both operations still run in order in the worker.
    qint64 bytes = image.format() == QImage::Format_Grayscale8
        ? ((qint64(image.width()) + 3) & ~qint64(3)) * image.height()
        : std::min(area, MAX_CACHE_BYTES / 4 + 1) * 4;
    const auto roomFor = [this](qint64 required)
    {
        if (required > MAX_CACHE_BYTES)
            return false;
        for (auto it = m_entries.begin(); it != m_entries.end() && required > MAX_CACHE_BYTES - m_memoryConsumptionEstimate; )
        {
            if (it->first.filter.type == Type::None || m_currentPassId - it->second.lastUsedPassId > 1)
            {
                m_memoryConsumptionEstimate -= it->second.memoryConsumption;
                it = m_entries.erase(it);
            }
            else
                ++it;
        }
        return required <= MAX_CACHE_BYTES - m_memoryConsumptionEstimate;
    };
    if (!roomFor(bytes))
    {
        const qint64 targetArea = qint64(rasterSize.width()) * rasterSize.height();
        if (rasterSize.isEmpty() || targetArea > MAX_CACHE_BYTES / 4 || !roomFor(targetArea * 4))
        {
            // Neither result can survive to the next repaint. Avoid filtering
            // the entire scan on the GUI thread or scheduling a repaint loop.
            return m_filterState ? image : filter.apply(image);
        }
        bytes = targetArea * 4;
        key.width = rasterSize.width();
        key.height = rasterSize.height();
    }

    const auto store = [this, key](const QImage& pixels)
    {
        // On a failed operation the returned source can have a higher bit
        // depth than expected. A null entry remembers that failure.
        const QImage stored = pixels.sizeInBytes() <= MAX_CACHE_BYTES - m_memoryConsumptionEstimate ? pixels : QImage();
        m_entries.emplace(key, Entry{ stored, m_currentPassId, stored.sizeInBytes() });
        m_memoryConsumptionEstimate += stored.sizeInBytes();
    };
    const auto run = [key, image](const QPromise<QImage>* job)
    {
        QImage result = filterImage(image, key.filter, job);
        if (key.width && !result.isNull())
            result = PDFImageScaling::resize(result, QSize(key.width, key.height));
        return result;
    };
    if (!m_filterState)
    {
        const QImage pixels = run(nullptr);
        store(pixels);
        return pixels;
    }

    m_pendingBytes = bytes;
    auto promise = std::make_shared<QPromise<QImage>>();
    m_filterState->watcher = std::make_unique<QFutureWatcher<QImage>>();
    auto* watcher = m_filterState->watcher.get();
    QObject::connect(watcher, &QFutureWatcher<QImage>::finished, watcher, [this, store]()
    {
        auto* finished = m_filterState->watcher.release();
        finished->deleteLater();
        m_pendingBytes = 0;
        if (!finished->isCanceled() && finished->future().resultCount() > 0)
        {
            store(finished->result());
            if (m_filterState->context)
            {
                const auto update = m_filterState->update;
                update();
            }
        }
    });
    watcher->setFuture(promise->future());
    QThreadPool::globalInstance()->start([run, promise]()
    {
        promise->start();
        if (!promise->isCanceled())
            promise->addResult(run(promise.get()));
        promise->finish();
    });
    return image;
}

} // namespace pdf
