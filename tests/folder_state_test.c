#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "shell/folder_prefs.h"
#include "shell/folder_state.h"
#include "shell/prefs.h"
#include "platform/plat.h"
#include <errno.h>

static unsigned long fail_item_bytes;
void *__real_plat_block_alloc(unsigned long bytes);
void *__wrap_plat_block_alloc(unsigned long bytes);

void *
__wrap_plat_block_alloc(unsigned long bytes)
{
    if (fail_item_bytes != 0 && bytes == fail_item_bytes) {
        return NULL;
    }
    return __real_plat_block_alloc(bytes);
}

static void
expect(int condition, const char *message)
{
    if (!condition) {
        fprintf(stderr, "FAIL: %s\n", message);
        exit(1);
    }
}

static void
put_ent(FolderItem *e, const char *name, unsigned long size, unsigned long mtime,
        int is_dir)
{
    free((void *)e->file->label);
    memset(e->file, 0, sizeof(*e->file));
    e->file->label = strdup(name);
    assert(e->file->label != NULL);
    e->file->size = size;
    e->file->mtime = mtime;
    if (is_dir) {
        e->file->attr = FS_ATTR_DIR;
    }
}

static void
clear_fixture(FolderView *v)
{
    int i;

    for (i = 0; i < v->data->listing.n; i++) {
        free((void *)v->data->listing.ents[i].label);
        v->data->listing.ents[i].label = NULL;
    }
    folder_state_clear(v);
}

static int
order_is(const FolderView *m, const char *a, const char *b, const char *c,
         const char *d)
{
    const char *want[4];
    int i;
    want[0] = a;
    want[1] = b;
    want[2] = c;
    want[3] = d;
    if (m->n != 4) {
        return 0;
    }
    for (i = 0; i < 4; i++) {
        if (strcmp(m->ents[i].file->label, want[i]) != 0) {
            return 0;
        }
    }
    return 1;
}

static int
sel_mask(const FolderView *m)
{
    int i, mask;

    mask = 0;
    for (i = 0; i < m->n && i < 16; i++) {
        if (m->ents[i].selected) {
            mask |= 1 << i;
        }
    }
    return mask;
}

static void
test_click_sel(void)
{
    static FolderView m;
    static FolderModel data;
    static FolderRecord entries[4];

    memset(&data, 0, sizeof(data));
    data.listing.ents = entries;
    data.listing.capacity = 4;
    data.listing.n = 4;
    folder_state_init(&m, &data);
    m.n = 4;
    m.primary = -1;
    m.anchor = -1;

    folder_state_click_sel(NULL, 0, 0, 0);
    folder_state_click_sel(&m, -1, 0, 0);
    folder_state_click_sel(&m, 4, 1, 1);
    expect(sel_mask(&m) == 0 && m.anchor == -1 && m.primary == -1,
           "click outside the list changes nothing");

    folder_state_click_sel(&m, 1, 0, 0);
    expect(sel_mask(&m) == 0x2 && m.anchor == 1 && m.primary == 1,
           "click selects one file");

    folder_state_click_sel(&m, 3, 1, 0);
    expect(sel_mask(&m) == 0xe && m.anchor == 1 && m.primary == 3,
           "shift-click selects the range and clears outside it");

    folder_state_click_sel(&m, 1, 0, 1);
    expect(sel_mask(&m) == 0xc && m.anchor == 1 && m.primary == 3,
           "ctrl-click turns one file off and leaves the rest");

    folder_state_click_sel(&m, 3, 0, 1);
    expect(sel_mask(&m) == 0x4 && m.anchor == 3 && m.primary == 2,
           "ctrl-click turns the primary off and moves to the nearest");

    folder_state_click_sel(&m, 0, 0, 1);
    expect(sel_mask(&m) == 0x5 && m.anchor == 0 && m.primary == 0,
           "ctrl-click adds a file");

    folder_state_click_sel(&m, 3, 1, 1);
    expect(sel_mask(&m) == 0xf && m.anchor == 0 && m.primary == 3,
           "ctrl-shift-click adds the range");

    folder_state_click_sel(&m, 2, 0, 0);
    expect(sel_mask(&m) == 0x4 && m.anchor == 2 && m.primary == 2,
           "click again selects only that file");

    folder_state_clear_sel(&m);
    expect(sel_mask(&m) == 0 && m.anchor == -1 && m.primary == -1,
           "clear drops the anchor");

    folder_state_click_sel(&m, 1, 0, 0);
    folder_state_click_sel(&m, 1, 0, 1);
    expect(sel_mask(&m) == 0 && m.anchor == 1 && m.primary == -1,
           "ctrl-click the last file clears the selection");
    folder_state_click_sel(&m, 3, 1, 0);
    expect(sel_mask(&m) == 0xe && m.anchor == 1 && m.primary == 3,
           "shift-click after a toggle ranges from that file");
    clear_fixture(&m);
}

