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
    int wrap;       /* 1: soft-wrap to wrap_cols */
    int wrap_cols;  /* 0 until the window width is known */
    int caret_end;  /* caret sits on the end of a soft-wrapped row */
    int scroll_x, scroll_y;
    unsigned *lines;
    int nlines;
    int lines_cap;
    int nphys;      /* physical lines, counting the text after the last newline */
    int untitled;
} EditorDoc;

int  editor_open_path(const char *logical);
int  editor_new_untitled(void);
int  editor_save(EditorDoc *d);
int  editor_save_as(EditorDoc *d);
int  editor_revert(EditorDoc *d);
int  editor_close_query(UiWindow *w);
/* Quit confirms all documents before saving the session and disposing any. */
int  editor_confirm_close(UiWindow *w);
void editor_dispose(UiWindow *w);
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
void editor_toggle_wrap(void);
/* Next or previous word start. A word is A–Z, a–z, 0–9, and _. */
unsigned editor_word_next(const EditorDoc *d, unsigned at);
unsigned editor_word_prev(const EditorDoc *d, unsigned at);

#endif
