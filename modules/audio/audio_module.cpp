// ======================= audio_module.cpp =======================
#include "audio_module.h"
#include "../core/ffmpeg_job.h"
#include "../core/module_window.h"
#include "../core/third_party.h"
#include "../../audio_meter.h"

#include <QAudioDevice>
#include <QAudioSink>
#include <QAudioSource>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QMediaDevices>
#include <QMessageBox>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QRegularExpression>
#include <QSettings>
#include <QSlider>
#include <QSpinBox>
#include <QTimer>
#include <cmath>
#include <vector>

#ifdef Q_OS_WIN
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <windows.h>
#  include <mmdeviceapi.h>
#  include <audioclient.h>
#endif

// ===============================================================
// WAV writer
// ===============================================================
namespace {
void put32(QByteArray &b, quint32 v) { for (int i = 0; i < 4; ++i) b.append(char((v >> (8 * i)) & 0xFF)); }
void put16(QByteArray &b, quint16 v) { for (int i = 0; i < 2; ++i) b.append(char((v >> (8 * i)) & 0xFF)); }
int g_rate = 48000;
}

bool WavWriter::open(const QString &path, int sampleRate, int channels)
{
    close();
    m_file.setFileName(path);
    if (!m_file.open(QIODevice::WriteOnly))
        return false;
    m_channels = qMax(1, channels);
    m_frames = 0;
    g_rate = sampleRate;
    QByteArray h;
    h.append("RIFF"); put32(h, 36); h.append("WAVEfmt "); put32(h, 16); put16(h, 1); put16(h, quint16(m_channels));
    put32(h, quint32(sampleRate)); put32(h, quint32(sampleRate * m_channels * 2)); put16(h, quint16(m_channels * 2)); put16(h, 16);
    h.append("data"); put32(h, 0);
    m_file.write(h);
    return true;
}

void WavWriter::writeFloat(const float *in, qint64 samples)
{
    if (!m_file.isOpen()) return;
    QByteArray out(int(samples * 2), 0);
    qint16 *o = reinterpret_cast<qint16 *>(out.data());
    for (qint64 i = 0; i < samples; ++i)
        o[i] = qint16(qBound(-1.0f, in[i], 1.0f) * 32767.0f);
    m_file.write(out);
    m_frames += samples / m_channels;
}

void WavWriter::writeSilenceFrames(qint64 frames)
{
    if (!m_file.isOpen() || frames <= 0) return;
    const QByteArray zeros(int(qMin<qint64>(frames, 48000) * m_channels * 2), 0);
    qint64 left = frames;
    while (left > 0) {
        const qint64 n = qMin<qint64>(left, 48000);
        m_file.write(zeros.constData(), n * m_channels * 2);
        left -= n;
    }
    m_frames += frames;
}

void WavWriter::close()
{
    if (!m_file.isOpen()) return;
    const quint32 data = quint32(m_frames * m_channels * 2);
    QByteArray a; put32(a, 36 + data);
    QByteArray b; put32(b, data);
    m_file.seek(4);  m_file.write(a);
    m_file.seek(40); m_file.write(b);
    m_file.close();
}

// ===============================================================
// Microphone track
// ===============================================================
MicTrack::MicTrack(QObject *parent) : QObject(parent) {}
MicTrack::~MicTrack() { stop(); }

void MicTrack::start(int deviceIndex)
{
    stop();
    const auto devs = QMediaDevices::audioInputs();
    if (devs.isEmpty()) return;
    const QAudioDevice dev = devs.value(deviceIndex, QMediaDevices::defaultAudioInput());
    m_format = dev.preferredFormat();
    m_source = new QAudioSource(dev, m_format, this);
    m_io = m_source->start();
    if (!m_io) { delete m_source; m_source = nullptr; return; }
    connect(m_io, &QIODevice::readyRead, this, &MicTrack::onReadyRead);
}

void MicTrack::stop()
{
    endRecording();
    setMonitoring(false);
    if (m_source) { m_source->stop(); delete m_source; m_source = nullptr; }
    m_io = nullptr;
    m_level = 0;
}

void MicTrack::beginRecording(const QString &path)
{
    if (m_source)
        m_wav.open(path, m_format.sampleRate(), m_format.channelCount());
}