static void
test_sort_folders_first(void)
{
    static FolderView m;
    static FolderModel data;
    static FolderRecord entries[4];

    memset(&data, 0, sizeof(data));
    data.listing.ents = entries;
    data.listing.capacity = 4;
    data.listing.n = 4;
    folder_state_init(&m, &data);
    m.n = 4;
    put_ent(&m.ents[0], "B.TXT", 10, 100, 0);
    put_ent(&m.ents[1], "ZDIR", 50, 300, 1);
    put_ent(&m.ents[2], "A.EXE", 5, 200, 0);
    put_ent(&m.ents[3], "MDIR", 1, 50, 1);

    m.sort = 0;
    m.sort_dir = 0;
    m.anchor = 0;
    m.primary = 0;
    folder_state_sort(&m);
    expect(order_is(&m, "MDIR", "ZDIR", "A.EXE", "B.TXT"),
           "name puts folders before files");
    expect(m.anchor == 3 && m.primary == 3, "sort keeps the anchor on the same file");

    m.sort_dir = 1;
    folder_state_sort(&m);
    expect(order_is(&m, "ZDIR", "MDIR", "B.TXT", "A.EXE"),
           "name descending keeps folders first");

    m.sort = 1;
    m.sort_dir = 0;
    folder_state_sort(&m);
    expect(order_is(&m, "MDIR", "ZDIR", "A.EXE", "B.TXT"),
           "size puts folders before files");

    m.sort_dir = 1;
    folder_state_sort(&m);
    expect(order_is(&m, "ZDIR", "MDIR", "B.TXT", "A.EXE"),
           "size descending keeps folders first");

    m.sort = 2;
    m.sort_dir = 0;
    folder_state_sort(&m);
    expect(order_is(&m, "MDIR", "ZDIR", "B.TXT", "A.EXE"),
           "kind puts folders before files");

    m.sort_dir = 1;
    folder_state_sort(&m);
    expect(order_is(&m, "ZDIR", "MDIR", "A.EXE", "B.TXT"),
           "kind descending keeps folders first");

    m.sort = 3;
    m.sort_dir = 0;
    folder_state_sort(&m);
    expect(order_is(&m, "MDIR", "ZDIR", "B.TXT", "A.EXE"),
           "date puts folders before files");

    m.sort_dir = 1;
    folder_state_sort(&m);
    expect(order_is(&m, "ZDIR", "MDIR", "A.EXE", "B.TXT"),
           "date descending keeps folders first");
    clear_fixture(&m);
}

static void write_fixture(const char *root, const char *name);

