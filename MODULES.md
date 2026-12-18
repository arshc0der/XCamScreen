# XCamScreen Studio - module guide

| # | Module | Folder | Needs |
|---|---|---|---|
| 1 | Presentation Studio | modules/present | PowerPoint for .pptx, Qt PDF for .pdf |
| 2 | Instant Whiteboard | modules/whiteboard | - |
| 3 | Animated Cursor Studio | modules/cursor | Compatibility capture engine |
| 4 | Smart Webcam Studio | modules/webcam | Cam + Screen source, Compatibility capture |
| 5 | Smart Zoom | modules/zoom | FFmpeg (editor render only) |
| 6 | Advanced Audio Studio | modules/audio | Windows (system audio), FFmpeg for muxing |
| 7 | AI Transcript and Subtitles | modules/transcript | FFmpeg + whisper.cpp (optional download) |
| 8 | Teleprompter | modules/teleprompter | Windows 10 2004+ to hide it from recordings |
| 9 | Video to Documentation | modules/docgen | FFmpeg, PowerPoint for .pptx |
| 10 | Video Editor Studio | modules/editor | FFmpeg |

FFmpeg: `winget install Gyan.FFmpeg`.

## How a module works
* `modules/core` defines `IStudioModule` (id, title, animated icon, window) and `StudioHost` (services the app offers).
* A module is just a folder with a `.pri`; `camera.pro` includes it. The `.pri` defines `XCAM_MODULE_<NAME>`,
  and `modules/register_modules.cpp` registers every module that is defined.
* **Remove / disable a module:** comment out its `include(modules/<name>/<name>.pri)` line in `camera.pro`. Nothing else changes.
* Recording-time modules (cursor, zoom, webcam) plug into the capture engine as small "frame stages"
  (`IFrameStage` in `screen_grab.h`) with fixed order: cursor 10, zoom 100, webcam 200.
* Animated icons: `res/anim/<id>.svg` (layers `l0, l1, ...`) and each module's `animation()` list.
