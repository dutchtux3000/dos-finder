#ifndef FINDER_MIDI_H
#define FINDER_MIDI_H

#include <stdio.h>

typedef struct MidiSong MidiSong;
typedef void (*MidiWriteFn)(void *ud, unsigned reg, unsigned char val);

/* 0 and *out set. 1 when the file is not a format 0 or 1 Standard
 * MIDI File with a ticks-per-quarter division. 2 when memory runs
 * out. Does not fclose and does not write registers. After 1,
 * midi_fail_text is one sentence saying why. */
int   midi_open(FILE *fp, MidiSong **out);
const char *midi_fail_text(void);
void  midi_rewind(MidiSong *s);
/* Position and length in milliseconds. Seeking moves the clock and
 * the event queue. It does not write OPL registers. A note that was
 * already sounding stays silent until a later note-on. */
unsigned long midi_ms(const MidiSong *s);
unsigned long midi_ms_total(const MidiSong *s);
void  midi_seek_ms(MidiSong *s, unsigned long ms);
/* Advance `frames` samples at `rate` and emit the OPL writes that
 * fall in that window, including events already due. Tick 0 is
 * emitted on the first call before any sample time is consumed.
 * Returns 0 when every track has ended. */
int   midi_render(MidiSong *s, int rate, int frames,
                  MidiWriteFn write, void *ud);
void  midi_notes_off(MidiSong *s, MidiWriteFn write, void *ud);
void  midi_close(MidiSong *s);

#endif
