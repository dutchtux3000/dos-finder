#include <stdlib.h>
#include <string.h>

#include "apps/kyushiki/wrp_picfmt.h"

/* MQ interval lives in the high half of a 32-bit register. Three body
 * bytes are loaded, then shifted up by 8. An LPS renorm starts at Qe. */

#define ABM3_PIX 0
#define ABM3_BYTE 16384
#define ABM3_ROW 16416
#define ABM3_WHITE 16418
#define ABM3_NCTX 16419

static unsigned short g_qe[94];
static unsigned char g_mps[94];
static unsigned char g_lps[94];
static int g_mq_ready;

static void
wrp_mq_init(void)
{
    static const unsigned short st[47][4] = {
        {0x5601, 1, 1, 1},   {0x3401, 2, 6, 0},   {0x1801, 3, 9, 0},
        {0x0AC1, 4, 12, 0},  {0x0521, 5, 29, 0},  {0x0221, 38, 33, 0},
        {0x5601, 7, 6, 1},   {0x5401, 8, 14, 0},  {0x4801, 9, 14, 0},
        {0x3801, 10, 14, 0}, {0x3001, 11, 17, 0}, {0x2401, 12, 18, 0},
        {0x1C01, 13, 20, 0}, {0x1601, 29, 21, 0}, {0x5601, 15, 14, 1},
        {0x5401, 16, 14, 0}, {0x5101, 17, 15, 0}, {0x4801, 18, 16, 0},
        {0x3801, 19, 17, 0}, {0x3401, 20, 18, 0}, {0x3001, 21, 19, 0},
        {0x2801, 22, 19, 0}, {0x2401, 23, 20, 0}, {0x2201, 24, 21, 0},
        {0x1C01, 25, 22, 0}, {0x1801, 26, 23, 0}, {0x1601, 27, 24, 0},
        {0x1401, 28, 25, 0}, {0x1201, 29, 26, 0}, {0x1101, 30, 27, 0},
        {0x0AC1, 31, 28, 0}, {0x09C1, 32, 29, 0}, {0x08A1, 33, 30, 0},
        {0x0521, 34, 31, 0}, {0x0441, 35, 32, 0}, {0x02A1, 36, 33, 0},
        {0x0221, 37, 34, 0}, {0x0141, 38, 35, 0}, {0x0111, 39, 36, 0},
        {0x0085, 40, 37, 0}, {0x0049, 41, 38, 0}, {0x0025, 42, 39, 0},
        {0x0015, 43, 40, 0}, {0x0009, 44, 41, 0}, {0x0005, 45, 42, 0},
        {0x0001, 45, 43, 0}, {0x5601, 46, 46, 0}};
    int i, m, s;

    if (g_mq_ready) {
        return;
    }
    for (i = 0; i < 47; i++) {
        for (m = 0; m < 2; m++) {
            s = 2 * i + m;
            g_qe[s] = st[i][0];
            g_mps[s] = (unsigned char)(2 * st[i][1] + m);
            g_lps[s] = (unsigned char)(2 * st[i][2] + (m ^ st[i][3]));
        }
    }
    g_mq_ready = 1;
}

typedef struct WrpMqDec {
    const unsigned char *in;
    long len;
    long pos;
    unsigned int a;
    unsigned int c;
    int ct;
    int end;
    unsigned char *st;
} WrpMqDec;

static unsigned int
wrp_mq_next(WrpMqDec *d)
{
    if (d->pos >= d->len) {
        d->end++;
        return 0;
    }
    return d->in[d->pos++];
}

static void
wrp_mq_byte_in(WrpMqDec *d)
{
    d->c |= wrp_mq_next(d) << 8;
    d->ct = 8;
}

static void
wrp_mq_renorm_mps(WrpMqDec *d)
{
    while ((d->a & 0x80000000u) == 0) {
        d->a <<= 1;
        d->c <<= 1;
        d->ct--;
        if (d->ct == 0) {
            wrp_mq_byte_in(d);
        }
    }
}

static int
wrp_mq_shift_count(unsigned short q)
{
    int n;

    n = 0;
    while ((q & 0x8000) == 0) {
        q = (unsigned short)(q << 1);
        n++;
    }
    return n;
}

static void
wrp_mq_renorm_lps(WrpMqDec *d, int shifts)
{
    while (shifts >= d->ct) {
        d->a <<= (unsigned)d->ct;
        d->c <<= (unsigned)d->ct;
        shifts -= d->ct;
        wrp_mq_byte_in(d);
    }
    if (shifts > 0) {
        d->a <<= (unsigned)shifts;
        d->c <<= (unsigned)shifts;
        d->ct -= shifts;
    }
}

