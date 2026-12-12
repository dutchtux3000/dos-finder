#include <string.h>
#include "apps/editor/editor.h"
#include "fs/fs.h"
#include "host/document.h"
#include "platform/plat.h"
#include "shell/window.h"

int
editor_window_state(const UiWindow *w, char *path, int n, unsigned *caret)
{
    const EditorDoc *doc = w && w->kind == UI_WK_DOCUMENT ? w->model : NULL;

    if (!doc || doc->untitled || !doc->path[0] || n < 1
        || strlen(doc->path) >= (size_t)n) {
        return 0;
    }
    strcpy(path, doc->path);
    *caret = doc->text.caret;
    return 1;
}

void
editor_restore_caret(UiWindow *w, unsigned caret)
{
    EditorDoc *doc = w && w->kind == UI_WK_DOCUMENT ? w->model : NULL;

    if (!doc) return;
    doc->text.caret = caret < doc->text.len ? caret : doc->text.len;
    doc->text.sel_a = doc->text.sel_b = doc->text.caret;
    doc->scroll_x = w->scroll_x;
    doc->scroll_y = w->scroll_y;
}

void
editor_retarget_window(UiWindow *w, const char *from, const char *to)
{
    EditorDoc *doc = w && w->kind == UI_WK_DOCUMENT ? w->model : NULL;
    char previous[FS_PATH_N];
    uint32_t source;
    int offset;

    if (!doc || !doc->path[0]) return;
    strcpy(previous, doc->path);
    fs_retarget_path(doc->path, sizeof(doc->path), from, to);
    if (strcmp(doc->path, previous) == 0) return;
    if (doc->source_doc) {
        source = finder_document_open(doc->path);
        finder_document_release(doc->source_doc);
        doc->source_doc = source;
    }
    fs_basename(doc->path, doc->title, sizeof(doc->title));
    offset = doc->text.dirty ? 1 : 0;
    if (offset) {
        w->title[0] = '*';
    }
    strncpy(w->title + offset, doc->title, sizeof(w->title) - offset - 1);
    w->title[sizeof(w->title) - 1] = '\0';
}

void
editor_sync_lock(const char *path, int locked)
{
    UiState *ui;
    EditorDoc *d;
    int i;

    ui = ui_get();
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        if (!ui->windows[i].in_use || ui->windows[i].kind != UI_WK_DOCUMENT) {
            continue;
        }
        d = (EditorDoc *)ui->windows[i].model;
        if (d != NULL && plat_pathcasecmp(d->path, path) == 0) {
            d->text.readonly = locked ? 1 : 0;
        }
    }
}
