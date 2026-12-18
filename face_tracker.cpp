// ======================= face_tracker.cpp =======================
#include "face_tracker.h"
#include "modules/core/third_party.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <QSettings>
#include <QVideoFrame>
#include <algorithm>
#include <cmath>
#include <vector>

#ifdef XCAM_HAVE_OPENCV
#  include <opencv2/imgproc.hpp>
#  include <opencv2/objdetect.hpp>
#endif

namespace {

// ---------------------------------------------------------------
// Built-in engine: skin-tone blobs
// ---------------------------------------------------------------
std::vector<uchar> erode3(const std::vector<uchar> &m, int w, int h)
{
    std::vector<uchar> out(m.size(), 0);
    for (int y = 1; y < h - 1; ++y)
        for (int x = 1; x < w - 1; ++x) {
            bool all = true;
            for (int dy = -1; dy <= 1 && all; ++dy)
                for (int dx = -1; dx <= 1; ++dx)
                    if (!m[(y + dy) * w + (x + dx)]) { all = false; break; }
            out[y * w + x] = all ? 1 : 0;
        }
    return out;
}

std::vector<uchar> dilate3(const std::vector<uchar> &m, int w, int h)
{
    std::vector<uchar> out(m.size(), 0);
    for (int y = 1; y < h - 1; ++y)
        for (int x = 1; x < w - 1; ++x) {
            bool any = false;
            for (int dy = -1; dy <= 1 && !any; ++dy)
                for (int dx = -1; dx <= 1; ++dx)
                    if (m[(y + dy) * w + (x + dx)]) { any = true; break; }
            out[y * w + x] = any ? 1 : 0;
        }
    return out;
}

QList<QRectF> detectSkinBlobs(const QImage &source)
{
    QList<QRectF> result;
    if (source.isNull())
        return result;

    const QImage img = source.scaledToWidth(160, Qt::FastTransformation)
                             .convertToFormat(QImage::Format_RGB32);
    const int w = img.width(), h = img.height();
    if (w < 16 || h < 16)
        return result;

    // 1) skin mask (YCbCr range commonly used for skin segmentation)
    std::vector<uchar> mask(size_t(w) * h, 0);
    for (int y = 0; y < h; ++y) {
        const QRgb *line = reinterpret_cast<const QRgb *>(img.constScanLine(y));
        for (int x = 0; x < w; ++x) {
            const float r = qRed(line[x]), g = qGreen(line[x]), b = qBlue(line[x]);
            const float Y  = 0.299f * r + 0.587f * g + 0.114f * b;
            const float Cb = 128.0f - 0.168736f * r - 0.331264f * g + 0.5f * b;
            const float Cr = 128.0f + 0.5f * r - 0.418688f * g - 0.081312f * b;
            mask[size_t(y) * w + x] =
                (Y > 55 && Y < 240 && Cb >= 77 && Cb <= 127 && Cr >= 138 && Cr <= 173 && r > g && r > b) ? 1 : 0;
        }
    }

    // 2) clean-up: opening (removes specks) then closing-ish dilate
    mask = dilate3(erode3(mask, w, h), w, h);
    mask = dilate3(mask, w, h);

    // 3) connected components (4-neighbour flood fill)
    std::vector<uchar> seen(mask.size(), 0);
    struct Blob { int minX, minY, maxX, maxY, area; };
    std::vector<Blob> blobs;
    std::vector<int> stack;
    const int frameArea = w * h;

    for (int sy = 0; sy < h; ++sy)
        for (int sx = 0; sx < w; ++sx) {
            const size_t si = size_t(sy) * w + sx;
            if (!mask[si] || seen[si]) continue;

            Blob b{ sx, sy, sx, sy, 0 };
            stack.clear();
            stack.push_back(int(si));
            seen[si] = 1;
            while (!stack.empty()) {
                const int idx = stack.back(); stack.pop_back();
                const int x = idx % w, y = idx / w;
                ++b.area;
                b.minX = std::min(b.minX, x); b.maxX = std::max(b.maxX, x);
                b.minY = std::min(b.minY, y); b.maxY = std::max(b.maxY, y);
                const int nx[4] = { x - 1, x + 1, x, x };
                const int ny[4] = { y, y, y - 1, y + 1 };
                for (int k = 0; k < 4; ++k) {
                    if (nx[k] < 0 || ny[k] < 0 || nx[k] >= w || ny[k] >= h) continue;
                    const size_t ni = size_t(ny[k]) * w + nx[k];
                    if (mask[ni] && !seen[ni]) { seen[ni] = 1; stack.push_back(int(ni)); }
                }
            }
            blobs.push_back(b);
        }

    // 4) keep blobs that look like a head: size, aspect ratio, fill
    std::sort(blobs.begin(), blobs.end(), [](const Blob &a, const Blob &b) { return a.area > b.area; });
    for (const Blob &b : blobs) {
        const int bw = b.maxX - b.minX + 1, bh = b.maxY - b.minY + 1;
        const double aspect = double(bw) / bh;
        const double fill   = double(b.area) / (double(bw) * bh);
        if (b.area < frameArea * 0.006 || b.area > frameArea * 0.45) continue;
        if (aspect < 0.55 || aspect > 1.45) continue;
        if (fill < 0.50) continue;

        QRectF r(double(b.minX) / w, double(b.minY) / h, double(bw) / w, double(bh) / h);
        const double mx = r.width() * 0.08, my = r.height() * 0.08;      // small margin
        r.adjust(-mx, -my, mx, my);
        result.append(r.intersected(QRectF(0, 0, 1, 1)));
        if (result.size() >= 4)
            break;
    }
    return result;
}

#ifdef XCAM_HAVE_OPENCV
// ---------------------------------------------------------------
// OpenCV engine: Haar cascade
// ---------------------------------------------------------------
cv::CascadeClassifier &cascade(bool *ok)
{
    static cv::CascadeClassifier classifier;
    static bool tried = false, loaded = false;
    if (!tried) {
        tried = true;
        const QString name = "haarcascade_frontalface_default.xml";
        const QStringList candidates = {
            QCoreApplication::applicationDirPath() + "/" + name,
            ThirdParty::haarCascade(),                              // thirdparty/opencv/
            QSettings().value("tracking/cascade").toString(),
        };
        for (const QString &c : candidates)
            if (!c.isEmpty() && QFileInfo::exists(c) && classifier.load(c.toStdString())) { loaded = true; break; }
    }
    *ok = loaded;
    return classifier;
}

QList<QRectF> detectHaar(const QImage &source, bool *available)
{
    QList<QRectF> result;
    cv::CascadeClassifier &c = cascade(available);
    if (!*available || source.isNull())
        return result;

    const QImage gray = source.scaledToWidth(480, Qt::FastTransformation)
                              .convertToFormat(QImage::Format_Grayscale8);
    cv::Mat m(gray.height(), gray.width(), CV_8UC1, const_cast<uchar *>(gray.constBits()), size_t(gray.bytesPerLine()));
    cv::Mat eq;
    cv::equalizeHist(m, eq);

    std::vector<cv::Rect> faces;
    c.detectMultiScale(eq, faces, 1.15, 5, 0, cv::Size(40, 40));
    for (const cv::Rect &f : faces)
        result.append(QRectF(double(f.x) / gray.width(), double(f.y) / gray.height(),
                             double(f.width) / gray.width(), double(f.height) / gray.height()));
    return result;
}
#endif

} // namespace

