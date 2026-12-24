#ifndef FINDER_UI_FONT_BACKEND_H
#define FINDER_UI_FONT_BACKEND_H

#include <mgrx.h>

/* Light PC8x14 (pc8x14t). build/gen/pc8x14t.c stores the glyph table
 * past chrinfo[0], the same way MGRX defines GrFont_PC8x14.
 * The editor and the license window draw with this face.
 */
extern GrFont GrFont_PC8x14t;

#endif