void MicTrack::endRecording() { m_wav.close(); }

void MicTrack::setMonitoring(bool on)
{
    m_monitor = on;
    if (!on) {
        if (m_sink) { m_sink->stop(); delete m_sink; m_sink = nullptr; m_sinkIo = nullptr; }
        return;
    }
    if (m_sink || !m_source) return;
    QAudioFormat f;
    f.setSampleRate(m_format.sampleRate());
    f.setChannelCount(m_format.channelCount());
    f.setSampleFormat(QAudioFormat::Int16);
    const QAudioDevice out = QMediaDevices::defaultAudioOutput();
    if (!out.isFormatSupported(f)) { m_monitor = false; return; }
    m_sink = new QAudioSink(out, f, this);
    m_sinkIo = m_sink->start();
}

void MicTrack::onReadyRead()
{
    if (!m_io) return;
    const QByteArray data = m_io->readAll();
    if (data.isEmpty()) return;

    // ---- to float ----
    std::vector<float> x;
    switch (m_format.sampleFormat()) {
    case QAudioFormat::UInt8: for (uchar c : data) x.push_back((int(c) - 128) / 128.0f); break;
    case QAudioFormat::Int16: { auto *s = reinterpret_cast<const qint16 *>(data.constData()); for (int i = 0; i < data.size() / 2; ++i) x.push_back(s[i] / 32768.0f); break; }
    case QAudioFormat::Int32: { auto *s = reinterpret_cast<const qint32 *>(data.constData()); for (int i = 0; i < data.size() / 4; ++i) x.push_back(float(s[i]) / 2147483648.0f); break; }
    case QAudioFormat::Float: { auto *s = reinterpret_cast<const float *>(data.constData()); x.assign(s, s + data.size() / 4); break; }
    default: return;
    }
    if (x.empty()) return;

    // ---- processing: gain, high-pass (80 Hz) + noise gate ----
    const float gain = m_muted ? 0.0f : m_gain;
    const int ch = qMax(1, m_format.channelCount());
    static thread_local std::vector<float> prevIn(8, 0.0f), prevOut(8, 0.0f);
    const float a = std::exp(-2.0f * 3.14159265f * 80.0f / float(m_format.sampleRate()));
    float peak = 0.0f;
    for (size_t i = 0; i < x.size(); ++i) {
        float v = x[i];
        if (m_nr) {
            const size_t c = i % size_t(qMin(ch, 8));
            const float y = a * (prevOut[c] + v - prevIn[c]);
            prevIn[c] = v; prevOut[c] = y; v = y;
        }
        x[i] = v * gain;
        peak = qMax(peak, std::abs(x[i]));
    }
    if (m_nr) {
        const float thr = std::pow(10.0f, m_gateDb / 20.0f);
        m_env = qMax(peak, m_env * 0.92f);
        const float target = (m_env > thr) ? 1.0f : 0.04f;
        const float step = (target > m_gateGain) ? 0.5f : 0.12f;             // quick attack, slower release
        m_gateGain += (target - m_gateGain) * step;
        for (float &v : x) v *= m_gateGain;
        peak *= m_gateGain;
    }
    const float db = 20.0f * std::log10(qMax(peak, 1e-5f));
    m_level = qBound(0.0f, (db + 60.0f) / 60.0f, 1.0f);

    if (m_wav.isOpen())
        m_wav.writeFloat(x.data(), qint64(x.size()));
    if (m_monitor && m_sinkIo) {
        QByteArray o(int(x.size() * 2), 0);
        qint16 *p = reinterpret_cast<qint16 *>(o.data());
        for (size_t i = 0; i < x.size(); ++i) p[i] = qint16(qBound(-1.0f, x[i], 1.0f) * 32767.0f);
        m_sinkIo->write(o);
    }
}

// ===============================================================
// System audio: WASAPI loopback
// ===============================================================
void LoopbackCapture::beginRecording(const QString &wavPath)
{
    QMutexLocker l(&m_mutex);
    m_path = wavPath;
    m_startRequest = true;
}

void LoopbackCapture::endRecording()
{
    QMutexLocker l(&m_mutex);
    m_stopRequest = true;
}