static int
wrp_mq_bit(WrpMqDec *d, int cx)
{
    unsigned char s;
    unsigned int q;
    int out;

    s = d->st[cx];
    q = (unsigned int)g_qe[s] << 16;
    d->a -= q;
    if (d->c < q) {
        if (d->a < q) {
            d->st[cx] = g_mps[s];
            out = s & 1;
        } else {
            d->st[cx] = g_lps[s];
            out = (s & 1) ^ 1;
        }
        d->a = q;
        wrp_mq_renorm_lps(d, wrp_mq_shift_count(g_qe[s]));
    } else {
        d->c -= q;
        if ((d->a & 0x80000000u) != 0) {
            return s & 1;
        }
        if (d->a < q) {
            d->st[cx] = g_lps[s];
            out = (s & 1) ^ 1;
        } else {
            d->st[cx] = g_mps[s];
            out = s & 1;
        }
        wrp_mq_renorm_mps(d);
    }
    return out;
}

static int
wrp_be16(const unsigned char *p)
{
    return ((int)p[0] << 8) | (int)p[1];
}

static int
wrp_size_ok(int w, int h)
{
    return w >= 1 && h >= 1 && w <= 4096 && h <= 8192;
}

static int
wrp_need(const unsigned char *in, long n, long p, long k)
{
    (void)in;
    return p >= 0 && k >= 0 && p <= n && k <= n - p;
}

void
wrp_pic_free(WrpPic *pic)
{
    if (pic == NULL) {
        return;
    }
    free(pic->pal);
    free(pic->pix);
    memset(pic, 0, sizeof(*pic));
}

static int
wrp_decode_ab8(const unsigned char *in, long n, WrpPic *pic)
{
    int w, h, nc, kind, length, dist;
    long p, i, total, k;
    unsigned char *pix, *pal;

    if (n < 10 || in[0] != 'A' || in[1] != 'B' || in[2] != '8' || in[3] != '1') {
        return -1;
    }
    w = wrp_be16(in + 4);
    h = wrp_be16(in + 6);
    nc = (int)in[8] + 1;
    if (!wrp_size_ok(w, h) || nc < 1 || nc > 256 || !wrp_need(in, n, 9, 3L * nc)) {
        return -1;
    }
    total = (long)w * (long)h;
    pix = (unsigned char *)malloc((size_t)total);
    pal = (unsigned char *)malloc((size_t)nc * 3);
    if (pix == NULL || pal == NULL) {
        free(pix);
        free(pal);
        return -1;
    }
    memmove(pal, in + 9, (size_t)nc * 3);
    p = 9 + 3L * nc;
    i = 0;
    while (i < total) {
        int c;

        if (!wrp_need(in, n, p, 1)) {
            free(pix);
            free(pal);
            return -1;
        }
        c = in[p++];
        kind = 0;
        length = 0;
        dist = 0;
        switch (c >> 6) {
        case 0:
            kind = 0;
            length = (c & 63) + 1;
            break;
        case 1:
            kind = 1;
            length = (c & 63) + 1;
            if ((c & 63) == 63) {
                if (!wrp_need(in, n, p, 2)) {
                    free(pix);
                    free(pal);
                    return -1;
                }
                length = 64 + ((int)in[p] << 8) + (int)in[p + 1];
                p += 2;
            }
            break;
        case 2:
            kind = 2;
            length = (c & 63) + 1;
            if ((c & 63) == 63) {
                if (!wrp_need(in, n, p, 2)) {
                    free(pix);
                    free(pal);
                    return -1;
                }
                length = 64 + ((int)in[p] << 8) + (int)in[p + 1];
                p += 2;
            }
            break;
        default:
            if ((c & 0x20) == 0) {
                if (!wrp_need(in, n, p, 1)) {
                    free(pix);
                    free(pal);
                    return -1;
                }
                kind = 3;
                length = (c & 31) + 2;
                dist = (int)in[p] + 1;
                p++;
            } else {
                if (!wrp_need(in, n, p, 2)) {
                    free(pix);
                    free(pal);
                    return -1;
                }
                kind = 4;
                length = (c & 31) + 3;
                dist = ((int)in[p] << 8) + (int)in[p + 1] + 1;
                p += 2;
                if ((c & 31) == 31) {
                    if (!wrp_need(in, n, p, 1)) {
                        free(pix);
                        free(pal);
                        return -1;
                    }
                    length = 34 + (int)in[p];
                    p++;
                }
            }
            break;
        }
        if (length < 1 || i > total - length) {
            free(pix);
            free(pal);
            return -1;
        }
        if (kind == 0) {
            if (!wrp_need(in, n, p, length)) {
                free(pix);
                free(pal);
                return -1;
            }
            memmove(pix + i, in + p, (size_t)length);
            p += length;
        } else if (kind == 1) {
            unsigned char b;

            if (i == 0) {
                free(pix);
                free(pal);
                return -1;
            }
            b = pix[i - 1];
            for (k = 0; k < length; k++) {
                pix[i + k] = b;
            }
        } else if (kind == 2) {
            if (i < w) {
                free(pix);
                free(pal);
                return -1;
            }
            for (k = 0; k < length; k++) {
                pix[i + k] = pix[i - w + k];
            }
        } else {
            if (dist < 1 || dist > i) {
                free(pix);
                free(pal);
                return -1;
            }
            for (k = 0; k < length; k++) {
                pix[i + k] = pix[i - dist + k];
            }
        }
        i += length;
    }
    pic->w = w;
    pic->h = h;
    pic->kind = WRP_PIC_INDEX;
    pic->colors = nc;
    pic->pal = pal;
    pic->pix = pix;
    return 0;
}

