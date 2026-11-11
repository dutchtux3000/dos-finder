#include "fileui/fileui.h"
#include "app/window.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../src/fileui/picker.c"

static UiState state;
static int opaque_model;
static char logical[FS_PATH_N];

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
        assert(n == (mode == 1 ? 5 : 4));
        assert(slots[0] == PICK_DIR);
        if (mode == 1) {
            assert(slots[1] == PICK_NAME);
        }
        assert(slots[n - 3] == PICK_DRIVE);
        assert(slots[n - 2] == PICK_ACTION);
        assert(slots[n - 1] == PICK_CANCEL);
    }
    puts("Picker location: opaque folder state, archive paths, missing location, desktop focus, and picker focus order passed");
    return 0;
}