void LoopbackCapture::run()
{
#ifdef Q_OS_WIN
    if (FAILED(CoInitializeEx(nullptr, COINIT_MULTITHREADED)))
        return;
    IMMDeviceEnumerator *enumerator = nullptr;
    IMMDevice *device = nullptr;
    IAudioClient *client = nullptr;
    IAudioCaptureClient *capture = nullptr;
    WAVEFORMATEX *wfx = nullptr;

    auto cleanup = [&]{
        if (client) client->Stop();
        if (capture) capture->Release();
        if (client) client->Release();
        if (device) device->Release();
        if (enumerator) enumerator->Release();
        if (wfx) CoTaskMemFree(wfx);
        CoUninitialize();
    };

    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, __uuidof(IMMDeviceEnumerator),
                                reinterpret_cast<void **>(&enumerator))) ||
        FAILED(enumerator->GetDefaultAudioEndpoint(eRender, eConsole, &device)) ||
        FAILED(device->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, reinterpret_cast<void **>(&client))) ||
        FAILED(client->GetMixFormat(&wfx)) ||
        FAILED(client->Initialize(AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_LOOPBACK, 10000000, 0, wfx, nullptr)) ||
        FAILED(client->GetService(__uuidof(IAudioCaptureClient), reinterpret_cast<void **>(&capture))) ||
        FAILED(client->Start())) {
        cleanup();
        return;
    }
    m_available = true;

    const int ch = wfx->nChannels, rate = int(wfx->nSamplesPerSec), bits = wfx->wBitsPerSample;
    WavWriter wav;
    QElapsedTimer wall;
    qint64 written = 0;
    bool rec = false;
    std::vector<float> buf;

    while (!m_quit) {
        {
            QMutexLocker l(&m_mutex);
            if (m_startRequest) { m_startRequest = false; if (wav.open(m_path, rate, ch)) { wall.start(); written = 0; rec = true; } }
            if (m_stopRequest)  { m_stopRequest = false; if (rec) { wav.close(); rec = false; } }
        }
        Sleep(8);

        float blockPeak = 0.0f;
        UINT32 packet = 0;
        capture->GetNextPacketSize(&packet);
        while (packet > 0) {
            BYTE *data = nullptr; UINT32 frames = 0; DWORD flags = 0;
            if (FAILED(capture->GetBuffer(&data, &frames, &flags, nullptr, nullptr))) break;
            buf.assign(size_t(frames) * ch, 0.0f);
            if (!(flags & AUDCLNT_BUFFERFLAGS_SILENT) && data) {
                if (bits == 32) {
                    const float *f = reinterpret_cast<const float *>(data);
                    for (size_t i = 0; i < buf.size(); ++i) buf[i] = f[i];
                } else if (bits == 16) {
                    const qint16 *s = reinterpret_cast<const qint16 *>(data);
                    for (size_t i = 0; i < buf.size(); ++i) buf[i] = s[i] / 32768.0f;
                }
            }
            const float gain = m_gain;
            for (float &v : buf) { v *= gain; blockPeak = qMax(blockPeak, std::abs(v)); }
            if (rec) {
                const qint64 expected = wall.elapsed() * rate / 1000;
                const qint64 deficit = expected - written - qint64(frames);
                if (deficit > rate / 50) { wav.writeSilenceFrames(deficit); written += deficit; }   // keeps sync during silence
                wav.writeFloat(buf.data(), qint64(buf.size()));
                written += frames;
            }
            capture->ReleaseBuffer(frames);
            capture->GetNextPacketSize(&packet);
        }
        // no packets while nothing plays: pad silence so the track stays in sync with the video
        if (rec) {
            const qint64 expected = wall.elapsed() * rate / 1000;
            if (expected - written > rate / 25) { wav.writeSilenceFrames(expected - written); written = expected; }
        }
        const float db = 20.0f * std::log10(qMax(blockPeak, 1e-5f));
        const float lv = qBound(0.0f, (db + 60.0f) / 60.0f, 1.0f);
        m_level = qMax(lv, m_level * 0.85f);
    }
    if (rec) wav.close();
    cleanup();
#endif
}