static int
wrp_decode_abm(const unsigned char *in, long n, WrpPic *pic)
{
    int w, h, bpl, kind, length, dist;
    long p, i, total, k;
    unsigned char *bits;

    if (n < 10 || in[0] != 'A' || in[1] != 'B' || in[2] != 'M' || in[3] != '1'
        || in[8] != 1) {
        return -1;
    }
    w = wrp_be16(in + 4);
    h = wrp_be16(in + 6);
    if (!wrp_size_ok(w, h)) {
        return -1;
    }
    bpl = (w + 7) / 8;
    total = (long)bpl * (long)h;
    bits = (unsigned char *)malloc((size_t)total);
    if (bits == NULL) {
        return -1;
    }
    memset(bits, 0, (size_t)total);
    p = 10;
    i = 0;
    while (i < total) {
        int c;

        if (!wrp_need(in, n, p, 1)) {
            free(bits);
            return -1;
        }
        c = in[p++];
        kind = 0;
        length = 0;
        dist = 0;
        switch (c >> 6) {
        case 0:
            kind = 0;
            length = (c & 63) + 1;
            break;
        case 1:
            kind = 1;
            length = (c & 63) + 1;
            break;
        case 2:
            kind = 2;
            length = (c & 63) + 1;
            break;
        default:
            if ((c & 0x20) == 0) {
                if (!wrp_need(in, n, p, 1)) {
                    free(bits);
                    return -1;
                }
                kind = 3;
                length = (c & 31) + 2;
                dist = (int)in[p] + 1;
                p++;
            } else {
                if (!wrp_need(in, n, p, 2)) {
                    free(bits);
                    return -1;
                }
                kind = 4;
                length = (c & 31) + 3;
                dist = ((int)in[p] << 8) + (int)in[p + 1] + 1;
                p += 2;
            }
            break;
        }
        if (length < 1 || i > total - length) {
            free(bits);
            return -1;
        }
        if (kind == 0) {
            if (!wrp_need(in, n, p, length)) {
                free(bits);
                return -1;
            }
            memmove(bits + i, in + p, (size_t)length);
            p += length;
        } else if (kind == 1) {
            for (k = 0; k < length; k++) {
                bits[i + k] = 0;
            }
        } else if (kind == 2) {
            if (i < bpl) {
                free(bits);
                return -1;
            }
            for (k = 0; k < length; k++) {
                bits[i + k] = bits[i - bpl + k];
            }
        } else {
            if (dist < 1 || dist > i) {
                free(bits);
                return -1;
            }
            for (k = 0; k < length; k++) {
                bits[i + k] = bits[i - dist + k];
            }
        }
        i += length;
    }
    pic->w = w;
    pic->h = h;
    pic->kind = WRP_PIC_BITS;
    pic->colors = 2;
    pic->pix = bits;
    return 0;
}

static int
wrp_px_at(const unsigned char *row, int w, int x)
{
    if (row == NULL || x < 0 || x >= w) {
        return 0;
    }
    return (row[x >> 3] >> (7 - (x & 7))) & 1;
}

static int
wrp_pix_ctx(const unsigned char *cur, const unsigned char *up, const unsigned char *up2,
            int w, int x)
{
    int c, i, k;

    c = 0;
    for (i = 0; i < 4; i++) {
        c |= wrp_px_at(cur, w, x - 1 - i) << i;
    }
    for (k = 0; k < 5; k++) {
        c |= wrp_px_at(up, w, x - 2 + k) << (4 + 2 * k);
        c |= wrp_px_at(up2, w, x - 2 + k) << (5 + 2 * k);
    }
    return c;
}