static void
test_natural_name(void)
{
    static FolderView m;
    static FolderModel data;
    static FolderRecord entries[4];
    char root[] = "/tmp/finder-folder-nat-XXXXXX";
    char host[4096];
    FolderView *live;
    int i;

    expect(plat_natcasecmp("2", "10") < 0, "2 comes before 10");
    expect(plat_natcasecmp("10", "2") > 0, "10 comes after 2");
    expect(plat_natcasecmp("File10", "file2") > 0, "number order ignores case");
    expect(plat_natcasecmp("file2", "FILE2") == 0, "equal names ignore case");
    expect(plat_natcasecmp("2", "02") < 0, "fewer leading zeros come first");
    expect(plat_natcasecmp("02", "002") < 0, "more leading zeros come later");
    expect(plat_natcasecmp("a2b10", "a10b2") < 0, "the first number decides");
    expect(plat_natcasecmp(NULL, "") == 0, "null matches an empty name");
    expect(plat_natcasecmp("Track 02", "Track 10") < 0,
           "zero-padded tracks stay in order");
    expect(plat_natcasecmp("F0000.TXT", "F0259.TXT") < 0,
           "equal-width numbers stay in order");
    expect(plat_natcasecmp("99999999999999999999", "100000000000000000000") < 0,
           "a longer digit run is the larger number");

    memset(&data, 0, sizeof(data));
    data.listing.ents = entries;
    data.listing.capacity = 4;
    data.listing.n = 4;
    folder_state_init(&m, &data);
    m.n = 4;
    put_ent(&m.ents[0], "FILE10", 8, 1, 0);
    put_ent(&m.ents[1], "DIR10", 8, 1, 1);
    put_ent(&m.ents[2], "FILE2", 8, 1, 0);
    put_ent(&m.ents[3], "DIR2", 8, 1, 1);

    m.view = 0;
    m.sort = 0;
    m.sort_dir = 0;
    folder_state_sort(&m);
    expect(order_is(&m, "DIR2", "DIR10", "FILE2", "FILE10"),
           "icon view orders digits as numbers");

    m.view = 1;
    folder_state_sort(&m);
    expect(order_is(&m, "DIR2", "DIR10", "FILE2", "FILE10"),
           "name sort orders digits as numbers");

    m.sort_dir = 1;
    folder_state_sort(&m);
    expect(order_is(&m, "DIR10", "DIR2", "FILE10", "FILE2"),
           "name descending reverses the number order");

    m.sort = 1;
    m.sort_dir = 0;
    folder_state_sort(&m);
    expect(order_is(&m, "DIR2", "DIR10", "FILE2", "FILE10"),
           "an equal size breaks the tie by number order");
    clear_fixture(&m);

    assert(mkdtemp(root) != NULL);
    snprintf(host, sizeof(host), "%s/C", root);
    assert(mkdir(host, 0700) == 0);
    assert(plat_init_ex(root) == 0);
    snprintf(host, sizeof(host), "%s/C/SYSTOOLS", root);
    assert(rmdir(host) == 0);
    assert(fs_refresh_volumes() > 0);
    snprintf(host, sizeof(host), "%s/C/DIR2", root);
    assert(mkdir(host, 0700) == 0);
    snprintf(host, sizeof(host), "%s/C/DIR10", root);
    assert(mkdir(host, 0700) == 0);
    write_fixture(root, "FILE2");
    write_fixture(root, "FILE10");
    live = folder_state_acquire("C:/");
    assert(live != NULL && live->n == 4 && live->view == 0 && live->sort == 0);
    expect(order_is(live, "DIR2", "DIR10", "FILE2", "FILE10"),
           "a new icon view lists digits as numbers");
    for (i = 0; i < live->n; i++) {
        live->ents[i].file->size = 5;
    }
    live->view = 0;
    folder_state_sort(live);
    expect(order_is(live, "DIR2", "DIR10", "FILE2", "FILE10"),
           "refreshing icon view keeps number order");
    folder_state_release(live);
    snprintf(host, sizeof(host), "%s/C/FILE2", root);
    assert(unlink(host) == 0);
    snprintf(host, sizeof(host), "%s/C/FILE10", root);
    assert(unlink(host) == 0);
    snprintf(host, sizeof(host), "%s/C/DIR2", root);
    assert(rmdir(host) == 0);
    snprintf(host, sizeof(host), "%s/C/DIR10", root);
    assert(rmdir(host) == 0);
    snprintf(host, sizeof(host), "%s/C", root);
    assert(rmdir(host) == 0);
    snprintf(host, sizeof(host), "%s/C.VOL", root);
    assert(unlink(host) == 0);
    assert(rmdir(root) == 0);
    plat_shutdown();
}

