
---

# 🎥 XCamScreen — Camera & Screen Recorder

> A fast, offline, and privacy-focused camera and screen recording software built using **Qt C++**.

<p align="left">
  <img src="https://img.shields.io/badge/status-Stable-brightgreen.svg" />
  <img src="https://img.shields.io/github/license/arshc0der/XCamScreen?color=green" />
  <img src="https://img.shields.io/badge/platform-Windows-blue.svg" />
  <img src="https://img.shields.io/badge/language-C++-00599C.svg" />
  <img src="https://img.shields.io/badge/framework-Qt%206-41cd52.svg" />
  <img src="https://img.shields.io/badge/recording-Cam%20%2B%20Screen-orange.svg" />
  <img src="https://img.shields.io/badge/privacy-100%25%20Offline-red.svg" />
  <img src="https://img.shields.io/badge/contributions-welcome-yellow.svg" />
  <img src="https://img.shields.io/github/stars/arshc0der/XCamScreen?style=social" />
  <img src="https://img.shields.io/github/forks/arshc0der/XCamScreen?style=social" />
</p>

<p align="center">
  <img src="preview/1.png" width="100%" alt="XCamScreen Banner"/>
</p>

---

## 📥 Download Stable Version (Microsoft Store)

> The safest and most verified download is provided through the **Microsoft Store**.

<!-- Microsoft Store Badge -->

<a href="https://apps.microsoft.com/detail/9pbb1xtrgvmw?referrer=appbadge&mode=direct">
  <img src="https://get.microsoft.com/images/en-us%20dark.svg" width="200"/>
</a>

---

## 📌 Overview

**XCamScreen** is a fast and lightweight recording tool that allows you to record your **webcam**, **screen**, or **both together (Picture-in-Picture)** with audio support.
Designed for **teachers, gamers, content creators, professionals, and students** — XCamScreen delivers smooth, high-quality recordings with **zero internet dependency and zero tracking**.

---

## ✨ Features

### 🔹 Recording Modes

| Mode           | Description                            |
| -------------- | -------------------------------------- |
| 🎥 Camera Mode | Records webcam video                   |
| 🖥 Screen Mode | Captures desktop screen                |
| 🔳 PiP Mode    | Records webcam + screen simultaneously |
| 🪟 Window Mode | Records a single application window    |
| 🎙 Audio Mode  | Audio-only recording (M4A / MP3 / FLAC / WAV ...) |

### 🔹 New in 5.1

* 📦 Drop-in `thirdparty/` folder: put `ffmpeg.exe` in `thirdparty/ffmpeg/` and everything finds it (see `thirdparty/README.md`)

### 🔹 New in 5.0 - XCamScreen Studio

* 🎬 **10 modules** with animated SVG icons: Presentation, Whiteboard, Cursor Studio, Webcam Studio, Smart Zoom, Audio Studio, Transcript & Subtitles, Teleprompter, Video-to-Documentation, Video Editor - see `MODULES.md`

### 🔹 New in 4.2

* 🛠 Fixed screen-recording glitches (compatibility capture, working hardware-encoding switch)
* 🔴 Click effect (red ripple), cursor halo
* 🎥 NVIDIA Broadcast / OBS Virtual Camera support (via ffmpeg)

### 🔹 New in 4.1

* 🖼 **Background replacement** (blur / color / 10 presets / your image) with green-screen or learned-background detection, plus video filters - recorded into the file

### 🔹 New in 4.0 - see `USER_GUIDE.md` and `CHANGELOG.md`

* ⌨ Editable hotkeys, ⚙ Behavior settings (tray, autostart, file naming, disk threshold), 📍 markers, 🔠 UI text size, accent presets

### 🔹 New in 3.0 (OBS-style)

