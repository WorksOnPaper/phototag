/* The module in one piece, so that a test sees its insides and can put its own
 * functions in the place of the mock's. cr2pic, tagnet and xmp need nothing
 * from the camera, and are compiled by themselves. */
#include "all.h"
#include "taglog.c"
#include "tagalias.c"
#include "tagbox.c"
#include "tagmodel.c"
#include "tagphoto.c"
#include "tagscan.c"
#include "phototag.c"

/* the camera */
struct card card = { 5000 };
int lv = 0;
int ml_shutdown_requested = 0;
int half = 0; /* the shutter button is half pressed */
int menu_shown = 0;
int kept_awake = 0;
int ml_started = 1;
const char *camera_model = "PC";
