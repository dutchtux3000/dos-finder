#ifndef FINDER_EDITOR_BUFFER_H
#define FINDER_EDITOR_BUFFER_H

#define ED_MAX_BYTES  (512u * 1024u)
#define ED_MAX_LINES  16384
/* A normal editing session: words, deletes, and a few pastes.
 * The newest change is kept even when it alone is larger than the
 * byte budget. */
#define ED_UNDO_MAX    100
#define ED_UNDO_BYTES  (128u * 1024u)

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
    /* Undo storage is owned through resize. undo_pos is the current
     * step. undo_saved matches the file, or is -1 when that step was
     * dropped. */
    void *undo_recs;
    int undo_n, undo_pos, undo_cap;
    int undo_open, undo_saved;
    unsigned undo_bytes;
} EditorBuffer;

void *editor_buffer_resize(EditorBuffer *b, void *p, unsigned long bytes);
void editor_buffer_rebuild_lines(EditorBuffer *b);
int editor_buffer_grow(EditorBuffer *b, unsigned need);
void editor_buffer_delete_range(EditorBuffer *b, unsigned a, unsigned end);
int editor_buffer_insert(EditorBuffer *b, const char *s, unsigned n);
unsigned editor_buffer_sel_lo(const EditorBuffer *b);
unsigned editor_buffer_sel_hi(const EditorBuffer *b);
int  editor_buffer_can_undo(const EditorBuffer *b);
int  editor_buffer_can_redo(const EditorBuffer *b);
int  editor_buffer_undo(EditorBuffer *b);
int  editor_buffer_redo(EditorBuffer *b);
void editor_buffer_undo_break(EditorBuffer *b);
void editor_buffer_undo_mark_saved(EditorBuffer *b);
void editor_buffer_undo_clear(EditorBuffer *b);
/* A word is A-Z, a-z, 0-9, or _. */
unsigned editor_buffer_word_next(const EditorBuffer *b, unsigned at);
unsigned editor_buffer_word_prev(const EditorBuffer *b, unsigned at);
/* Next or previous match. origin is the first start to try (forward)
 * or the start to stay before (backward). The search wraps once.
 * match_case 0 folds A-Z only. whole_word requires a non-word byte
 * on each side. Returns 0 when query is empty or absent. */
int editor_buffer_find(const EditorBuffer *b, const char *query,
                       unsigned origin, int forward, int match_case,
                       int whole_word, unsigned *out_at, unsigned *out_n);
/* Next match at or after origin. Does not wrap. */
int editor_buffer_find_next(const EditorBuffer *b, const char *query,
                            unsigned origin, int match_case, int whole_word,
                            unsigned *out_at, unsigned *out_n);
/* 1 when [at, at+n) is query under the same rules as find. */
int editor_buffer_match_at(const EditorBuffer *b, unsigned at, unsigned n,
                           const char *query, int match_case, int whole_word);
/* Replace [a, end) with n bytes of s. n may be 0, which deletes the span.
 * One undo step, and it does not merge with typing. Returns 0 on a null
 * buffer, a read-only buffer, a bad range, or a capacity or line limit.
 * Returns 2 when the span already equals s: the caret moves to end, the
 * selection collapses, and the text stays as it was. Returns 1 after a
 * real change. */
int editor_buffer_replace_span(EditorBuffer *b, unsigned a, unsigned end,
                               const char *s, unsigned n);
/* Replace every non-overlapping match from the start. Does not wrap, and
 * a span that already equals repl is skipped. Returns the number of real
 * changes, 0 when the query is empty or nothing changes, and -1 when the
 * buffer is read-only or a later span cannot be stored. Earlier changes
 * from that call stay in the buffer. */
int editor_buffer_replace_all(EditorBuffer *b, const char *query,
                              const char *repl, int match_case, int whole_word);
void editor_buffer_caret_position(const EditorBuffer *b, int *col, int *row);
/* Clamp character coordinates to the text; updates caret_end affinity. */
unsigned editor_buffer_index_at(EditorBuffer *b, int col, int row);

#endif
