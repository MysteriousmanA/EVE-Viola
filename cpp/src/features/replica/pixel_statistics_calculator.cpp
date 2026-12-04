#include "features/replica/pixel_statistics_calculator.h"

#include <algorithm>

// All pixel classification thresholds, region clipping and counting live here.
// Changing the algorithm does not require changing the capture pipeline or UI.
namespace {

// Combine 0/1 comparisons with bitwise operators to avoid unpredictable
// short-circuit branches while classifying each pixel.
int whiteHit(int red, int green, int blue)
{
    const int brightest = std::max(red, std::max(green, blue));
    const int darkest = std::min(red, std::min(green, blue));
    return int(darkest >= 180) & int(brightest - darkest <= 40);
}

int inRange(int channel, int low, int high)
{
    // A value below low wraps above the interval length after conversion.
    return static_cast<unsigned>(channel - low) <= static_cast<unsigned>(high - low);
}

int eveBlueHit(int red, int green, int blue)
{
    // Keep the muted EVE blue distinct from neutral gray and pure RGB blue.
    constexpr int tolerance = 16;
    return inRange(red, 48 - tolerance, 48 + tolerance)
         & inRange(green, 79 - tolerance, 79 + tolerance)
         & inRange(blue, 91 - tolerance, 91 + tolerance);
}

} // namespace

bool isRedPixelRgb(QRgb pixel) noexcept
{
    const int red = qRed(pixel);
    const int green = qGreen(pixel);
    const int blue = qBlue(pixel);
    // The hue bound also guarantees red is the largest channel:
    // max(g,b) = min(g,b) + abs(g-b) <= min(g,b) + delta/4.
    const int minimum = std::min(green, blue);
    const int delta = red - minimum;
    const int hueLeft = 4 * std::abs(green - blue);
    const int saturationLeft = 100 * delta;
    const int saturationRight = 45 * red;
    if (int(red < 64) | int(hueLeft > delta) | int(saturationLeft < saturationRight)) {
        return false;
    }
    if (saturationLeft == saturationRight) {
        const double r = red / 255.0;
        const double minimumValue = minimum / 255.0;
        if ((r - minimumValue) / r < 0.45) {
            return false;
        }
    }

    if (hueLeft == delta) {
        const double r = red / 255.0;
        const double g = green / 255.0;
        const double b = blue / 255.0;
        const double range = r - minimum / 255.0;
        double hue = 60.0 * ((g - b) / range);
        if (hue < 0.0) {
            hue += 360.0;
        }
        return hue <= 15.0 || hue >= 345.0;
    }
    return true;
}

PixelStatistics calculatePixelStatistics(
    const QImage& image,
    std::optional<QRect> region,
    const QList<PixelColorTarget>& targets)
{
    if (image.isNull()) {
        return {};
    }

    const QRect bounds(QPoint(0, 0), image.size());
    const QRect sampleRegion = region.has_value()
        ? region->normalized().intersected(bounds)
        : bounds;
    if (sampleRegion.isEmpty()) {
        return {};
    }

    QImage pixels = image;
    if (pixels.format() != QImage::Format_RGB32
        && pixels.format() != QImage::Format_ARGB32) {
        pixels = pixels.convertToFormat(QImage::Format_RGB32);
    }

    return calculatePixelStatistics(
        pixels.constBits(),
        pixels.width(),
        pixels.height(),
        pixels.bytesPerLine(),
        region,
        targets);
}

PixelStatistics calculatePixelStatistics(
    const uchar* pixels,
    int width,
    int height,
    qsizetype bytesPerLine,
    std::optional<QRect> region,
    const QList<PixelColorTarget>& targets)
{
    if (pixels == nullptr || width <= 0 || height <= 0
        || bytesPerLine < static_cast<qsizetype>(width) * 4) {
        return {};
    }
    return calculatePlannedPixelStatistics(
        pixels, width, height, bytesPerLine, region, compilePixelStatisticsPlan(targets));
}

PixelStatisticsPlan compilePixelStatisticsPlan(const QList<PixelColorTarget>& targets)
{
    PixelStatisticsPlan plan;
    for (const auto& target : normalizedPixelColorTargets(targets)) {
        if (target.tolerance < 0) { continue; }
        const auto value = pixelColorValue(target.color);
        const int tolerance = target.tolerance;
        plan.matchers.append({target,
            value.red() - tolerance, value.red() + tolerance,
            value.green() - tolerance, value.green() + tolerance,
            value.blue() - tolerance, value.blue() + tolerance});
    }
    return plan;
}

PixelStatistics calculatePlannedPixelStatistics(
    const uchar* pixels, int width, int height, qsizetype bytesPerLine,
    std::optional<QRect> region, const PixelStatisticsPlan& plan)
{
    if (pixels == nullptr || width <= 0 || height <= 0
        || bytesPerLine < static_cast<qsizetype>(width) * 4) {
        return {};
    }

    const QRect bounds(0, 0, width, height);
    const QRect sampleRegion = region.has_value()
        ? region->normalized().intersected(bounds)
        : bounds;
    if (sampleRegion.isEmpty()) {
        return {};
    }

    qsizetype redCount = 0;
    qsizetype whiteCount = 0;
    qsizetype blueCount = 0;
    const auto& matchers = plan.matchers;
    QList<PixelColorCount> colors;
    colors.reserve(matchers.size());
    for (const auto& matcher : matchers) {
        colors.append({matcher.target, 0});
    }
    auto* counts = colors.data();
    const int columns = sampleRegion.width();

    for (int y = sampleRegion.top(); y <= sampleRegion.bottom(); ++y) {
        const auto* row = reinterpret_cast<const QRgb*>(
            pixels + static_cast<qsizetype>(y) * bytesPerLine) + sampleRegion.left();
        for (int x = 0; x < columns; ++x) {
            const int red = qRed(row[x]);
            const int green = qGreen(row[x]);
            const int blue = qBlue(row[x]);
            redCount += isRedPixelRgb(row[x]);
            whiteCount += whiteHit(red, green, blue);
            blueCount += eveBlueHit(red, green, blue);
        }

        // Keep the row hot and the bounds constant across a contiguous scan.
        for (qsizetype index = 0; index < matchers.size(); ++index) {
            const auto& match = matchers[index];
            int hits = 0;
            for (int x = 0; x < columns; ++x) {
                hits += inRange(qRed(row[x]), match.redMin, match.redMax)
                      & inRange(qGreen(row[x]), match.greenMin, match.greenMax)
                      & inRange(qBlue(row[x]), match.blueMin, match.blueMax);
            }
            counts[index].count += hits;
        }
    }

    const qsizetype pixelCount =
        static_cast<qsizetype>(sampleRegion.width()) * sampleRegion.height();
    return PixelStatistics{
        pixelCount,
        redCount,
        whiteCount,
        blueCount,
        std::move(colors),
    };
}