static void
test_choose_column(void)
{
    static FolderView m;
    static FolderModel data;
    static FolderRecord entries[4];

    folder_state_choose_column(NULL, 0);

    memset(&data, 0, sizeof(data));
    data.listing.ents = entries;
    data.listing.capacity = 4;
    data.listing.n = 4;
    folder_state_init(&m, &data);
    m.n = 4;
    put_ent(&m.ents[0], "B.TXT", 10, 100, 0);
    put_ent(&m.ents[1], "ZDIR", 50, 300, 1);
    put_ent(&m.ents[2], "A.EXE", 5, 200, 0);
    put_ent(&m.ents[3], "MDIR", 1, 50, 1);

    folder_state_choose_column(&m, 1);
    expect(m.view == 0 && m.sort == 1 && m.sort_dir == 0
               && order_is(&m, "MDIR", "ZDIR", "A.EXE", "B.TXT"),
           "Size starts ascending and keeps icon view");

    folder_state_choose_column(&m, 1);
    expect(m.view == 0 && m.sort == 1 && m.sort_dir == 1
               && order_is(&m, "ZDIR", "MDIR", "B.TXT", "A.EXE"),
           "Size reverses in icon view with folders still first");

    folder_state_choose_column(&m, 2);
    expect(m.view == 0 && m.sort == 2 && m.sort_dir == 0
               && order_is(&m, "MDIR", "ZDIR", "B.TXT", "A.EXE"),
           "Kind starts at the low end in icon view");

    folder_state_choose_column(&m, 3);
    expect(m.view == 0 && m.sort == 3 && m.sort_dir == 0
               && order_is(&m, "MDIR", "ZDIR", "B.TXT", "A.EXE"),
           "Date starts at older dates in icon view");

    m.view = 1;
    folder_state_choose_column(&m, 0);
    expect(m.view == 1 && m.sort == 0 && m.sort_dir == 0
               && order_is(&m, "MDIR", "ZDIR", "A.EXE", "B.TXT"),
           "a different column in the list starts ascending");

    folder_state_choose_column(&m, 0);
    expect(m.view == 1 && m.sort == 0 && m.sort_dir == 1
               && order_is(&m, "ZDIR", "MDIR", "B.TXT", "A.EXE"),
           "Name reverses in list view");
    clear_fixture(&m);
}

