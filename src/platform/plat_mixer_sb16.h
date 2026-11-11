#ifndef FINDER_PLAT_MIXER_SB16_H
#define FINDER_PLAT_MIXER_SB16_H

/* SB16 mixer transactions, with port access supplied by the DOS backend.
 * Returns 1 on verified writes, -1 on invalid arguments/readback failure. */
int plat_sb16_mixer_set(unsigned base, int path, int level, int muted,
                        unsigned char (*read_port)(unsigned),
                        void (*write_port)(unsigned, unsigned char));

#endif
