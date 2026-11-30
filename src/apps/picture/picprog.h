#ifndef PICPROG_H
#define PICPROG_H

/* Graphics-free picture-load progress. The dialog stays down until the
 * load has run for PIC_LOAD_SHOW_MS. Codecs call pic_load_codec_note.
 * That does nothing until pic_load_begin and a clock hook are set. */

#define PIC_PHASE_READ     0
#define PIC_PHASE_DECODE   1
#define PIC_PHASE_PREPARE  2
#define PIC_PHASE_MAP      3
#define PIC_PHASE_N        4

#define PIC_LOAD_SHOW_MS   1000
#define PIC_LOAD_PAINT_MS  100
#define PIC_LOAD_SCALE     10000

typedef struct PicLoadSnap {
    int show;
    /* 1 while the current stretch checks pic_load_codec_note and can stop. */
    int cancelable;
    char title[96];
    char stage[48];
    unsigned long done;
    unsigned long total;
} PicLoadSnap;

typedef unsigned long (*PicLoadClock)(void);
/* redraw is 1 when the bar or the wording changed. 0 still means the
 * dialog is up and input should be pumped. */
typedef void (*PicLoadPaint)(const PicLoadSnap *snap, int redraw, void *ctx);

void pic_load_set_hooks(PicLoadClock clock, PicLoadPaint paint, void *ctx);
void pic_load_begin(const char *name, unsigned long now_ms);
void pic_load_end(void);
/* 1 while this stretch can stop. A change while the dialog is up paints
 * immediately. Leaving a stretch does not clear a cancel already taken. */
void pic_load_set_cancelable(int on);
/* No effect unless the load is active and the current stretch can stop. */
void pic_load_cancel(void);
int  pic_load_cancelled(void);
/* 1 when the dialog should be painted again. */
int  pic_load_note(int phase, const char *stage, unsigned long done,
                   unsigned long total, unsigned long now_ms);
/* 1 when the load should stop. Once the dialog is up, a cancelable note
 * calls the paint hook even when the bar does not need a redraw. */
int  pic_load_codec_note(int phase, const char *stage, unsigned long done,
                         unsigned long total);
const PicLoadSnap *pic_load_snap(void);
int  pic_load_visible(void);

#endif
