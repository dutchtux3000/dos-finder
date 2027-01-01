#include "fileui/fileui.h"
#include "shell/window.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#undef UI_SCREEN_W
#undef UI_SCREEN_H
#define UI_SCREEN_W 640
#define UI_SCREEN_H 480
#include "../src/fileui/picker.c"

static UiState state;
static int opaque_model;
static char logical[FS_PATH_N];
static UiDamage requested[8];
static int requested_n;

void
ui_invalidate(int x, int y, int w, int h)
{
    assert(requested_n < 8);
    requested[requested_n].x = x;
    requested[requested_n].y = y;
    requested[requested_n].w = w;
    requested[requested_n++].h = h;
}
int
ui_text_width(const char *s)
{
    return (int)strlen(s) * 8;
}
int
ui_in_rect(int x, int y, int bx, int by, int w, int h)
{
    return x >= bx && x < bx + w && y >= by && y < by + h;
}

UiState *
ui_get(void)
{
    return &state;
}

static const char *
location(UiWindow *w)
{
    assert(w->model == &opaque_model);
    return logical[0] != '\0' ? logical : NULL;
}

static int g_seed_folder = 1;

int
fs_is_dir(const char *path)
{
    (void)path;
    return g_seed_folder;
}

int
fs_zip_is_file(const char *path)
{
    int n;

    if (path == NULL) {
        return 0;
    }
    n = (int)strlen(path);
    return n >= 4 && strcmp(path + n - 4, ".ZIP") == 0;
}

int
fs_zip_is_inside(const char *path)
{
    if (path == NULL) {
        return 0;
    }
    return strstr(path, ".ZIP/") != NULL;
}

int
fs_zip_stat(const char *path, int *is_dir, unsigned long *size, unsigned long *mtime)
{
    const char *base;

    (void)size;
    (void)mtime;
    if (is_dir != NULL) {
        base = path;
        if (path != NULL) {
            while (*path != '\0') {
                if (*path == '/' || *path == '\\') {
                    base = path + 1;
                }
                path++;
            }
        }
        *is_dir = base != NULL && base[0] != '\0' && strchr(base, '.') == NULL;
    }
    return 0;
}

void
ui_field_clear_history(UiTextField *field)
{
    (void)field;
}

static int
show_all(void)
{
    return 1;
}

int
main(void)
{
    UiFilePicker picker;
    FolderModel listed;
    FolderRecord rows[3] = {{0}};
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
    state.active_win = 0;
    g_seed_folder = 0;
    strcpy(logical, "D:/SOUNDS/CLIP.WAV");
    seed_dir(&picker);
    assert(strcmp(picker.dir, "D:/SOUNDS") == 0);
    strcpy(logical, "C:/CLIP.WAV");
    seed_dir(&picker);
    assert(strcmp(picker.dir, "C:/") == 0);
    strcpy(logical, "D:/ARCHIVE.ZIP");
    seed_dir(&picker);
    assert(strcmp(picker.dir, "D:/ARCHIVE.ZIP") == 0);
    strcpy(logical, "D:/ARCHIVE.ZIP/Long folder name");
    seed_dir(&picker);
    assert(strcmp(picker.dir, "D:/ARCHIVE.ZIP/Long folder name") == 0);
    strcpy(logical, "D:/ARCHIVE.ZIP/CLIP.WAV");
    seed_dir(&picker);
    assert(strcmp(picker.dir, "D:/ARCHIVE.ZIP") == 0);
    strcpy(g_pick_seed, "C:/DESKTOP/NOTE.TXT");
    seed_dir(&picker);
    assert(strcmp(picker.dir, "C:/DESKTOP") == 0);
    assert(g_pick_seed[0] == '\0');
    g_seed_folder = 1;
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
        assert(desk_btn_y(&geom) + UI_BTN_H < geom.y + geom.h - 16 - 2 * UI_BTN_H - 8);
    }
    memset(&listed, 0, sizeof(listed));
    listed.listing.ents = rows;
    listed.listing.n = 3;
    rows[0].attr = FS_ATTR_HIDDEN | FS_ATTR_DIR;
    rows[1].attr = FS_ATTR_HIDDEN;
    rows[2].label = "KEEP.TXT";
    g_pick_model = &listed;
    index_picker_rows();
    assert(list_count() == 1 && pick_record(0) == &rows[2]);
    g_picker.list_sel = 0;
    g_picker.save_mode = 0;
    assert(sel_kind() == 0);
    g_picker.save_mode = 1;
    save_name_from_list(&g_picker);
    assert(strcmp(g_picker.filename, "KEEP.TXT") == 0);
    fileui_picker_hidden_handler(show_all);
    index_picker_rows();
    assert(list_count() == 3 && pick_record(0) == &rows[0]
           && pick_record(1) == &rows[1]);
    assert(sel_kind() == 1);
    fileui_picker_hidden_handler(NULL);
    listed.listing.n = 2;
    index_picker_rows();
    assert(list_count() == 0 && sel_kind() == -1);
    listed.listing.n = 3;
    index_picker_rows();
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
    state.modal.open = 1;
    g_picker.save_mode = 1;
    pick_geom(&g_picker, &geom);
    assert(fileui_picker_ibeam(geom.fx + 1, geom.fy + 1));
    /* Local updates and closing must restore an ancestor list that hangs
     * beyond the picker, without invalidating the underlying screen. */
    g_picker.save_mode = 1;
    g_pop_open = 1;
    g_pop_n = POP_MAX;
    assert(!fileui_picker_ibeam(geom.fx + 1, geom.fy + 1));
    requested_n = 0;
    pop_close();
    assert(!g_pop_open && requested_n == 2);
    assert(requested[0].w == UI_PICKER_W + UI_SHADOW);
    assert(requested[0].h == UI_PICKER_H + 40 + UI_SHADOW);
    assert(requested[1].h == POP_MAX * POP_ROW_H + 2 + UI_SHADOW);
    puts(
        "Picker location: opaque folder state, archive paths, file parents, missing location, desktop focus, and picker focus order passed");
    return 0;
}
