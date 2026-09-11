#ifndef FINDER_EDITOR_H
#define FINDER_EDITOR_H

#include "ui/finderui.h"

#define ED_MAX_BYTES  (512u * 1024u)
#define ED_MAX_LINES  16384

typedef struct {
    char path[260];
    char title[UI_TITLE_N];
    char *buf;
    unsigned len;
    unsigned cap;
    unsigned max_cap;
    unsigned caret;
    unsigned sel_a, sel_b;
    int dirty;
    int readonly;
    int wrap;
    int scroll_x, scroll_y;
    unsigned *lines;
    int nlines;
    int untitled;
} EditorDoc;

int  editor_open_path(const char *logical);
int  editor_new_untitled(void);
int  editor_save(EditorDoc *d);
int  editor_save_as(EditorDoc *d);
int  editor_revert(EditorDoc *d);
int  editor_close_query(UiWindow *w);
void editor_draw(UiWindow *w);
int  editor_event(UiWindow *w, GrEvent *ev);
void editor_key(EditorDoc *d, UiWindow *w, GrEvent *ev);
void editor_mouse_drag(int mx, int my);
void editor_cut(EditorDoc *d);
void editor_copy(EditorDoc *d);
void editor_paste(EditorDoc *d);
void editor_select_all(EditorDoc *d);
void editor_clear(EditorDoc *d);
EditorDoc *editor_front(void);
int  editor_front_is_doc(void);
int  editor_load_into(EditorDoc *d, const char *logical);
int  editor_write_path(EditorDoc *d, const char *logical);

#endif
