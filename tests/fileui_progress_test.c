#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "fileui/fileui.h"

static UiState state;
static int paints;
UiState *
ui_get(void)
{
    return &state;
}
int
ui_text_width(const char *s)
{
    return (int)strlen(s) * 8;
}
int
GrFontStringWidth(const GrFont *font, const void *text, int len, int type)
{
    (void)font;
    (void)text;
    (void)type;
    return len * 6;
}
GrFont GrFont_PC6x8;
int
ui_progress_show(const void *owner, const char *const *lines, int nlines,
                 unsigned long done, unsigned long total, int indeterminate,
                 int cancelable)
{
    int i;
    assert(cancelable && nlines >= 2 && nlines <= 3);
    if (state.progress_open && state.progress.owner != owner) return 0;
    state.progress_open = 1;
    state.progress.owner = owner;
    state.progress.nlines = nlines;
    state.progress.done = done;
    state.progress.total = total;
    state.progress.indeterminate = indeterminate;
    for (i = 0; i < nlines; i++) {
        strcpy(state.progress.lines[i], lines[i]);
    }
    paints++;
    return 1;
}

static void test_path_budget(void);

int
main(void)
{
    int before;

    fileui_progress_discover("Copy", "C:/SOURCE.TXT", 2, 3);
    assert(state.progress.indeterminate && state.progress.nlines == 2);
    assert(strcmp(state.progress.lines[0], "Discovering 5 of the 5 files") == 0);
    assert(strstr(state.progress.lines[1], "SOURCE.TXT"));
    fileui_progress_begin("Copy", 100);
    assert(!state.progress.indeterminate && state.progress.nlines == 3);
    assert(strcmp(state.progress.lines[0], "Copying 0 of the 5 files") == 0);
    fileui_progress_update("C:/SOURCE.TXT", "D:/DEST.TXT", 40, 100, 2, 5);
    assert(state.progress.done == 40);
    assert(strcmp(state.progress.lines[0], "Copying 2 of the 5 files") == 0);
    assert(strstr(state.progress.lines[1], "From: C:")
           && strstr(state.progress.lines[2], "To  : D:"));
    before = paints;
    fileui_progress_begin("Copy", 100);
    assert(paints == before && state.progress.done == 40);
    state.progress_open = 0;
    fileui_progress_begin("Delete", 2);
    fileui_progress_update("C:/OLD.TXT", NULL, 1, 2, 1, 2);
    assert(state.progress.nlines == 2 && !state.progress.indeterminate);
    assert(strcmp(state.progress.lines[0], "Deleting 1 of the 2 files") == 0);
    assert(strstr(state.progress.lines[1], "OLD.TXT"));
    state.progress_open = 0;
    fileui_progress_discover("Search", "C:/", 3, 12);
    assert(strcmp(state.progress.lines[0], "Found in 3 of the 12 files.") == 0);
    state.progress_open = 0;
    fileui_progress_begin("Extract", 9);
    assert(strncmp(state.progress.lines[0], "Extracting", 10) == 0);
    state.progress_open = 0;
    fileui_progress_begin("Compress", 9);
    assert(strncmp(state.progress.lines[0], "Compressing", 11) == 0);
    test_path_budget();
    puts(
        "File progress adapter: operation text, counts, paths, phases, and repeated begin passed");
    return 0;
}

/* 40 characters fit in PC6x8 and used to be cut by the 8 px cell.
 * 70 characters still lose the middle and keep the file name. */
static void
fill_path(char *out, int n)
{
    int i;

    out[0] = 'C';
    out[1] = ':';
    out[2] = '/';
    for (i = 3; i < n - 9; i++) {
        out[i] = 'A';
    }
    memcpy(out + (n - 9), "/FILE.TXT", 10);
}

static void
test_path_budget(void)
{
    char path40[41];
    char path70[71];
    const char *shown;

    fill_path(path40, 40);
    fill_path(path70, 70);
    state.progress_open = 0;
    fileui_progress_begin("Copy", 1);
    fileui_progress_update(path40, path40, 0, 1, 0, 1);
    assert(strcmp(state.progress.lines[1] + 6, path40) == 0);
    assert(strcmp(state.progress.lines[2] + 6, path40) == 0);
    assert(strstr(state.progress.lines[1], "...") == NULL);
    fileui_progress_update(path70, path70, 0, 1, 0, 1);
    shown = state.progress.lines[1] + 6;
    assert(strlen(shown) == 49);
    assert(strstr(shown, "...") != NULL);
    assert(strcmp(shown + strlen(shown) - 8, "FILE.TXT") == 0);
    assert((int)strlen(state.progress.lines[1]) * 6 + 1 <= UI_PROGRESS_W - 24);
    shown = state.progress.lines[2] + 6;
    assert(strlen(shown) == 49);
    assert(strcmp(shown + strlen(shown) - 8, "FILE.TXT") == 0);
}
