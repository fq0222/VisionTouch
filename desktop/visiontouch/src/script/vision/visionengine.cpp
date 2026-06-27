#include "visionengine.h"

#include "../ocr/ocrworkerclient.h"

#include <QDebug>
#include <QElapsedTimer>
#include <QtGlobal>

namespace vt::script {

VisionEngine::VisionEngine(OcrWorkerClient *ocrClient, QObject *parent)
    : QObject(parent)
    , m_ocrClient(ocrClient)
{
}

RecognitionResult VisionEngine::recognize(const FrameSnapshot &snapshot, const RecognitionSpec &spec)
{
    if (!snapshot.isValid()) {
        RecognitionResult result;
        result.type = spec.type;
        return result;
    }

    switch (spec.type) {
    case RecognitionType::FindPic:
        return matchFindPic(snapshot.image, spec);
    case RecognitionType::FindMultiColor:
        return matchFindMultiColor(snapshot.image, spec);
    case RecognitionType::Ocr:
        if (m_ocrClient) {
            const QRect region = spec.region.intersected(snapshot.image.rect());
            return m_ocrClient->recognize(snapshot.image.copy(region), spec);
        }
        break;
    case RecognitionType::None:
        break;
    }

    RecognitionResult result;
    result.type = spec.type;
    return result;
}

RecognitionResult VisionEngine::matchFindPic(const QImage &frame, const RecognitionSpec &spec)
{
    QElapsedTimer timer;
    timer.start();

    RecognitionResult result;
    result.type = RecognitionType::FindPic;

    QImage templ(spec.templatePath);
    if (frame.isNull() || templ.isNull()) {
        qWarning() << "FindPic 模板或帧加载失败"
                   << "templatePath=" << spec.templatePath
                   << "frameNull=" << frame.isNull()
                   << "templateNull=" << templ.isNull();
        result.costMs = static_cast<int>(timer.elapsed());
        return result;
    }

    const QImage source = frame.convertToFormat(QImage::Format_RGBA8888);
    templ = templ.convertToFormat(QImage::Format_RGBA8888);

    const QRect requestedRegion = spec.region.isValid() && !spec.region.isEmpty() ? spec.region : source.rect();
    const QRect region = requestedRegion.intersected(source.rect());
    if (region.isEmpty() || templ.width() > region.width() || templ.height() > region.height()) {
        result.costMs = static_cast<int>(timer.elapsed());
        return result;
    }

    const QRect scanRegion(region.left(),
                           region.top(),
                           region.width() - templ.width() + 1,
                           region.height() - templ.height() + 1);

    const QList<QPoint> scanPoints = orderedScanPoints(scanRegion, spec.direction);
    for (const QPoint &origin : scanPoints) {
        int matchedPixels = 0;
        int comparablePixels = 0;

        for (int ty = 0; ty < templ.height(); ++ty) {
            for (int tx = 0; tx < templ.width(); ++tx) {
                const QColor expected = templ.pixelColor(tx, ty);
                if (expected.alpha() == 0) {
                    continue;
                }

                ++comparablePixels;
                const QColor actual = source.pixelColor(origin.x() + tx, origin.y() + ty);
                if (colorSimilar(actual, expected, spec.similarity)) {
                    ++matchedPixels;
                }
            }
        }

        if (comparablePixels <= 0) {
            continue;
        }

        const double score = static_cast<double>(matchedPixels) / static_cast<double>(comparablePixels);
        if (score >= spec.similarity) {
            result.found = true;
            result.point = origin;
            result.center = QPoint(origin.x() + templ.width() / 2, origin.y() + templ.height() / 2);
            result.score = score;
            result.costMs = static_cast<int>(timer.elapsed());
            return result;
        }
    }

    result.costMs = static_cast<int>(timer.elapsed());
    return result;
}

RecognitionResult VisionEngine::matchFindMultiColor(const QImage &frame, const RecognitionSpec &spec)
{
    QElapsedTimer timer;
    timer.start();

    RecognitionResult result;
    result.type = RecognitionType::FindMultiColor;

    if (frame.isNull()) {
        result.costMs = static_cast<int>(timer.elapsed());
        return result;
    }

    const QImage source = frame.convertToFormat(QImage::Format_RGBA8888);
    const QColor firstColor = parseColor(spec.firstColor);
    const QRect requestedRegion = spec.region.isValid() && !spec.region.isEmpty() ? spec.region : source.rect();
    const QRect region = requestedRegion.intersected(source.rect());
    if (region.isEmpty()) {
        result.costMs = static_cast<int>(timer.elapsed());
        return result;
    }

    const QList<QPoint> scanPoints = orderedScanPoints(region, spec.direction);
    for (const QPoint &anchor : scanPoints) {
        if (!colorSimilar(source.pixelColor(anchor), firstColor, spec.similarity)) {
            continue;
        }

        bool allMatched = true;
        for (const OffsetColor &offset : spec.offsetColors) {
            const QPoint point(anchor.x() + offset.dx, anchor.y() + offset.dy);
            if (!source.rect().contains(point)
                || !colorSimilar(source.pixelColor(point), parseColor(offset.color), spec.similarity)) {
                allMatched = false;
                break;
            }
        }

        if (allMatched) {
            result.found = true;
            result.point = anchor;
            result.center = anchor;
            result.score = 1.0;
            result.costMs = static_cast<int>(timer.elapsed());
            return result;
        }
    }

    result.costMs = static_cast<int>(timer.elapsed());
    return result;
}

QColor VisionEngine::parseColor(const QString &hexColor)
{
    QString normalized = hexColor.trimmed();
    if (normalized.startsWith(QLatin1Char('#'))) {
        normalized.remove(0, 1);
    }

    if (normalized.length() != 6) {
        return QColor();
    }

    const QColor color(QStringLiteral("#") + normalized);
    return color.isValid() ? color : QColor();
}

bool VisionEngine::colorSimilar(const QColor &actual, const QColor &expected, double similarity)
{
    const int tolerance = qRound((1.0 - qBound(0.0, similarity, 1.0)) * 255.0);
    return qAbs(actual.red() - expected.red()) <= tolerance
        && qAbs(actual.green() - expected.green()) <= tolerance
        && qAbs(actual.blue() - expected.blue()) <= tolerance;
}

QList<QPoint> VisionEngine::orderedScanPoints(const QRect &region, int direction)
{
    QList<QPoint> points;
    if (region.isEmpty()) {
        return points;
    }

    points.reserve(region.width() * region.height());

    const bool rightToLeft = direction == 1 || direction == 3;
    const bool bottomToTop = direction == 2 || direction == 3;

    const int yStart = bottomToTop ? region.bottom() : region.top();
    const int yEnd = bottomToTop ? region.top() : region.bottom();
    const int yStep = bottomToTop ? -1 : 1;
    const int xStart = rightToLeft ? region.right() : region.left();
    const int xEnd = rightToLeft ? region.left() : region.right();
    const int xStep = rightToLeft ? -1 : 1;

    for (int y = yStart; bottomToTop ? y >= yEnd : y <= yEnd; y += yStep) {
        for (int x = xStart; rightToLeft ? x >= xEnd : x <= xEnd; x += xStep) {
            points.append(QPoint(x, y));
        }
    }

    return points;
}

} // namespace vt::script
