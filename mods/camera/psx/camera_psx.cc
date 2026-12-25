#include "camera.h"
#include "events.h"

extern "C" int camera_wanted() { return 1; }
extern "C" void evil_camera_event(const EvilEvent *e) { if (e->what == EVIL_STAGE_START) camera_forget(); }
