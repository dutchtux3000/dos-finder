#include <stdio.h>
#include <string.h>
#include "fileui/fileui.h"
#include "fs/fs.h"

/* Filesystem hooks carry operation names and file counts. Only this adapter
 * interprets those values; the toolkit receives already formatted lines. */
static struct {
    char title[16], from[UI_PATH_N], path[UI_PATH_N];
    unsigned long done, total, n_done, n_total, nfiles, ndirs;
    int discovering;
} g_operation;

static void
copy_text(char *out, int n, const char *text)
{
    if (!text) {
        text = "";
    }
    strncpy(out, text, (size_t)n - 1);
    out[n - 1] = '\0';
}

static const char *
operation_verb(void)
{
    if (g_operation.discovering) return "Discovering";
    if (strcmp(g_operation.title, "Move") == 0) return "Moving";
    if (strcmp(g_operation.title, "Delete") == 0) return "Deleting";
    if (strcmp(g_operation.title, "Extract") == 0) return "Extracting";
    if (strcmp(g_operation.title, "Compress") == 0) return "Compressing";
    return "Copying";
}

/* Detail lines are PC6x8. The headline face is wider, so its cell
 * would cut a path that still fits. */
static int
detail_px(const char *s)
{
    if (s == NULL) {
        return 0;
    }
    return GrFontStringWidth(&GrFont_PC6x8, s, (int)strlen(s), GR_BYTE_TEXT);
}

static void
path_line(char *out, const char *label, const char *path)
{
    char shown[UI_PATH_N];
    int cell, budget, avail;

    cell = detail_px("M");
    if (cell < 1) {
        cell = 6;
    }
    /* The draw is 1 px right of the headline cell, so the inset
     * loses that pixel. See PROG_DETAIL_DX in ui_progress.c. */
    avail = UI_PROGRESS_W - 24 - 1 - detail_px(label);
    budget = avail / cell;
    if (budget < 1) {
        budget = 1;
    }
    fs_fit_path(shown, sizeof(shown), path, budget);
    snprintf(out, UI_PATH_N, "%s%s", label, shown);
}

static void
paint_operation(void)
{
    char text[3][UI_PATH_N];
    const char *lines[3];
    unsigned long n, m;
    int i, count;

    if (g_operation.discovering && strcmp(g_operation.title, "Search") == 0) {
        snprintf(text[0], UI_PATH_N, "Found in %lu of the %lu files.",
                 g_operation.nfiles, g_operation.ndirs);
    } else {
        n = g_operation.discovering ? g_operation.nfiles + g_operation.ndirs
                                    : g_operation.n_done;
        m = g_operation.discovering ? n : g_operation.n_total;
        snprintf(text[0], UI_PATH_N, "%s %lu of the %lu files", operation_verb(), n, m);
    }
    if (g_operation.discovering || strcmp(g_operation.title, "Delete") == 0) {
        count = 2;
        path_line(text[1], "File : ", g_operation.path);
    } else {
        count = 3;
        path_line(text[1], "From: ", g_operation.from);
        path_line(text[2], "To  : ", g_operation.path);
    }
    for (i = 0; i < count; i++) {
        lines[i] = text[i];
    }
    ui_progress_show(&g_operation, lines, count, g_operation.done, g_operation.total,
                     g_operation.discovering, 1);
}

void
fileui_progress_begin(const char *title, unsigned long total)
{
    unsigned long items;
    int active;

    active = ui_get()->progress_open && ui_get()->progress.owner == &g_operation;
    if (active && !g_operation.discovering) return;
    items = active ? g_operation.nfiles + g_operation.ndirs : 0;
    memset(&g_operation, 0, sizeof(g_operation));
    copy_text(g_operation.title, sizeof(g_operation.title), title);
    g_operation.n_total = items;
    g_operation.total = total ? total : 1;
    paint_operation();
}

void
fileui_progress_discover(const char *title, const char *path, unsigned long nfiles,
                         unsigned long ndirs)
{
    if (!ui_get()->progress_open) {
        memset(&g_operation, 0, sizeof(g_operation));
    }
    g_operation.discovering = 1;
    g_operation.nfiles = nfiles;
    g_operation.ndirs = ndirs;
    copy_text(g_operation.title, sizeof(g_operation.title), title);
    copy_text(g_operation.path, sizeof(g_operation.path), path);
    paint_operation();
}

void
fileui_progress_update(const char *src, const char *dest, unsigned long done,
                       unsigned long total, unsigned long n_done, unsigned long n_total)
{
    copy_text(g_operation.from, sizeof(g_operation.from), dest ? src : NULL);
    copy_text(g_operation.path, sizeof(g_operation.path), dest ? dest : src);
    g_operation.done = done;
    if (total) {
        g_operation.total = total;
    }
    g_operation.n_done = n_done;
    g_operation.n_total = n_total;
    paint_operation();
}
