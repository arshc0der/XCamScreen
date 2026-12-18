# thirdparty - drop-in tools (detected automatically)

XCamScreen Studio looks for these folders next to the program **and in its parent folders**
(so it works directly from Qt Creator's build folder). No settings are needed.

| Folder | What to put there | Needed for |
|---|---|---|
| `thirdparty/ffmpeg/` | `ffmpeg.exe` (any layout, e.g. the `bin` folder of the zip is fine) | Video Editor, Smart Zoom render, Transcript, Docs screenshots, Audio muxing, NVIDIA Broadcast / OBS Virtual Camera |
| `thirdparty/whisper/` | `whisper-cli.exe` **and** a model such as `ggml-base.bin` | Offline transcripts (AI Transcript and Subtitles) |
| `thirdparty/rnnoise/` | a `.rnnn` model (optional) | AI noise reduction when muxing audio tracks |
| `thirdparty/opencv/` | `haarcascade_frontalface_default.xml` (optional) | Face tracking, only if you built with OpenCV |

## Where to download
* **FFmpeg**: https://www.gyan.dev/ffmpeg/builds/  -> "release essentials" zip -> copy `ffmpeg.exe`
* **Whisper**: https://github.com/ggml-org/whisper.cpp/releases (Windows zip, `whisper-cli.exe`) and a model from
  https://huggingface.co/ggerganov/whisper.cpp  (`ggml-base.bin` is a good start; `ggml-small.bin` is more accurate)
* **RNNoise model**: https://github.com/GregorR/rnnoise-models

## Shipping the app
Run `deploy.bat` (in the project folder) after building. It copies `thirdparty` next to your `.exe`
and runs `windeployqt`, so the installed app finds the tools too.

Open **Studio Hub** (Ctrl+Shift+H) to see which tools were found.
