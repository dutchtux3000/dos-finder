#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "fileui/fileui.h"

static UiState state;
static int paints;
UiState *ui_get(void) { return &state; }
int ui_text_width(const char *s) { return (int)strlen(s) * 8; }
int ui_progress_show(const void *owner, const char *const *lines, int nlines,
                      unsigned long done, unsigned long total,
                      int indeterminate, int cancelable)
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
    for (i = 0; i < nlines; i++) strcpy(state.progress.lines[i], lines[i]);
    paints++;
    return 1;
}

int main(void)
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
    assert(strstr(state.progress.lines[1], "From: C:") && strstr(state.progress.lines[2], "To  : D:"));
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
    puts("File progress adapter: operation text, counts, paths, phases, and repeated begin passed");
    return 0;
}