// ---------------------------------------------------------------
// Worker
// ---------------------------------------------------------------
void FaceDetectorWorker::detect(const QImage &image)
{
    QList<QRectF> faces;
    QString engine = "Built-in colour tracker";

#ifdef XCAM_HAVE_OPENCV
    bool haar = false;
    faces = detectHaar(image, &haar);
    if (haar)
        engine = "OpenCV Haar cascade";
    else
        faces = detectSkinBlobs(image);
#else
    faces = detectSkinBlobs(image);
#endif

    emit detected(faces, image.size(), engine);
}

// ---------------------------------------------------------------
// Tracker
// ---------------------------------------------------------------
QString FaceTracker::engineName()
{
#ifdef XCAM_HAVE_OPENCV
    return "OpenCV (falls back to built-in if the cascade file is missing)";
#else
    return "Built-in colour tracker";
#endif
}

FaceTracker::FaceTracker(QObject *parent)
    : QObject(parent)
{
    qRegisterMetaType<QList<QRectF>>("QList<QRectF>");

    m_worker = new FaceDetectorWorker;
    m_worker->moveToThread(&m_thread);
    connect(&m_thread, &QThread::finished, m_worker, &QObject::deleteLater);
    connect(this, &FaceTracker::requestDetect, m_worker, &FaceDetectorWorker::detect, Qt::QueuedConnection);
    connect(m_worker, &FaceDetectorWorker::detected, this, &FaceTracker::onDetected, Qt::QueuedConnection);
    m_thread.start(QThread::LowPriority);
    m_throttle.start();
}

FaceTracker::~FaceTracker()
{
    m_thread.quit();
    m_thread.wait(2000);
}

void FaceTracker::setEnabled(bool on)
{
    m_enabled = on;
    if (!on) {
        m_tracks.clear();
        emit facesChanged({}, QSize());
    }
}

void FaceTracker::submit(const QVideoFrame &frame)
{
    if (!m_enabled || m_busy || m_throttle.elapsed() < 110)       // ~9 detections per second
        return;

    const QImage img = frame.toImage();
    if (img.isNull())
        return;

    m_throttle.restart();
    m_busy = true;
    emit requestDetect(img);
}

void FaceTracker::onDetected(const QList<QRectF> &faces, const QSize &imageSize, const QString &)
{
    m_busy = false;
    if (!m_enabled)
        return;

    // Match new detections to existing tracks (nearest centre) and smooth the motion
    QList<bool> used(faces.size(), false);
    for (Track &t : m_tracks) {
        int best = -1;
        qreal bestDist = 0.25;                                     // max centre jump (normalised)
        for (int i = 0; i < faces.size(); ++i) {
            if (used[i]) continue;
            const QPointF d = faces[i].center() - t.rect.center();
            const qreal dist = std::sqrt(d.x() * d.x() + d.y() * d.y());
            if (dist < bestDist) { bestDist = dist; best = i; }
        }
        if (best >= 0) {
            used[best] = true;
            const QRectF &n = faces[best];
            t.rect = QRectF(t.rect.x() * 0.5 + n.x() * 0.5, t.rect.y() * 0.5 + n.y() * 0.5,
                            t.rect.width() * 0.5 + n.width() * 0.5, t.rect.height() * 0.5 + n.height() * 0.5);
            t.misses = 0;
        } else {
            ++t.misses;
        }
    }
    m_tracks.erase(std::remove_if(m_tracks.begin(), m_tracks.end(),
                                  [](const Track &t) { return t.misses > 3; }), m_tracks.end());
    for (int i = 0; i < faces.size(); ++i)
        if (!used[i])
            m_tracks.append({ faces[i], 0 });

    QList<QRectF> out;
    for (const Track &t : m_tracks)
        out.append(t.rect);
    emit facesChanged(out, imageSize);
}