static int
wrp_decode_abm3(const unsigned char *in, long n, WrpPic *pic)
{
    int w, h, bpl, y, prev, xb, x;
    unsigned char *bits, *zero, *fa, *fc, *up, *up2, *swap;
    WrpMqDec d;

    if (n < 10 || in[0] != 'A' || in[1] != 'B' || in[2] != 'M' || in[3] != '3'
        || in[8] != 1) {
        return -1;
    }
    w = wrp_be16(in + 4);
    h = wrp_be16(in + 6);
    if (!wrp_size_ok(w, h)) {
        return -1;
    }
    bpl = (w + 7) / 8;
    bits = (unsigned char *)calloc((size_t)bpl * (size_t)h, 1);
    zero = (unsigned char *)calloc((size_t)bpl, 1);
    fa = (unsigned char *)malloc((size_t)bpl + 2);
    fc = (unsigned char *)malloc((size_t)bpl + 2);
    d.st = (unsigned char *)calloc(ABM3_NCTX, 1);
    if (bits == NULL || zero == NULL || fa == NULL || fc == NULL || d.st == NULL) {
        free(bits);
        free(zero);
        free(fa);
        free(fc);
        free(d.st);
        return -1;
    }
    wrp_mq_init();
    memset(fa, 1, (size_t)bpl + 2);
    memset(fc, 1, (size_t)bpl + 2);
    for (x = ABM3_BYTE; x < ABM3_NCTX; x++) {
        d.st[x] = 1;
    }
    d.in = in + 10;
    d.len = n - 10;
    d.pos = 0;
    d.a = 0x80000000u;
    d.c = 0;
    d.end = 0;
    for (x = 0; x < 3; x++) {
        d.c = (d.c << 8) | wrp_mq_next(&d);
    }
    d.c <<= 8;
    d.ct = 8;
    d.end = 0;
    up = zero;
    up2 = zero;
    prev = 1;
    for (y = 0; y < h; y++) {
        unsigned char *cur;
        int same, white, bit, cx;

        cur = bits + (long)y * bpl;
        same = wrp_mq_bit(&d, ABM3_ROW + prev);
        prev = same;
        if (same == 1) {
            memmove(cur, up, (size_t)bpl);
            for (xb = 1; xb <= bpl; xb++) {
                fa[xb] = 1;
            }
        } else {
            white = wrp_mq_bit(&d, ABM3_WHITE);
            if (white == 1) {
                for (xb = 1; xb <= bpl; xb++) {
                    fa[xb] = 0;
                }
            } else {
                bit = 1;
                for (xb = 0; xb < bpl; xb++) {
                    cx = bit | ((int)fa[xb] << 2) | ((int)fa[xb + 1] << 3)
                         | ((int)fa[xb + 2] << 4);
                    if (up[xb] == 0) {
                        cx |= 2;
                    }
                    bit = wrp_mq_bit(&d, ABM3_BYTE + cx);
                    fc[xb + 1] = (unsigned char)bit;
                    if (bit == 1) {
                        cur[xb] = up[xb];
                    }
                }
                for (xb = 0; xb < bpl; xb++) {
                    if (fc[xb + 1] == 1) {
                        continue;
                    }
                    for (x = xb * 8; x < xb * 8 + 8 && x < w; x++) {
                        if (wrp_mq_bit(&d, ABM3_PIX + wrp_pix_ctx(cur, up, up2, w, x))
                            == 1) {
                            cur[xb] = (unsigned char)(cur[xb] | (0x80 >> (x & 7)));
                        }
                    }
                }
                swap = fa;
                fa = fc;
                fc = swap;
            }
        }
        if (y == 0 && same == 1) {
            up = zero;
        } else {
            up2 = up;
            up = cur;
        }
        if (d.end > 1) {
            free(bits);
            free(zero);
            free(fa);
            free(fc);
            free(d.st);
            return -1;
        }
    }
    free(zero);
    free(fa);
    free(fc);
    free(d.st);
    pic->w = w;
    pic->h = h;
    pic->kind = WRP_PIC_BITS;
    pic->colors = 2;
    pic->pix = bits;
    return 0;
}

int
wrp_decode_picture(const unsigned char *in, long n, WrpPic *pic)
{
    int rc;

    if (pic == NULL) {
        return -1;
    }
    memset(pic, 0, sizeof(*pic));
    if (in == NULL || n < 10) {
        return -1;
    }
    if (in[0] == 'A' && in[1] == 'B' && in[2] == '8') {
        rc = wrp_decode_ab8(in, n, pic);
    } else if (in[0] == 'A' && in[1] == 'B' && in[2] == 'M' && in[3] == '3') {
        rc = wrp_decode_abm3(in, n, pic);
    } else if (in[0] == 'A' && in[1] == 'B' && in[2] == 'M') {
        rc = wrp_decode_abm(in, n, pic);
    } else {
        rc = -1;
    }
    if (rc != 0) {
        wrp_pic_free(pic);
    }
    return rc;
}
