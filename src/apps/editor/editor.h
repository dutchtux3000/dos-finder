#ifndef FINDER_EDITOR_H
#define FINDER_EDITOR_H

#include <stdint.h>
#include "ui/finderui.h"
#include "apps/editor/buffer.h"

/* Document identity and view state surround the independent text buffer. */
typedef struct {
    char path[260];
    char title[UI_TITLE_N];
    EditorBuffer text;
    int scroll_x, scroll_y; /* Pixels, synchronized with the document window. */
    int untitled;
    /* Per document. Find shows the bar. 0 focus is the text.
     * find_replace keeps the Replace row with Search. */
    char find_query[UI_FIELD_N];
    char replace_text[UI_FIELD_N];
    UiTextField find_field;
    UiTextField replace_field;
    int find_case;
    int find_word;
    int find_focus;
    int find_press;
    int find_inside;
    int find_drag;
    int find_replace;
    /* Owned reference, released when this document is replaced or freed. */
    uint32_t source_doc;
} EditorDoc;

/* Route a path. The body is src/host/open.c. */
int editor_open_path(const char *logical);
/* Load a local copy into memory as a new document with a Save As name. */
int editor_open_copy(const char *logical, const char *name);
/* Explicit BAT Edit and restoration bypass executable dispatch.
 * The body is src/host/open.c. */
int editor_open_text(const char *logical);
/* Open this path as text. No folder, picture, sound, or program routing. */
int editor_open_file(const char *logical);
int editor_new_untitled(void);
int editor_save(EditorDoc *d);
int editor_save_as(EditorDoc *d);
int editor_revert(EditorDoc *d);
int editor_close_query(UiWindow *w);
/* Quit confirms all documents before saving the session and disposing any. */
int editor_confirm_close(UiWindow *w);
void editor_dispose(UiWindow *w);
/* Close document windows without a second save prompt, then release the app. */
void editor_shutdown(void);
void editor_draw(UiWindow *w);
int editor_event(UiWindow *w, GrEvent *ev);
void editor_key(EditorDoc *d, UiWindow *w, GrEvent *ev);
void editor_mouse_drag(int mx, int my);
void editor_cut(EditorDoc *d);
void editor_copy(EditorDoc *d);
void editor_paste(EditorDoc *d);
void editor_select_all(EditorDoc *d);
void editor_clear(EditorDoc *d);
void editor_undo(EditorDoc *d);
void editor_redo(EditorDoc *d);
int editor_can_undo(void);
int editor_can_redo(void);
EditorDoc *editor_front(void);
int editor_front_is_doc(void);
int editor_menu_command(int cmd);
int editor_window_state(const UiWindow *w, char *path, int n, unsigned *caret);
void editor_restore_caret(UiWindow *w, unsigned caret);
void editor_retarget_window(UiWindow *w, const char *from, const char *to);
void editor_sync_lock(const char *path, int locked);
int editor_load_into(EditorDoc *d, const char *logical);
int editor_load_document(EditorDoc *d, const char *logical, uint32_t supplied);
int editor_write_path(EditorDoc *d, const char *logical);
void editor_toggle_wrap(void);
void editor_find_mount(UiWindow *w);
int editor_find_event(UiWindow *w, GrEvent *ev);
void editor_find_open(void);
void editor_find_replace_open(void);
/* 1 when the document caret should blink. A focused Search field,
 * Replace field, or find-bar button owns that blink instead. */
int editor_find_doc_caret(const UiWindow *w);
/* Title, content size, caret scroll, and a full repaint after replace. */
void editor_refresh_edit(EditorDoc *d);

#endif
