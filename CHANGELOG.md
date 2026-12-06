# Changelog

## 3.0.0

### OBS-style interface
- **New dockable layout**: central preview with **Scenes**, **Sources**, **Audio Mixer**, **Controls**, **Video / Output** and **Camera Overlay (PiP)** panels. Drag, float, hide and re-arrange them (View -> Panels); the layout is remembered (View -> Reset Layout to undo).
- **Dark (pure black) and Light (white) themes** - switch from View -> Theme or Settings; the choice is remembered.
- **All PNG icons replaced with SVG** (crisp at any scale, separate dark and light sets). Only the app logo / `.ico` remain raster.
- **Scenes**: save the current source + quality + PiP setup as a scene and switch with one click. Double-click to rename, right-click to update or delete.
- **Audio Mixer** with a real level meter (post-fader), volume slider and mute button.

### New sources
- **Window capture** - record a single application window (F5 refreshes the list).
- **Audio only** - record the microphone to M4A / MP3 / FLAC / WAV / OGG (whatever your system can encode).
- **Multi-display**: every display is listed with its resolution and refresh rate.

### Export
- **Settings -> Output / Export**: container (MP4, MKV, MOV, WebM, AVI, WMV ...), video codec (H.264, H.265, VP9, AV1 ...), audio codec, encoding mode (average / constant bitrate / constant quality), quality, sample rate and channels.
- Only formats **this computer can actually encode** are offered (probed from Qt at run time). If a saved format is unavailable the recorder falls back to MP4 / H.264 automatically.
- Custom file-name prefix; extra frame rates (15-144 fps) and a 1440p preset.

### System check
- **Tools -> System Check** (Ctrl+Shift+S): CPU, RAM, GPU, displays (refresh rate), cameras (formats and max FPS), microphones and encodable formats.
- **Capture benchmark** measures the real frame rate delivered by the selected display, then **recommends** resolution and FPS with one-click apply.
- Frame rates your display / camera cannot deliver are **greyed out** automatically.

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
