# Changelog

## 4.2.0  (fixes from user feedback)

### Fixed: screen recording artifacts / "hardware acceleration does nothing"
- **The hardware-encoding switch now really works.** Qt only disables GPU encoders when the environment variable is set to a non-empty value, but on Windows an empty variable is deleted - so unchecking the option never took effect. It now uses a valid value, and changing it offers an immediate **restart**.
- **Software encoding is now the default** (GPU encoding is opt-in) because some GPU / driver combinations (reported on RTX 50 series) produce corrupted frames.
- **New "Compatibility" screen capture engine** (default; Settings -> Capture). It grabs the screen in software instead of Qt's DXGI path, avoiding the glitches that appeared whenever the mouse moved. The old engine is still available as "Native Qt capture".

### New: click effect + cursor options (recorded into the video)
- **Red ripple wherever you click** (left / right / middle button), with a short solid dot at the moment of the click. Color presets (red, orange, yellow, green, blue, pink) or any custom color, 4 sizes.
- Optional **yellow halo** around the cursor and a **cursor on/off** switch.
- Quick toggles in the Recording menu.
- Needs the Compatibility engine (Windows).

### New: NVIDIA Broadcast / OBS Virtual Camera / other DirectShow cameras
- These cameras are DirectShow-only, so Qt's camera list cannot see them. XCamScreen now lists them too (marked "(DirectShow)") and records them, including background and filter effects.
- Needs `ffmpeg.exe` (next to the app, on PATH, or set in Settings -> Capture). Install: `winget install Gyan.FFmpeg`.

## 4.1.0

### Background replacement + video filters (Camera source)
- **Background panel** (right side): replace your background with
  - **Blur** (adjustable strength)
  - a **solid color**
  - **10 built-in preset backgrounds** (Studio dark, Ocean, Sunset, Forest, Soft office, Starry night, Clean white, Tech grid, Warm studio, Slate)
  - **your own image**
- **Person detection**: *Learned background* (capture the empty room once, no screen needed - keep the camera still), **green screen** or **blue screen**. Sensitivity and edge-softness sliders; processing quality Low / Medium / High.
- **Video Filters panel**: mirror, brightness, contrast, saturation and looks (black and white, sepia, warm, cool).
- Effects are applied **before recording**: what you see in the preview is what is saved in the file. Photos taken while effects are on include them.
- Settings are remembered between launches.

Notes: needs Qt 6.8+ (`QVideoFrameInput`). Use a **Release** build for smooth effects. Camera Controls (zoom/exposure/focus) and the PiP bubble do not use the effects pipeline.

## 4.0.0

### More control for the user
- **Editable hotkeys**: set your own keys for Start/Stop, Pause/Resume and Photo/Screenshot (Settings -> Hotkeys). Duplicate keys are rejected.
- **Settings -> Behavior**:
  - closing the window keeps XCamScreen running in the system tray
  - start with Windows (launches minimised to the tray)
  - beep when recording starts / stops
  - open the folder when a recording is finished
  - save files into a sub-folder per day
  - **file name pattern** with tokens `{prefix} {mode} {date} {time} {res} {fps}` (existing files are never overwritten)
  - screenshot format (PNG or JPG)
  - choose the free-disk threshold at which recording stops safely
- **Settings -> Appearance**: accent color presets and **interface text size**.
- **Markers** (F7): drop a timestamped marker while recording; saved next to the video as `<file>.markers.txt`.
- **Screenshot in 3 seconds** (Recording menu).
- **Scene hotkeys**: Ctrl+1 ... Ctrl+9 switch scenes (View -> Switch Scene).
- Recording Manager now also lists files inside the per-day sub-folders.

## 3.1.0

### New panels (right side, tabbed; View -> Panels)
- **Tracking / Guides**: experimental **face tracking** with live boxes on the preview, plus rule-of-thirds, center-cross and safe-area guides. Preview only - nothing is burned into recordings.
- **Camera Controls**: zoom, exposure, white balance, focus mode and manual focus distance. Controls your camera/driver does not support are greyed out.
- **Stats**: preview FPS, CPU, memory, recording time, file size, live bitrate, free disk, output format.

### New tools
- **Recording Manager** (Ctrl+Shift+R): browse all recordings, photos and screenshots; open, show in folder, delete (recycle bin).
- **Auto-stop timer** (Recording menu): stop automatically after 5 min - 2 h.
- **Export / Import all settings** to an `.ini` file (File menu) to copy a setup to another PC.

### Face tracking engines
- **Built-in** (default): skin-tone blob tracker, no extra libraries. Can be fooled by hands or skin-coloured walls.
- **OpenCV** (optional): real Haar-cascade detector. Build with `qmake OPENCV_DIR=... OPENCV_LIBS=...` and put `haarcascade_frontalface_default.xml` next to the .exe.

## 3.0.1

- **Fixed build error**: `QVBoxLayout::setStretch(QString)` (layout stretch is now written the way `uic` expects).
- **Black window frame**: the title bar and border are black in dark mode and white in light mode (Windows 10/11); also applied to Settings and System Check windows.
- **Settings -> Appearance**: dark / light theme, custom accent color, custom window background color, preview background color and a background image. "Reset appearance" restores the defaults.
- **Pause / Resume** recording (F8 or the Pause button); the timer excludes paused time.
- **Screenshots**: Take Photo (F10) now takes a screenshot of the selected display in Screen, Cam + Screen and Window modes.
- Layout fixes: thin header, large preview, balanced bottom panels.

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
