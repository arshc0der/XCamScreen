// ======================= register_modules.cpp =======================
// Registers every Studio module that is part of the build.
// A module is part of the build when its .pri file is included in camera.pro
// (the .pri defines XCAM_MODULE_<NAME>). To remove a module, comment out its include().
#include "core/studio_core.h"

#ifdef XCAM_MODULE_PRESENT
#  include "present/present_module.h"
#endif
#ifdef XCAM_MODULE_WHITEBOARD
#  include "whiteboard/whiteboard_module.h"
#endif
#ifdef XCAM_MODULE_CURSOR
#  include "cursor/cursor_module.h"
#endif
#ifdef XCAM_MODULE_WEBCAM
#  include "webcam/webcam_module.h"
#endif
#ifdef XCAM_MODULE_ZOOM
#  include "zoom/zoom_module.h"
#endif
#ifdef XCAM_MODULE_AUDIO
#  include "audio/audio_module.h"
#endif
#ifdef XCAM_MODULE_TRANSCRIPT
#  include "transcript/transcript_module.h"
#endif
#ifdef XCAM_MODULE_TELEPROMPTER
#  include "teleprompter/teleprompter_module.h"
#endif
#ifdef XCAM_MODULE_DOCGEN
#  include "docgen/docgen_module.h"
#endif
#ifdef XCAM_MODULE_EDITOR
#  include "editor/editor_module.h"
#endif

void registerStudioModules()
{
    ModuleRegistry &r = ModuleRegistry::instance();
#ifdef XCAM_MODULE_PRESENT
    r.add(new PresentModule);          // 1  PPT / presentation
#endif
#ifdef XCAM_MODULE_WHITEBOARD
    r.add(new WhiteboardModule);       // 2  instant whiteboard
#endif
#ifdef XCAM_MODULE_CURSOR
    r.add(new CursorModule);           // 3  animated cursor studio
#endif
#ifdef XCAM_MODULE_WEBCAM
    r.add(new WebcamModule);           // 4  smart webcam studio
#endif
#ifdef XCAM_MODULE_ZOOM
    r.add(new ZoomModule);             // 5  smart zoom
#endif
#ifdef XCAM_MODULE_AUDIO
    r.add(new AudioModule);            // 6  advanced audio studio
#endif
#ifdef XCAM_MODULE_TRANSCRIPT
    r.add(new TranscriptModule);       // 7  transcript + subtitles
#endif
#ifdef XCAM_MODULE_TELEPROMPTER
    r.add(new TeleprompterModule);     // 8  teleprompter
#endif
#ifdef XCAM_MODULE_DOCGEN
    r.add(new DocgenModule);           // 9  video-to-documentation
#endif
#ifdef XCAM_MODULE_EDITOR
    r.add(new EditorModule);           // 10 video editor
#endif
}
