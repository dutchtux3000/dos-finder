#include "platform/plat_mixer_sb16.h"
#include "apps/sound/volume.h"

int
plat_sb16_mixer_set(unsigned base, int path, int level, int muted,
                    unsigned char (*read_port)(unsigned),
                    void (*write_port)(unsigned, unsigned char))
{
    unsigned reg;
    unsigned char value, switches;
    int channel, failed;

    if (path < 0 || path > 3 || base < 0x200 || base > 0xFFF0 || read_port == 0
        || write_port == 0) {
        return -1;
    }
    reg = (unsigned)(0x30 + path * 2);
    value = snd_volume_byte(muted && path != 3 ? 0 : level);
    failed = 0;
    /* CD's independent output switches are bits 2 (L) and 1 (R).
     * Read-modify-write leaves Line, Mic, and reserved bits intact.
     * Disconnect before changing the CD gain so muting cannot expose it. */
    if (path == 3) {
        write_port(base + 4, 0x3C);
        switches = read_port(base + 5);
        switches = muted ? (unsigned char)(switches & ~0x06u)
                         : (unsigned char)(switches | 0x06u);
        if (muted) {
            write_port(base + 5, switches);
            if ((read_port(base + 5) & 0x06) != 0) {
                failed = 1;
            }
        }
    } else {
        switches = 0;
    }
    for (channel = 0; channel < 2; channel++) {
        write_port(base + 4, (unsigned char)(reg + (unsigned)channel));
        write_port(base + 5, value);
        if ((read_port(base + 5) & 0xF8) != value) {
            failed = 1;
        }
    }
    if (path == 3 && !muted) {
        write_port(base + 4, 0x3C);
        write_port(base + 5, switches);
        if ((read_port(base + 5) & 0x06) != 0x06) {
            failed = 1;
        }
    }
    return failed ? -1 : 1;
}