/* Two views share file records, but never selection, layout, or order. */
static void
test_independent_views(void)
{
    static FolderModel data;
    static FolderRecord entries[4];
    static FolderView a, b;
    FolderRecord before[4];
    int i;

    memset(&data, 0, sizeof(data));
    data.listing.ents = entries;
    data.listing.capacity = 4;
    data.listing.n = 4;
    folder_state_init(&a, &data);
    folder_state_init(&b, &data);
    put_ent(&a.ents[0], "B.TXT", 10, 100, 0);
    put_ent(&a.ents[1], "ZDIR", 50, 300, 1);
    put_ent(&a.ents[2], "A.EXE", 5, 200, 0);
    put_ent(&a.ents[3], "MDIR", 1, 50, 1);
    memcpy(before, data.listing.ents, sizeof(before));
    folder_state_click_sel(&a, 0, 0, 0);
    folder_state_click_sel(&b, 2, 0, 0);
    folder_state_layout_xy(&a, 16, 16, 80, 60, 176);
    folder_state_layout_xy(&b, 16, 16, 80, 60, 96);
    expect(a.ents[1].x == 96 && a.ents[1].y == 16 && b.ents[1].x == 16
               && b.ents[1].y == 76,
           "each view keeps its own icon grid");
    a.sort_dir = 1;
    folder_state_sort(&a);
    expect(order_is(&a, "ZDIR", "MDIR", "B.TXT", "A.EXE"),
           "first view has its own order");
    expect(order_is(&b, "B.TXT", "ZDIR", "A.EXE", "MDIR") && sel_mask(&b) == 4
               && b.primary == 2 && b.anchor == 2,
           "sorting another view preserves order, selection, and anchor");
    expect(folder_state_primary(&a)->file == &data.listing.ents[0]
               && folder_state_sel_count(&a) == 1,
           "selection follows its file through sorting");
    for (i = 0; i < 4; i++) {
        expect(a.ents[i].file >= data.listing.ents
                   && a.ents[i].file < data.listing.ents + data.listing.n,
               "view items refer to shared filesystem records");
    }
    expect(memcmp(before, data.listing.ents, sizeof(before)) == 0,
           "view actions never mutate filesystem records");
    folder_state_clear_sel(&a);
    expect(sel_mask(&b) == 4, "clearing one view leaves the other selected");
    folder_state_clear(&b);
    clear_fixture(&a);
}

static void
test_long_focus(void)
{
    static FolderModel data;
    static FolderRecord entries[4];
    static FolderView v;
    char name[FS_NAME_N];

    memset(&data, 0, sizeof(data));
    data.listing.ents = entries;
    data.listing.capacity = 4;
    data.listing.n = 4;
    data.listing.n = 2;
    folder_state_init(&v, &data);
    memset(name, 'a', 250);
    strcpy(name + 250, "1.txt");
    put_ent(&v.ents[0], name, 1, 1, 0);
    name[250] = '2';
    put_ent(&v.ents[1], name, 2, 2, 0);
    folder_state_click_sel(&v, 1, 0, 0);
    v.sort_dir = 1;
    folder_state_sort(&v);
    expect(v.primary == 0 && v.anchor == 0 && v.ents[0].selected
               && strcmp(v.ents[0].file->label, name) == 0,
           "sort preserves focus for names differing beyond 250 bytes");
    clear_fixture(&v);
}

static void
write_fixture(const char *root, const char *name)
{
    char path[4096];
    FILE *fp;

    snprintf(path, sizeof(path), "%s/C/%s", root, name);
    fp = fopen(path, "wb");
    assert(fp != NULL);
    assert(fclose(fp) == 0);
}

static void
expect_view(char *path, int mode, int sort, int direction)
{
    FolderView view = {0};

    view.path = path;
    assert(folder_prefs_load(&view, PREFS_FOLDER_VIEW_ICON)
           == (mode != 0 || sort != 0 || direction != 0));
    assert(view.view == mode && view.sort == sort && view.sort_dir == direction);
}

