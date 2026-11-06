#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../src/ui/ui_picker.c"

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

    memset(&state, 0, sizeof(state));
    memset(&picker, 0, sizeof(picker));
    state.active_win = -1;
    seed_dir(&picker);
    assert(strcmp(picker.dir, "C:/") == 0);
    state.active_win = 0;
    state.windows[0].kind = UI_WK_FOLDER;
    state.windows[0].model = &opaque_model;
    seed_dir(&picker);
    assert(strcmp(picker.dir, "C:/") == 0);
    state.windows[0].location = location;
    strcpy(logical, "D:/ARCHIVE.ZIP/Long folder name");
    seed_dir(&picker);
    assert(strcmp(picker.dir, logical) == 0);
    logical[0] = '\0';
    seed_dir(&picker);
    assert(strcmp(picker.dir, "C:/") == 0);
    strcpy(logical, "D:/BACKGROUND");
    state.active_win = -1;
    seed_dir(&picker);
    assert(strcmp(picker.dir, "C:/") == 0);
    puts("Picker location: opaque folder state, archive paths, missing location, and desktop focus passed");
    return 0;
}
