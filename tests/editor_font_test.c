#include "apps/editor/pc8x14t.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

/* The editor face is the linked light PC8x14, same cell as the regular face. */

static int
glyph_span(GrFont *f, unsigned int ch, unsigned char **bits, int *nbytes)
{
    unsigned int idx, width;

    if (ch < f->h.minchar) {
        return 0;
    }
    idx = ch - f->h.minchar;
    if (idx >= f->h.numchars || f->chrinfo[idx].width == 0) {
        return 0;
    }
    width = f->chrinfo[idx].width;
    *bits = (unsigned char *)f->bitmap + f->chrinfo[idx].offset;
    *nbytes = (int)(((width + 7) >> 3) * f->h.height);
    return 1;
}

static int
ink(GrFont *f, unsigned int ch)
{
    unsigned char *bits;
    unsigned char b;
    int nbytes, i, n;

    if (!glyph_span(f, ch, &bits, &nbytes)) {
        return 0;
    }
    n = 0;
    for (i = 0; i < nbytes; i++) {
        b = bits[i];
        while (b != 0) {
            n += b & 1;
            b = (unsigned char)(b >> 1);
        }
    }
    return n;
}

int
main(void)
{
    unsigned char *ha, *ho;
    int na, no;
    int i, differ;

    assert(strcmp(GrFont_PC8x14t.h.name, "pc8x14t") == 0);
    assert(strcmp(GrFont_PC8x14t.h.family, "pc_thin") == 0);
    assert(GrFont_PC8x14t.h.width == 8);
    assert(GrFont_PC8x14t.h.height == 14);
    assert(GrFont_PC8x14t.h.numchars == 256);
    assert(GrFont_PC8x14t.h.minchar == 0);
    assert(GrFont_PC8x14t.h.encoding == GR_FONTENC_CP437);
    assert(GrFont_PC8x14t.h.preloaded == 1);
    assert(GrFont_PC8x14t.minwidth == 8);
    assert(GrFont_PC8x14t.maxwidth == 8);
    assert(glyph_span(&GrFont_PC8x14t, 'A', &ha, &na));
    assert(glyph_span(&GrFont_PC8x14t, '0', &ha, &na));
    assert(glyph_span(&GrFont_PC8x14t, 'H', &ha, &na));
    assert(glyph_span(&GrFont_PC8x14, 'H', &ho, &no));
    assert(na == no && na == 14);
    differ = 0;
    for (i = 0; i < na; i++) {
        if (ha[i] != ho[i]) {
            differ = 1;
        }
    }
    assert(differ);
    assert(ink(&GrFont_PC8x14t, 'H') > 0);
    assert(ink(&GrFont_PC8x14t, 'H') < ink(&GrFont_PC8x14, 'H'));
    puts("editor_font_test: passed");
    return 0;
}
