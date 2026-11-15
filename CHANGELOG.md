# Changelog

## 2.0.0

### Video & audio quality
- **Best camera format is now selected automatically** (resolution + frame rate). Previously Qt used the driver default, often 640×480, and the recorder just upscaled it.
- **"Match source (native)" resolution** - no rescaling, ideal for screen recording.
- **Auto bitrate** - computed from resolution × fps (default). Added 35 Mbps for 4K.
- Average-bitrate H.264 encoding mode.
- **Audio: 48 kHz stereo AAC** at a selectable 128 / 192 / 320 kbps (File → Recording → Audio Quality).
- **Mic volume slider** in the status bar. Default is 80 %; it was hard-coded to 55 %.
- Camera auto-focus enabled where the device supports it.
- Photos saved at very-high JPEG quality.
- **Hardware encoding checkbox now works.** It used to be forced off in `main.cpp`. If the GPU encoder fails, the app switches it off for the next launch automatically.

### New features
- **Quality presets**: Lightweight, Balanced, High, Ultra (4K), Native.
- **3-2-1 countdown** (off / 3 / 5 / 10 s) with animated overlay.
- **Settings are remembered** (devices, quality, PiP, window position, output folder).
- **Choose output folder** + "Open recordings folder".
- **Menu bar**: File / Recording / View / Help, with keyboard shortcuts (F9 record, F10 photo, F11 fullscreen, F1 help).
- **Hides itself while recording the screen** so the app is not in your video (toggle in Recording menu).
- **Webcam / microphone hot-plug** detection.
- **Live recording stats**: elapsed time (h:mm:ss), file size, free disk space.
- **Low-disk protection**: warns at 500 MB, auto-stops at 100 MB, refuses to start under 300 MB.
- System default camera / mic are pre-selected.
- Floating camera bubble: frameless + always-on-top, **drag to move, scroll to resize, double-click for circle/square**, and it opens on the screen being recorded.
- Tray icon uses the app logo and shows a red dot while recording.

### Animations & polish
- Fade-in on launch, dip-from-black mode switch, camera-shutter flash, animated countdown ring, blinking REC indicator.
- Non-blocking toast notifications replace modal pop-ups. Click a "Saved" toast to reveal the file in Explorer.
- Consistent dark theme for menus, tooltips and status bar.

### Reliability fixes
- **Recorder errors are now handled** (previously ignored, the UI could get stuck in "Recording...").
- **Closing the app mid-recording no longer risks a corrupt MP4** - it waits for the file to be finalised.
- Quit from tray now stops and saves the recording first.
- Recording timer uses a real clock (no drift).
- Recordings are actually saved in the intended folder (`Movies/XCamScreen`); the old code created a `Captures` folder but never used it.
- Switching modes no longer permanently loses the "show PiP" setting.
- Embedded PiP is *preview only*; starting a recording now switches to the Floating bubble automatically so the camera really is in the video.
- Removed deprecated Qt5 mouse API in the floating window.
- Removed the duplicate "Do you want to exit?" prompt.
