#ifndef FINDER_UI_INPUT_BACKEND_H
#define FINDER_UI_INPUT_BACKEND_H

#include <mgrx.h>
#include "ui/input.h"

/* MGRX uses the same key IDs and modifier bits as Finder's DOS key format.
 * Preserve all modifier bits for the keyboard repeat detector. */
static inline UiInputEvent
ui_input_from_event(const GrEvent *event)
{
    UiInputEvent input = {0};

    input.time = event->time;
    input.modifiers = event->kbstat;
    switch (event->type) {
    case GREV_KEY:
        input.type = UI_INPUT_KEY;
        input.key = event->p1;
        input.key_bytes = event->p2 == GRKEY_KEYCODE ? 0 : (int)event->p2;
        break;
    case GREV_MOUSE:
    case GREV_MMOVE:
        input.type = event->type == GREV_MOUSE ? UI_INPUT_BUTTON : UI_INPUT_MOTION;
        input.button = (int)event->p1;
        input.x = (int)event->p2;
        input.y = (int)event->p3;
        break;
    }
    return input;
}

#endif