// ===============================================================
// Module
// ===============================================================
QList<LayerAnim> AudioModule::animation() const
{
    const double ph[5] = { 0.0, 0.2, 0.4, 0.6, 0.8 };
    const double cx[5] = { 11.5, 21.5, 31.5, 41.5, 51.5 };
    QList<LayerAnim> a;
    for (int i = 0; i < 5; ++i)
        a.append({ QString("l%1").arg(i), LayerAnim::Type::BarY, 0.7, 0, 1100 + i * 90.0, ph[i], cx[i], 52 });
    return a;
}

void AudioModule::start()
{
    QSettings s;
    m_saveTracks  = s.value("audio/saveTracks", true).toBool();
    m_autoMux     = s.value("audio/autoMux", false).toBool();
    m_mixed       = s.value("audio/mixed", false).toBool();
    m_denoiseMux  = s.value("audio/denoiseMux", false).toBool();
    m_offsetMs    = s.value("audio/offsetMs", 0).toInt();

    m_mic.setGain(s.value("audio/micVolume", 100).toInt() / 100.0f);
    m_mic.setMuted(s.value("audio/micMuted", false).toBool());
    m_mic.setNoiseReduction(s.value("audio/nr", false).toBool(), s.value("audio/gate", -50).toInt());
    m_loop.setGain(s.value("audio/sysVolume", 100).toInt() / 100.0f);
    m_loop.start(QThread::LowPriority);

    connect(&StudioHost::instance(), &StudioHost::recordingStarted, this, &AudioModule::onRecordingStarted);
    connect(&StudioHost::instance(), &StudioHost::recordingFinished, this, &AudioModule::onRecordingFinished);
}

void AudioModule::onRecordingStarted(const QString &videoPath)
{
    if (!m_saveTracks || videoPath.isEmpty())
        return;
    m_activeVideo = videoPath;
    if (!m_mic.isRunning())
        m_mic.start(QSettings().value("audio/micDevice", 0).toInt());
    m_mic.beginRecording(videoPath + ".mic.wav");
    m_loop.beginRecording(videoPath + ".system.wav");
}

void AudioModule::onRecordingFinished(const QString &videoPath)
{
    if (m_activeVideo.isEmpty())
        return;
    m_activeVideo.clear();
    m_mic.endRecording();
    m_loop.endRecording();
    if (!window() || !window()->isVisible())
        m_mic.stop();                                   // the microphone is only open while it is needed

    if (!m_autoMux)
        return;
    const StudioHost &h = StudioHost::instance();
    if (!h.hasFfmpeg()) { h.toast("FFmpeg not found - audio tracks were saved as WAV files only", 2); return; }

    // give the writer thread a moment to finish the files
    QTimer::singleShot(900, this, [this, videoPath]{
        const QString mic = videoPath + ".mic.wav", sys = videoPath + ".system.wav";
        QStringList inputs;
        if (QFileInfo(mic).size() > 100)  inputs << mic;
        if (QFileInfo(sys).size() > 100)  inputs << sys;
        if (inputs.isEmpty()) return;

        QStringList args = { "-i", videoPath };
        for (const QString &in : inputs) {
            if (m_offsetMs != 0) args << "-itsoffset" << QString::number(m_offsetMs / 1000.0, 'f', 3);
            args << "-i" << in;
        }
        const QString out = QFileInfo(videoPath).dir().filePath(QFileInfo(videoPath).completeBaseName() + "_tracks.mp4");
        if (m_mixed && inputs.size() == 2) {
            args << "-filter_complex" << "[1:a][2:a]amix=inputs=2:duration=longest:normalize=0[a]" << "-map" << "0:v" << "-map" << "[a]";
        } else {
            args << "-map" << "0:v";
            for (int i = 0; i < inputs.size(); ++i) args << "-map" << QString("%1:a").arg(i + 1);
            for (int i = 0; i < inputs.size(); ++i)
                args << QString("-metadata:s:a:%1").arg(i) << QString("title=%1").arg(inputs[i].endsWith(".mic.wav") ? "Microphone" : "System audio");
            if (m_denoiseMux && inputs.first().endsWith(".mic.wav"))
            {
                // AI noise reduction (RNNoise) when a model is in thirdparty/rnnoise, otherwise spectral denoise
                QString rn = ThirdParty::rnnoiseModel();
                rn.replace('\\', '/'); rn.replace(':', "\\:");
                args << "-filter:a:0" << (rn.isEmpty() ? QString("afftdn=nf=-28,highpass=f=80")
                                                       : QString("highpass=f=80,arnndn=m='%1'").arg(rn));
            }
        }
        args << "-c:v" << "copy" << "-c:a" << "aac" << "-b:a" << "192k" << out;
        auto *job = new FfmpegJob(this);
        connect(job, &FfmpegJob::finished, this, [=](bool ok, const QString &err){
            StudioHost::instance().toast(ok ? "Multi-track video saved: " + out : "Audio mux failed: " + err.left(120), ok ? 1 : 3);
            job->deleteLater();
        });
        job->run(StudioHost::instance().ffmpegPath(), args, 0);
    });
}

