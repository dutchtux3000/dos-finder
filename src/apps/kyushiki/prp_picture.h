#ifndef PRP_PICTURE_H
#define PRP_PICTURE_H

#include <stdint.h>

/* Local picture lifetime is independent of the wire snapshot in PrpPage. */
typedef struct {
    enum { PRP_PIC_NONE, PRP_PIC_RAM, PRP_PIC_DISK } storage;
    enum { PRP_PIC_IDLE, PRP_PIC_SAVING, PRP_PIC_RESTORING, PRP_PIC_RENDERING } work;
    uint32_t revision, changes, rendering_change;
    int needs_render;
} PrpPicture;

static inline void
prp_picture_invalidate(PrpPicture *picture)
{
    picture->changes++;
    picture->needs_render = 1;
}

static inline void
prp_picture_begin(PrpPicture *picture)
{
    picture->rendering_change = picture->changes;
    picture->work = PRP_PIC_RENDERING;
}

/* A patch changes the saved bytes but cannot repair a missing base frame. */
static inline void
prp_picture_publish(PrpPicture *picture)
{
    picture->storage = PRP_PIC_RAM;
    picture->revision++;
    if (picture->work == PRP_PIC_RENDERING) {
        picture->needs_render = picture->rendering_change != picture->changes;
        picture->work = PRP_PIC_IDLE;
    }
}

#endif