static void
test_view_prefs(const char *root)
{
    char host[4096], backup[4096], long_path[FS_PATH_N];
    FolderView view = {0};
    FolderView temporary = {0};
    FolderView *listing;
    FILE *fp;

    snprintf(host, sizeof(host), "%s/C/VIEWS.INI", root);
    snprintf(backup, sizeof(backup), "%s/C/VIEWS.BAK", root);
    temporary.path = "C:/TEMP/FTP.ZIP";
    temporary.transient = 1;
    assert(!folder_prefs_load(&temporary, PREFS_FOLDER_VIEW_DATE));
    assert(temporary.view == 1 && temporary.sort == 3 && temporary.sort_dir == 0);
    folder_state_choose_column(&temporary, 1);
    assert(temporary.sort == 1 && temporary.sort_dir == 0);
    assert(folder_prefs_save(&temporary, PREFS_FOLDER_VIEW_DATE) == 0);
    assert(access(host, F_OK) != 0);
    expect_view("C:/", 0, 0, 0);
    view.path = "C:/";
    folder_prefs_load(&view, PREFS_FOLDER_VIEW_ICON);
    assert(folder_prefs_save(&view, PREFS_FOLDER_VIEW_ICON) == 0
           && access(host, F_OK) != 0);
    /* Changing back to icons without an existing entry still needs no file. */
    view.view = 1;
    folder_state_record_view(&view);
    view.view = 0;
    assert(folder_prefs_save(&view, PREFS_FOLDER_VIEW_ICON) == 0
           && access(host, F_OK) != 0);
    folder_state_record_view(&view);
    view.view = 1;
    view.sort_dir = 1;
    assert(folder_prefs_save(&view, PREFS_FOLDER_VIEW_ICON) == 0);
    listing = folder_state_acquire("C:/");
    assert(listing != NULL && listing->n == 3);
    folder_prefs_load(listing, PREFS_FOLDER_VIEW_ICON);
    assert(listing->view == 1 && listing->sort_dir == 1);
    /* VIEWS.INI is listed as well, so a descending name sort puts it first. */
    assert(strcmp(listing->ents[0].file->label, "VIEWS.INI") == 0);
    assert(folder_state_sel_count(listing) == 0);
    assert(mkdir(backup, 0700) == 0);
    assert(folder_prefs_save(listing, PREFS_FOLDER_VIEW_ICON) == 0);
    listing->sort_dir = 0;
    assert(folder_prefs_save(listing, PREFS_FOLDER_VIEW_ICON) != 0);
    expect_view("C:/", 1, 0, 1);
    assert(rmdir(backup) == 0);
    assert(folder_prefs_save(listing, PREFS_FOLDER_VIEW_ICON) == 0);
    expect_view("C:/", 1, 0, 0);
    folder_state_release(listing);

    view.path = "C:/Games/One.zip/A = 100%";
    view.sort = 2;
    assert(folder_prefs_save(&view, PREFS_FOLDER_VIEW_ICON) == 0);
    expect_view("c:\\GAMES\\.\\ONE.ZIP\\a = 100%\\", 1, 2, 1);
    temporary.path = view.path;
    assert(!folder_prefs_load(&temporary, PREFS_FOLDER_VIEW_ICON));
    assert(temporary.view == 0 && temporary.sort == 0 && temporary.sort_dir == 0);
    folder_state_choose_column(&temporary, 3);
    assert(folder_prefs_save(&temporary, PREFS_FOLDER_VIEW_ICON) == 0);
    expect_view(view.path, 1, 2, 1);
    expect_view("C:/Games/Two.zip/A = 100%", 0, 0, 0);
    expect_view("D:/Games/One.zip/A = 100%", 0, 0, 0);
    view.path = "@1:/Games/Save";
    view.sort = 3;
    assert(folder_prefs_save(&view, PREFS_FOLDER_VIEW_ICON) == 0);
    expect_view("@1:/Games/Save", 1, 3, 1);
    expect_view("@1:/Games/save", 0, 0, 0);
    expect_view("@2:/Games/Save", 0, 0, 0);

    memcpy(long_path, "C:/A/", 5);
    memset(long_path + 5, '%', sizeof(long_path) - 6);
    long_path[sizeof(long_path) - 1] = '\0';
    view.path = long_path;
    assert(folder_prefs_save(&view, PREFS_FOLDER_VIEW_ICON) == 0);
    expect_view(long_path, 1, 3, 1);

    fp = fopen(host, "a");
    assert(fp != NULL);
    assert(fputs("C:/=3,0,0\nC:/MALFORMED=1,8,1\n", fp) != EOF);
    assert(fclose(fp) == 0);
    expect_view("C:/", 1, 0, 0);
    expect_view("C:/MALFORMED", 0, 0, 0);
    assert(rename(host, backup) == 0);
    expect_view("C:/", 1, 0, 0);
    view.path = "c:\\";
    folder_prefs_load(&view, PREFS_FOLDER_VIEW_ICON);
    view.view = 0;
    assert(mkdir(host, 0700) == 0);
    assert(folder_prefs_save(&view, PREFS_FOLDER_VIEW_ICON) != 0);
    assert(rmdir(host) == 0);
    expect_view("C:/", 1, 0, 0);
    assert(folder_prefs_save(&view, PREFS_FOLDER_VIEW_ICON) == 0);
    expect_view("C:/", 0, 0, 0);
    expect_view("@1:/Games/Save", 1, 3, 1);
    /* A sort-only change in an existing list is also persisted. */
    view.path = "@1:/Games/Save";
    folder_prefs_load(&view, PREFS_FOLDER_VIEW_ICON);
    view.sort = 1;
    view.sort_dir = 0;
    assert(folder_prefs_save(&view, PREFS_FOLDER_VIEW_ICON) == 0);
    expect_view(view.path, 1, 1, 0);

    view.path = "C:/DEFAULT";
    assert(!folder_prefs_load(&view, PREFS_FOLDER_VIEW_DATE));
    assert(view.view == 1 && view.sort == 3 && view.sort_dir == 0);
    assert(folder_prefs_save(&view, PREFS_FOLDER_VIEW_DATE) == 0);
    view.view = 0;
    assert(folder_prefs_save(&view, PREFS_FOLDER_VIEW_DATE) == 0);
    assert(folder_prefs_load(&view, PREFS_FOLDER_VIEW_DATE) && view.view == 0);
    view.view = 1;
    view.sort = 3;
    assert(folder_prefs_save(&view, PREFS_FOLDER_VIEW_DATE) == 0);
    assert(!folder_prefs_load(&view, PREFS_FOLDER_VIEW_DATE) && view.sort == 3);
    view.sort_dir = 1;
    assert(folder_prefs_save(&view, PREFS_FOLDER_VIEW_DATE) == 0);
    expect_view(view.path, 1, 3, 1);

    view.path = "C:/ICONS";
    assert(!folder_prefs_load(&view, PREFS_FOLDER_VIEW_ICON));
    folder_state_choose_column(&view, 1);
    folder_state_choose_column(&view, 1);
    assert(folder_prefs_save(&view, PREFS_FOLDER_VIEW_ICON) == 0);
    expect_view(view.path, 0, 1, 1);
    folder_prefs_load(&view, PREFS_FOLDER_VIEW_ICON);
    folder_state_choose_column(&view, 0);
    assert(folder_prefs_save(&view, PREFS_FOLDER_VIEW_ICON) == 0);
    expect_view(view.path, 0, 0, 0);

    /* A recorded CD remains identifiable after the drive disappears. */
    fp = fopen(host, "a");
    assert(fp != NULL);
    assert(fputs("X:/DISC=1,1,0,R\nA:/FLOPPY=1,1,0\n", fp) != EOF);
    assert(fclose(fp) == 0);
    expect_view("X:/DISC", 1, 1, 0);
    assert(folder_prefs_clear(1) == 0);
    expect_view("X:/DISC", 0, 0, 0);
    expect_view("A:/FLOPPY", 0, 0, 0);
    expect_view("@1:/Games/Save", 0, 0, 0);
    expect_view("C:/DEFAULT", 1, 3, 1);
    assert(folder_prefs_clear(0) == 0);
    expect_view("C:/DEFAULT", 0, 0, 0);
    assert(!folder_prefs_load(&view, PREFS_FOLDER_VIEW_KIND) && view.sort == 2);
    assert(unlink(host) == 0);
    assert(folder_prefs_clear(0) == 0 && access(host, F_OK) != 0);
}