QWidget *AudioModule::createWindow()
{
    auto *w = new ModuleWindow(this, QSize(900, 800));
    QSettings s;

    // ================= microphone =================
    auto *mbox = new QGroupBox("Microphone");
    auto *mf = new QFormLayout(mbox);
    auto *dev = new QComboBox;
    const auto devs = QMediaDevices::audioInputs();
    for (const auto &d : devs) dev->addItem(d.description());
    dev->setCurrentIndex(qBound(0, s.value("audio/micDevice", 0).toInt(), qMax(0, int(devs.size()) - 1)));
    auto *test = new QPushButton("Test microphone");
    test->setCheckable(true);
    auto *meter = new AudioMeterBar;
    auto *vol = new QSlider(Qt::Horizontal); vol->setRange(0, 200); vol->setValue(s.value("audio/micVolume", 100).toInt());
    auto *mute = new QCheckBox("Mute"); mute->setChecked(s.value("audio/micMuted", false).toBool());
    auto *nr = new QCheckBox("Noise reduction (80 Hz high-pass + noise gate)"); nr->setChecked(s.value("audio/nr", false).toBool());
    auto *gate = new QSlider(Qt::Horizontal); gate->setRange(-80, -20); gate->setValue(s.value("audio/gate", -50).toInt());
    auto *mon = new QCheckBox("Monitor my microphone in my headphones (use headphones!)");
    mf->addRow("Device", dev);
    auto *tr = new QHBoxLayout; tr->addWidget(test); tr->addWidget(meter, 1);
    mf->addRow("", tr);
    mf->addRow("Volume", vol); mf->addRow("", mute); mf->addRow("", nr); mf->addRow("Gate threshold (dB)", gate); mf->addRow("", mon);
    w->body()->addWidget(mbox);

    // ================= system audio =================
    auto *sbox = new QGroupBox("System audio (everything you hear)");
    auto *sf = new QFormLayout(sbox);
    auto *smeter = new AudioMeterBar;
    auto *svol = new QSlider(Qt::Horizontal); svol->setRange(0, 200); svol->setValue(s.value("audio/sysVolume", 100).toInt());
    auto *sstate = new QLabel;
    sf->addRow("Level", smeter); sf->addRow("Volume", svol); sf->addRow("", sstate);
    w->body()->addWidget(sbox);

    // ================= recording options =================
    auto *rbox = new QGroupBox("With every recording");
    auto *rf = new QVBoxLayout(rbox);
    auto *save = new QCheckBox("Save microphone and system audio as separate tracks (<video>.mic.wav / <video>.system.wav)");
    save->setChecked(m_saveTracks);
    auto *mux = new QCheckBox("Then create a copy of the video with the tracks inside (needs FFmpeg)");
    mux->setChecked(m_autoMux);
    auto *mixed = new QCheckBox("Mix microphone and system audio into ONE track (otherwise two separate tracks)");
    mixed->setChecked(m_mixed);
    auto *dn = new QCheckBox("Clean the microphone track with FFmpeg noise reduction (afftdn)");
    dn->setChecked(m_denoiseMux);
    auto *off = new QSpinBox; off->setRange(-2000, 2000); off->setSuffix(" ms"); off->setValue(m_offsetMs);
    auto *offRow = new QHBoxLayout; offRow->addWidget(new QLabel("Audio / video sync offset")); offRow->addWidget(off); offRow->addStretch(1);
    rf->addWidget(save); rf->addWidget(mux); rf->addWidget(mixed); rf->addWidget(dn); rf->addLayout(offRow);
    w->body()->addWidget(rbox);

    // ================= tools =================
    auto *tbox = new QGroupBox("Tools for an audio track");
    auto *tl = new QVBoxLayout(tbox);
    auto *fileRow = new QHBoxLayout;
    auto *file = new QLineEdit; file->setPlaceholderText("Choose a track (.wav) or any audio / video file");
    auto *browse = new QPushButton("Browse...");
    fileRow->addWidget(file, 1); fileRow->addWidget(browse);
    tl->addLayout(fileRow);
    auto *btns = new QHBoxLayout;
    auto *detect = new QPushButton("Detect silence");
    auto *strip = new QPushButton("Remove silence (new file)");
    auto *conv = new QComboBox; conv->addItems({ "FLAC", "MP3", "WAV" });
    auto *exp = new QPushButton("Export as");
    btns->addWidget(detect); btns->addWidget(strip); btns->addStretch(1); btns->addWidget(exp); btns->addWidget(conv);
    tl->addLayout(btns);
    auto *log = new QPlainTextEdit; log->setReadOnly(true); log->setMaximumHeight(110);
    auto *bar = new QProgressBar; bar->setRange(0, 100);
    tl->addWidget(log); tl->addWidget(bar);
    w->body()->addWidget(tbox);
    w->body()->addStretch(1);

    // ---- wiring: microphone ----
    auto *timer = new QTimer(w);
    timer->setInterval(50);
    QObject::connect(timer, &QTimer::timeout, w, [=]{
        meter->setLevel(m_mic.level());
        smeter->setLevel(m_loop.level());
        sstate->setText(m_loop.available() ? "System audio capture is active." :
#ifdef Q_OS_WIN
            "System audio capture could not start (no output device?)."
#else
            "System audio capture is available on Windows only."
#endif
        );
    });
    timer->start();

    QObject::connect(test, &QPushButton::toggled, w, [=](bool on){
        if (on) m_mic.start(dev->currentIndex()); else if (m_activeVideo.isEmpty()) m_mic.stop();
        test->setText(on ? "Stop test" : "Test microphone");
    });
    QObject::connect(dev, QOverload<int>::of(&QComboBox::currentIndexChanged), w, [=](int i){
        QSettings().setValue("audio/micDevice", i);
        if (m_mic.isRunning()) m_mic.start(i);
    });
    QObject::connect(vol, &QSlider::valueChanged, w, [=](int v){ QSettings().setValue("audio/micVolume", v); m_mic.setGain(v / 100.0f); });
    QObject::connect(mute, &QCheckBox::toggled, w, [=](bool on){ QSettings().setValue("audio/micMuted", on); m_mic.setMuted(on); });
    auto applyNr = [=]{ QSettings().setValue("audio/nr", nr->isChecked()); QSettings().setValue("audio/gate", gate->value()); m_mic.setNoiseReduction(nr->isChecked(), gate->value()); };
    QObject::connect(nr, &QCheckBox::toggled, w, applyNr);
    QObject::connect(gate, &QSlider::valueChanged, w, applyNr);
    QObject::connect(mon, &QCheckBox::toggled, w, [=](bool on){ m_mic.setMonitoring(on); });
    QObject::connect(svol, &QSlider::valueChanged, w, [=](int v){ QSettings().setValue("audio/sysVolume", v); m_loop.setGain(v / 100.0f); });
    QObject::connect(save, &QCheckBox::toggled, w, [=](bool on){ m_saveTracks = on; QSettings().setValue("audio/saveTracks", on); });
    QObject::connect(mux, &QCheckBox::toggled, w, [=](bool on){ m_autoMux = on; QSettings().setValue("audio/autoMux", on); });
    QObject::connect(mixed, &QCheckBox::toggled, w, [=](bool on){ m_mixed = on; QSettings().setValue("audio/mixed", on); });
    QObject::connect(dn, &QCheckBox::toggled, w, [=](bool on){ m_denoiseMux = on; QSettings().setValue("audio/denoiseMux", on); });
    QObject::connect(off, QOverload<int>::of(&QSpinBox::valueChanged), w, [=](int v){ m_offsetMs = v; QSettings().setValue("audio/offsetMs", v); });

    // ---- wiring: tools ----
    auto *job = new FfmpegJob(w);
    QObject::connect(job, &FfmpegJob::progress, bar, &QProgressBar::setValue);
    QObject::connect(job, &FfmpegJob::log, w, [=](const QString &t){
        static const QRegularExpression re("silence_(start|end): ([0-9.]+)(?: \\| silence_duration: ([0-9.]+))?");
        auto it = re.globalMatch(t);
        while (it.hasNext()) {
            const auto m = it.next();
            log->appendPlainText(m.captured(1) == "start" ? QString("Silence from %1 s").arg(m.captured(2))
                                                          : QString("   ... until %1 s  (%2 s)").arg(m.captured(2), m.captured(3)));
        }
    });
    QObject::connect(job, &FfmpegJob::finished, w, [=](bool ok, const QString &err){
        log->appendPlainText(ok ? "Done." : "Failed: " + err.left(200));
    });
    QObject::connect(browse, &QPushButton::clicked, w, [=]{
        const QString f = QFileDialog::getOpenFileName(w, "Audio track", StudioHost::instance().outputDir(), "Audio / video (*.wav *.mp3 *.flac *.m4a *.mp4 *.mkv *.webm)");
        if (!f.isEmpty()) file->setText(f);
    });
    auto needFfmpeg = [=]{
        if (!StudioHost::instance().hasFfmpeg()) { QMessageBox::warning(w, "Audio Studio", "FFmpeg was not found. Install it with:  winget install Gyan.FFmpeg"); return false; }
        if (!QFileInfo::exists(file->text())) { QMessageBox::warning(w, "Audio Studio", "Choose a track first."); return false; }
        return true;
    };
    QObject::connect(detect, &QPushButton::clicked, w, [=]{
        if (!needFfmpeg()) return;
        log->clear(); log->appendPlainText("Looking for silences longer than 1 s below -40 dB...");
        job->run(StudioHost::instance().ffmpegPath(), { "-i", file->text(), "-af", "silencedetect=noise=-40dB:d=1", "-f", "null", "-" },
                 FfmpegJob::probeDuration(StudioHost::instance().ffmpegPath(), file->text()));
    });
    QObject::connect(strip, &QPushButton::clicked, w, [=]{
        if (!needFfmpeg()) return;
        const QString out = QFileInfo(file->text()).dir().filePath(QFileInfo(file->text()).completeBaseName() + "_nosilence.wav");
        log->appendPlainText("Writing " + out);
        job->run(StudioHost::instance().ffmpegPath(), { "-i", file->text(), "-vn", "-af", "silenceremove=start_periods=1:start_duration=0.1:start_threshold=-40dB:stop_periods=-1:stop_duration=1:stop_threshold=-40dB", out },
                 FfmpegJob::probeDuration(StudioHost::instance().ffmpegPath(), file->text()));
    });
    QObject::connect(exp, &QPushButton::clicked, w, [=]{
        if (!needFfmpeg()) return;
        const QString ext = conv->currentText().toLower();
        const QString out = QFileInfo(file->text()).dir().filePath(QFileInfo(file->text()).completeBaseName() + "_export." + ext);
        QStringList args = { "-i", file->text(), "-vn" };
        if (ext == "mp3") args << "-c:a" << "libmp3lame" << "-q:a" << "2";
        else if (ext == "flac") args << "-c:a" << "flac";
        args << out;
        log->appendPlainText("Writing " + out);
        job->run(StudioHost::instance().ffmpegPath(), args, FfmpegJob::probeDuration(StudioHost::instance().ffmpegPath(), file->text()));
    });

    if (!StudioHost::instance().lastRecording().isEmpty()) {
        const QString mic = StudioHost::instance().lastRecording() + ".mic.wav";
        if (QFileInfo::exists(mic)) file->setText(mic);
    }
    return w;
}