* 🌗 **Dark (black) / Light (white) themes**, dockable OBS-style panels, scenes, audio mixer with level meter
* 🎞 **Export options**: MP4 / MKV / MOV / WebM / AVI, H.264 / H.265 / VP9 / AV1 - only what your PC can encode
* 🩺 **System Check**: detects displays, cameras, FPS limits and encoders, benchmarks capture and recommends settings
* 🖥 Multi-display and per-window capture
* 🧩 All icons are SVG and follow the theme

* 🎯 **Face tracking** (experimental), composition guides, camera controls, live stats, recording manager, auto-stop, settings export/import

### 🔹 Additional Capabilities

* 🎤 Microphone audio recording
* ⚡ Hardware acceleration for smoother performance
* 🖼 Capture snapshots anytime
* 🎚 Adjustable resolution, FPS & bitrate
* 📂 Automatic file saving to selected folder
* 🔐 **100% offline recording — no cloud uploads, no tracking**
* 🎬 Quality presets (720p → 4K), auto bitrate, 48 kHz stereo AAC audio (128/192/320 kbps)
* ⏱ 3-2-1 countdown, live file size / free-disk monitor, low-disk protection
* ⌨ Shortcuts: **F9** record · **F10** photo · **F11** fullscreen · **F1** help
* 💾 Remembers your devices and settings; choose your own output folder
* 🫥 Hides itself while recording the screen; webcam/mic hot-plug support

See [CHANGELOG.md](CHANGELOG.md) for everything new in 2.0.

---

## 🧠 Tech Stack

| Component      | Technology                  |
| -------------- | --------------------------- |
| Language       | C++                         |
| Framework      | Qt 6 (Widgets + Multimedia) |
| Video Encoding | FFmpeg / Qt Multimedia      |
| Platform       | Windows                     |

---

## 🖼 UI Preview

| Screen                | Preview            |
| --------------------- | ------------------ |
| Home / Preview Window | ![](preview/1.png) |
| Camera Mode           | ![](preview/cam.png) |
| Screen Mode           | ![](preview/src.png) |
| Picture-in-Picture    | ![](preview/pip.png) |

> 📌 Add screenshots to the `/preview/` folder with correct names to render automatically.

---

## 🛠 Installation

### 🔹 Windows (Recommended)

1. Download `XCamScreen_Setup.exe` from the **Releases** page
2. Run the installer
3. Launch from the Desktop or Start Menu

### 🔹 Manual Build (Developers)

```bash
git clone https://github.com/arshc0der/XCamScreen.git
cd XCamScreen
```

> Requires **Qt 6.8 or newer** (Widgets + Multimedia + **SVG** + FFmpeg backend), a C++17 compiler and **qmake**.
> When deploying, make sure `windeployqt` also ships the `qsvg` image-format and icon-engine plugins (it does by default when `svg` is in `QT`).
> Open `camera.pro` in Qt Creator and build, or run `qmake camera.pro && make`.

---

## 🚧 Known Issues

* ❗ Webcam + Screen recording performance depends on hardware
* 🔄 Currently available only for **Windows**
* 🧪 Linux / macOS support may be added later

Found a bug? Report it here:
👉 [https://github.com/arshc0der/XCamScreen/issues](https://github.com/arshc0der/XCamScreen/issues)

---

## 🤝 Contributing

Contributions are welcome!
To contribute:

1. 🍴 Fork the repository
2. 🛠 Add your improvements or features
3. 🔁 Submit a Pull Request

If you like this project, please ⭐ **star the repo** to support continued development!

---

## 📢 Stay Connected

| Platform    | Link                                                                                             |
| ----------- | ------------------------------------------------------------------------------------------------ |
| GitHub      | [https://github.com/arshc0der](https://github.com/arshc0der)                                     |
| Issues      | [https://github.com/arshc0der/XCamScreen/issues](https://github.com/arshc0der/XCamScreen/issues) |

---

## 📜 License

This project is distributed under the **MIT License**.
© 2025 [Arsh](https://github.com/arshc0der)

---

### ❤️ Made with passion for creators, teachers, streamers, and professionals.

> **XCamScreen — Your screen + webcam in one click. 100% offline. 100% private.**

---

