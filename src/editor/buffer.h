#ifndef FINDER_EDITOR_BUFFER_H
#define FINDER_EDITOR_BUFFER_H

#define ED_MAX_BYTES  (512u * 1024u)
#define ED_MAX_LINES  16384

/* Text and character-based navigation only. No file paths, windows,
 * font metrics, pixel coordinates, or platform/graphics dependencies. */
typedef struct {
    /* Optional caller allocator; set before allocating, never change while
     * storage is owned. NULL uses libc. resize(p,0) frees and returns NULL. */
    void *(*resize)(void *p, unsigned long bytes);
    char *buf; /* Owned, NUL-terminated; len counts document bytes. */
    unsigned len, cap, max_cap;
    unsigned caret;
    unsigned sel_a, sel_b;
    int dirty, readonly;
    int wrap;
    int wrap_cols; /* Character columns supplied by the caller. */
    int caret_end; /* Affinity to the end of the preceding wrapped row. */
    unsigned *lines; /* Owned visual-row starts plus an end sentinel. */
    int nlines, lines_cap;
    int nphys;
} EditorBuffer;

void *editor_buffer_resize(EditorBuffer *b, void *p, unsigned long bytes);
void editor_buffer_rebuild_lines(EditorBuffer *b);
int editor_buffer_grow(EditorBuffer *b, unsigned need);
void editor_buffer_delete_range(EditorBuffer *b, unsigned a, unsigned end);
int editor_buffer_insert(EditorBuffer *b, const char *s, unsigned n);
unsigned editor_buffer_sel_lo(const EditorBuffer *b);
unsigned editor_buffer_sel_hi(const EditorBuffer *b);
/* A word is A-Z, a-z, 0-9, or _. */
unsigned editor_buffer_word_next(const EditorBuffer *b, unsigned at);
unsigned editor_buffer_word_prev(const EditorBuffer *b, unsigned at);
void editor_buffer_caret_position(const EditorBuffer *b, int *col, int *row);
/* Clamp character coordinates to the text; updates caret_end affinity. */
unsigned editor_buffer_index_at(EditorBuffer *b, int col, int row);

#endif
