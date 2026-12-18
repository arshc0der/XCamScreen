# XCamScreen 4.0 - Quick Guide

## Layout
Centre = live preview. Panels around it (all can be dragged, floated or hidden: **View -> Panels**, **View -> Reset Layout**):

| Panel | What it does |
|---|---|
| Scenes | Saved setups (source + quality + PiP). Click to switch, double-click to rename, right-click to update/delete. **Ctrl+1..9** switch scenes. |
| Sources | Source type (Camera / Screen / Cam + Screen / Window / Audio only), camera, display, window, microphone. |
| Audio Mixer | Mic level meter, volume, mute, record-audio toggle. |
| Controls | Start / Pause / Stop, Photo or Screenshot, Settings, System Check, Recordings folder. |
| Video / Output | Resolution, frame rate, bitrate, export format summary, hardware encoding, live preview. |
| Camera Overlay (PiP) | Camera bubble position, size, shape, floating bubble. |
| Camera Controls | Zoom, exposure, white balance, focus (depends on your camera). |
| Tracking / Guides | Face tracking (experimental), rule of thirds, centre cross, safe areas. Preview only. |
| Background | Replace your background (blur / color / preset / image). Enable "video effects" first. |
| Video Filters | Mirror, brightness, contrast, saturation, looks. |
| Stats | Preview FPS, CPU, memory, recording time, size, bitrate, free disk. |

## Settings (Ctrl+,)
General - Appearance - Behavior - Output / Export - Hotkeys.

## Useful shortcuts
F9 start/stop - F8 pause/resume - F7 marker - F10 photo/screenshot - F11 fullscreen - F5 refresh windows -
Ctrl+Shift+S system check - Ctrl+Shift+R recording manager - Ctrl+, settings.
(F9 / F8 / F10 can be changed in Settings -> Hotkeys.)

## Tips
- Run **Tools -> System Check** once: it benchmarks your PC and recommends resolution and FPS.
- **Export All Settings** (File menu) copies your whole setup to another PC.
- Face tracking is experimental. For real face detection build with OpenCV (see `camera.pro`).

## Background replacement - how to get a clean result
1. Select the **Camera** source, open **Background**, tick **Enable video effects (camera)**.
2. Choose what to replace the background with (blur, color, preset or your own image).
3. **Learned background** (default): press *Capture empty background*, step out of the frame for 3 seconds, step back in. Keep the camera still and the lighting steady.
4. **Green / blue screen**: pick the matching option and adjust *Sensitivity* until the screen disappears; raise *Edge softness* for smoother edges.
5. Use **Release** build and *Medium* quality for the best speed.

## Troubleshooting
**Colored stripes / broken blocks in screen recordings**
1. Settings -> Capture -> engine = *Compatibility (recommended)*.
2. Video / Output -> make sure *Hardware encoding* is OFF (restart when asked).
3. Do not record the XCamScreen window itself (turn on "hide this window while recording").

**NVIDIA Broadcast / OBS Virtual Camera is not in the camera list**
They are DirectShow cameras. Install FFmpeg (`winget install Gyan.FFmpeg`), start XCamScreen again (or set the path in Settings -> Capture). They appear as "NVIDIA Broadcast (DirectShow)". Start NVIDIA Broadcast (or the OBS virtual camera) first.

**Click effect**
Recording menu -> *Click Effect* (red ripple where you click) and *Highlight Cursor*. Color and size: Settings -> Capture.

## Setup: the `thirdparty` folder (one time)
1. Download FFmpeg (https://www.gyan.dev/ffmpeg/builds/ -> *release essentials*) and copy **ffmpeg.exe** into `thirdparty/ffmpeg/`.
2. Optional: `thirdparty/whisper/` (whisper-cli.exe + ggml-base.bin) for offline transcripts, `thirdparty/rnnoise/` (.rnnn) for AI noise reduction.
3. Start XCamScreen -> **Studio Hub** (Ctrl+Shift+H) -> the *Tools* panel at the bottom shows what was found.
Details: `thirdparty/README.md`.