static void
test_live_listing(void)
{
    char root[] = "/tmp/finder-folder-state-XXXXXX";
    char host[4096];
    char long_name[FS_NAME_N];
    FolderView *a, *b;
    FolderModel *data;

    assert(mkdtemp(root) != NULL);
    snprintf(host, sizeof(host), "%s/C", root);
    assert(mkdir(host, 0700) == 0);
    write_fixture(root, "A.TXT");
    write_fixture(root, "B.TXT");
    assert(plat_init_ex(root) == 0);
    snprintf(host, sizeof(host), "%s/C/SYSTOOLS", root);
    assert(rmdir(host) == 0);
    assert(fs_refresh_volumes() > 0);
    fail_item_bytes = 2ul * sizeof(FolderItem);
    assert(folder_state_acquire("C:/") == NULL);
    fail_item_bytes = 0;
    a = folder_state_acquire("C:/");
    b = folder_state_acquire("C:/");
    assert(a != NULL && b != NULL && a != b && a->data == b->data);
    data = a->data;
    assert(data->refs == 2 && data->listing.n == 2);
    assert(a->capacity == 2 && b->capacity == 2);
    assert(a->longest_label == 5 && b->longest_label == 5);
    folder_state_click_sel(a, 0, 0, 0);
    folder_state_choose_column(a, 0);
    assert(strcmp(a->ents[0].file->label, "B.TXT") == 0);
    assert(strcmp(b->ents[0].file->label, "A.TXT") == 0);
    assert(strcmp(data->listing.ents[0].label, "A.TXT") == 0);
    folder_state_release(b);
    assert(data->refs == 1 && data->in_use);
    memset(long_name, 'C', sizeof(long_name) - 1);
    long_name[sizeof(long_name) - 1] = '\0';
    write_fixture(root, long_name);
    assert(folder_state_reload(a) == 0 && a->n == 3);
    assert(a->sort_dir == 1 && a->view == 0 && a->primary == -1 && a->anchor == -1
           && folder_state_sel_count(a) == 0);
    assert(strcmp(a->ents[0].file->label, long_name) == 0
           && strcmp(data->listing.ents[0].label, "A.TXT") == 0);
    assert(a->capacity == 3 && a->longest_label == (int)strlen(long_name));
    fail_item_bytes = 3ul * sizeof(FolderItem);
    assert(folder_state_reload(a) == ENOMEM);
    assert(a->n == 0 && a->ents == NULL && a->capacity == 0 && a->longest_label == 0
           && data->listing.n == 3);
    fail_item_bytes = 0;
    assert(folder_state_reload(a) == 0 && a->n == 3 && a->capacity == 3);
    /* A filesystem-only consumer still sees canonical name order. */
    b = folder_state_acquire("C:/");
    assert(b != NULL && b->n == 3 && b->view == 0 && b->sort_dir == 0);
    folder_state_release(b);
    snprintf(host, sizeof(host), "%s/C/%s", root, long_name);
    assert(unlink(host) == 0);
    assert(folder_state_reload(a) == 0 && a->n == 2 && a->longest_label == 5);
    folder_state_release(a);
    assert(data->refs == 0 && !data->in_use);
    a = folder_state_acquire("C:/MISSING");
    assert(a != NULL && a->n == 0 && a->longest_label == 0 && a->data->load_err != 0);
    folder_state_release(a);
    folder_state_release(NULL);
    assert(folder_state_reload(NULL) == -1);
    test_view_prefs(root);
    snprintf(host, sizeof(host), "%s/C/A.TXT", root);
    assert(unlink(host) == 0);
    snprintf(host, sizeof(host), "%s/C/B.TXT", root);
    assert(unlink(host) == 0);
    snprintf(host, sizeof(host), "%s/C", root);
    assert(rmdir(host) == 0);
    snprintf(host, sizeof(host), "%s/C.VOL", root);
    assert(unlink(host) == 0);
    assert(rmdir(root) == 0);
    plat_shutdown();
}

int
main(void)
{
    test_click_sel();
    test_sort_folders_first();
    test_natural_name();
    test_choose_column();
    test_independent_views();
    test_long_focus();
    test_live_listing();
    puts(
        "Folder state: selection, sorting, view persistence, layout, LFN, reload, and lifetime passed");
    return 0;
}
