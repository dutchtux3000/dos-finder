#include "fileui/fileui.h"
#include "app/window.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#undef GrScreenX
#undef GrScreenY
#define GrScreenX() 640
#define GrScreenY() 480
#include "../src/fileui/picker.c"

static UiState state;
static int opaque_model;
static char logical[FS_PATH_N];
static UiDamage requested[8];
static int requested_n;

void ui_invalidate(int x, int y, int w, int h)
{
    assert(requested_n < 8);
    requested[requested_n].x = x; requested[requested_n].y = y;
    requested[requested_n].w = w; requested[requested_n++].h = h;
}
int ui_text_width(const char *s) { return (int)strlen(s) * 8; }


UiState *ui_get(void) { return &state; }

static const char *
location(UiWindow *w)
{
    assert(w->model == &opaque_model);
    return logical[0] != '\0' ? logical : NULL;
}

int
main(void)
{
    UiFilePicker picker;
    FolderModel listed;
    PickGeom geom;
    int slots[8], mode, n;

    memset(&state, 0, sizeof(state));
    memset(&picker, 0, sizeof(picker));
    state.active_win = -1;
    seed_dir(&picker);
    assert(strcmp(picker.dir, "C:/") == 0);
    state.active_win = 0;
    state.windows[0].kind = UI_WK_FOLDER;
    state.windows[0].in_use = 1;
    state.windows[0].model = &opaque_model;
    seed_dir(&picker);
    assert(strcmp(picker.dir, "C:/") == 0);
    state.windows[0].location = location;
    strcpy(logical, "D:/ARCHIVE.ZIP/Long folder name");
    seed_dir(&picker);
    assert(strcmp(picker.dir, logical) == 0);
    state.windows[0].kind = 12345;
    seed_dir(&picker);
    assert(strcmp(picker.dir, logical) == 0);
    logical[0] = '\0';
    seed_dir(&picker);
    assert(strcmp(picker.dir, "C:/") == 0);
    strcpy(logical, "D:/BACKGROUND");
    state.active_win = -1;
    seed_dir(&picker);
    assert(strcmp(picker.dir, "C:/") == 0);
    for (mode = 0; mode <= 2; mode++) {
        picker.save_mode = mode;
        n = pick_chain(&picker, slots);
        assert(n == (mode == 1 ? 6 : 5));
        assert(slots[0] == PICK_DIR);
        if (mode == 1) {
            assert(slots[1] == PICK_NAME);
        }
        assert(slots[n - 4] == PICK_DRIVE);
        assert(slots[n - 3] == PICK_DESKTOP);
        assert(slots[n - 2] == PICK_ACTION);
        assert(slots[n - 1] == PICK_CANCEL);
        g_picker.save_mode = mode;
        pick_geom(&g_picker, &geom);
        assert(desk_btn_y(&geom) == drive_btn_y(&geom) + UI_BTN_H + PICK_BTN_GAP);
        assert(desk_btn_y(&geom) + UI_BTN_H
               < geom.y + geom.h - 16 - 2 * UI_BTN_H - 8);
    }
    memset(&listed, 0, sizeof(listed));
    listed.listing.n = 1;
    g_pick_model = &listed;
    for (mode = 0; mode <= 2; mode++) {
        picker.save_mode = mode;
        n = pick_chain(&picker, slots);
        assert(n == (mode == 1 ? 7 : 6));
        assert(slots[0] == PICK_DIR);
        assert(slots[1] == PICK_LIST);
        assert(slots[n - 4] == PICK_DRIVE);
        assert(slots[n - 3] == PICK_DESKTOP);
    }
    g_pick_model = NULL;
    /* Local updates and closing must restore an ancestor list that hangs
     * beyond the picker, without invalidating the underlying screen. */
    g_picker.save_mode = 1;
    g_pop_open = 1; g_pop_n = POP_MAX;
    requested_n = 0;
    pop_close();
    assert(!g_pop_open && requested_n == 2);
    assert(requested[0].w == UI_PICKER_W + UI_SHADOW);
    assert(requested[0].h == UI_PICKER_H + 40 + UI_SHADOW);
    assert(requested[1].h == POP_MAX * POP_ROW_H + 2 + UI_SHADOW);
    puts("Picker location: opaque folder state, archive paths, missing location, desktop focus, and picker focus order passed");
    return 0;
}
