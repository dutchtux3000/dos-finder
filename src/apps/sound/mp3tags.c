#include <limits.h>
#include <string.h>
#include "apps/sound/mp3tags.h"

#define ID3_TEXT_BYTES 512
#define ID3_FRAME_LIMIT 1024

static unsigned char
pc_char(unsigned long ch)
{
    static const unsigned short extended[] = {
        0x00c7, 0x00fc, 0x00e9, 0x00e2, 0x00e4, 0x00e0, 0x00e5, 0x00e7, 0x00ea, 0x00eb,
        0x00e8, 0x00ef, 0x00ee, 0x00ec, 0x00c4, 0x00c5, 0x00c9, 0x00e6, 0x00c6, 0x00f4,
        0x00f6, 0x00f2, 0x00fb, 0x00f9, 0x00ff, 0x00d6, 0x00dc, 0x00a2, 0x00a3, 0x00a5,
        0x20a7, 0x0192, 0x00e1, 0x00ed, 0x00f3, 0x00fa, 0x00f1, 0x00d1, 0x00aa, 0x00ba,
        0x00bf, 0x2310, 0x00ac, 0x00bd, 0x00bc, 0x00a1, 0x00ab, 0x00bb, 0x2591, 0x2592,
        0x2593, 0x2502, 0x2524, 0x2561, 0x2562, 0x2556, 0x2555, 0x2563, 0x2551, 0x2557,
        0x255d, 0x255c, 0x255b, 0x2510, 0x2514, 0x2534, 0x252c, 0x251c, 0x2500, 0x253c,
        0x255e, 0x255f, 0x255a, 0x2554, 0x2569, 0x2566, 0x2560, 0x2550, 0x256c, 0x2567,
        0x2568, 0x2564, 0x2565, 0x2559, 0x2558, 0x2552, 0x2553, 0x256b, 0x256a, 0x2518,
        0x250c, 0x2588, 0x2584, 0x258c, 0x2590, 0x2580, 0x03b1, 0x00df, 0x0393, 0x03c0,
        0x03a3, 0x03c3, 0x00b5, 0x03c4, 0x03a6, 0x0398, 0x03a9, 0x03b4, 0x221e, 0x03c6,
        0x03b5, 0x2229, 0x2261, 0x00b1, 0x2265, 0x2264, 0x2320, 0x2321, 0x00f7, 0x2248,
        0x00b0, 0x2219, 0x00b7, 0x221a, 0x207f, 0x00b2, 0x25a0,
    };
    size_t i;

    if (ch <= ' ' || (ch >= 0x7f && ch <= 0xa0)) {
        return ' ';
    }
    if (ch < 0x7f) {
        return (unsigned char)ch;
    }
    for (i = 0; i < sizeof(extended) / sizeof(extended[0]); i++) {
        if (extended[i] == ch) {
            return (unsigned char)(i + 128);
        }
    }
    return '?';
}

static unsigned long
utf8_char(const unsigned char **p, const unsigned char *end)
{
    unsigned long ch, min;
    unsigned char first;
    int count;

    first = *(*p)++;
    if (first < 0x80) {
        return first;
    }
    if (first >= 0xc2 && first <= 0xdf) {
        count = 1;
        min = 0x80;
        ch = first & 0x1f;
    } else if (first >= 0xe0 && first <= 0xef) {
        count = 2;
        min = 0x800;
        ch = first & 0x0f;
    } else if (first >= 0xf0 && first <= 0xf4) {
        count = 3;
        min = 0x10000;
        ch = first & 0x07;
    } else {
        return '?';
    }
    while (count-- > 0) {
        if (*p == end || (**p & 0xc0) != 0x80) {
            return '?';
        }
        ch = (ch << 6) | (*(*p)++ & 0x3f);
    }
    return ch >= min && ch <= 0x10ffff ? ch : '?';
}

static unsigned long
word(const unsigned char *p, int little)
{
    return little ? ((unsigned long)p[1] << 8) | p[0]
                  : ((unsigned long)p[0] << 8) | p[1];
}

static void
copy_text(char *dest, const unsigned char *p, size_t len, int encoding)
{
    const unsigned char *end;
    unsigned long ch;
    int little, n;

    end = p + len;
    little = 0;
    n = 0;
    if (encoding == 1) {
        if (len < 2 || (word(p, 0) != 0xfeff && word(p, 0) != 0xfffe)) {
            return;
        }
        little = word(p, 0) == 0xfffe;
        p += 2;
    }
    if (encoding < 0 || encoding > 3) {
        return;
    }
    while (p < end && n < MP3_TAG_TEXT_N - 1) {
        if (encoding == 3) {
            ch = utf8_char(&p, end);
        } else if (encoding != 0) {
            if (end - p < 2) {
                break;
            }
            ch = word(p, little);
            p += 2;
            if (ch >= 0xd800 && ch <= 0xdbff && end - p >= 2
                && word(p, little) >= 0xdc00 && word(p, little) <= 0xdfff) {
                p += 2;
            }
        } else {
            ch = *p++;
        }
        if (ch == 0) {
            break;
        }
        if (ch == 0xfeff) {
            continue;
        }
        ch = pc_char(ch);
        if (n > 0 || ch != ' ') {
            dest[n++] = (char)ch;
        }
    }
    while (n > 0 && dest[n - 1] == ' ') {
        n--;
    }
    dest[n] = '\0';
}

static long
tag_size(const unsigned char *p, int bytes, int syncsafe)
{
    unsigned long size;
    int i;

    size = 0;
    for (i = 0; i < bytes; i++) {
        if (syncsafe && (p[i] & 0x80)) {
            return -1;
        }
        size = (size << (syncsafe ? 7 : 8)) | p[i];
    }
    return size <= LONG_MAX ? (long)size : -1;
}

static char *
frame_text(const unsigned char *id, int version, Mp3Tags *tags)
{
    if (version == 2) {
        if (memcmp(id, "TT2", 3) == 0) return tags->title;
        if (memcmp(id, "TP1", 3) == 0) return tags->artist;
        if (memcmp(id, "TAL", 3) == 0) return tags->album;
    } else {
        if (memcmp(id, "TIT2", 4) == 0) return tags->title;
        if (memcmp(id, "TPE1", 4) == 0) return tags->artist;
        if (memcmp(id, "TALB", 4) == 0) return tags->album;
    }
    return NULL;
}

static void
read_frame_text(FILE *fp, long size, int unsync, char *dest)
{
    unsigned char text[ID3_TEXT_BYTES];
    size_t n, i, j;

    n = size < (long)sizeof(text) ? (size_t)size : sizeof(text);
    if (fread(text, 1, n, fp) != n) {
        return;
    }
    if (unsync) {
        j = 0;
        for (i = 0; i < n; i++) {
            text[j++] = text[i];
            if (text[i] == 0xff && i + 1 < n && text[i + 1] == 0) {
                i++;
            }
        }
        n = j;
    }
    copy_text(dest, text + 1, n - 1, text[0]);
}

static void
read_frames(FILE *fp, long end, int version, int flags, Mp3Tags *tags)
{
    unsigned char h[10];
    long pos, size;
    int count, id_len, header_len, format;
    char *dest;

    /* Older whole-tag unsynchronisation changes frame boundaries.
     * A compressed v2.2 tag likewise cannot be walked by offset. */
    if (version < 4 && ((flags & 0x80) || (version == 2 && (flags & 0x40)))) {
        return;
    }
    pos = 10;
    if (flags & 0x40) {
        if (end - pos < 4 || fread(h, 1, 4, fp) != 4) {
            return;
        }
        size = tag_size(h, 4, version == 4);
        if (size < 6 || size > end - pos - (version == 3 ? 4 : 0)) {
            return;
        }
        pos += size + (version == 3 ? 4 : 0);
    }
    id_len = version == 2 ? 3 : 4;
    header_len = version == 2 ? 6 : 10;
    for (count = 0; count < ID3_FRAME_LIMIT && end - pos >= header_len; count++) {
        if (fseek(fp, pos, SEEK_SET) != 0
            || fread(h, 1, (size_t)header_len, fp) != (size_t)header_len || h[0] == 0) {
            break;
        }
        pos += header_len;
        size = tag_size(h + id_len, id_len, version == 4);
        if (size <= 0 || size > end - pos) {
            break;
        }
        dest = frame_text(h, version, tags);
        format = version == 2 ? 0 : h[9];
        if (dest != NULL && dest[0] == '\0'
            && (format & (version == 4 ? 0xfd : 0xff)) == 0) {
            read_frame_text(fp, size, version == 4 && ((flags & 0x80) || (format & 2)),
                            dest);
            if (tags->title[0] && tags->artist[0] && tags->album[0]) {
                break;
            }
        }
        pos += size;
    }
}

long
mp3_read_tags(FILE *fp, long *end, Mp3Tags *tags)
{
    unsigned char h[128];
    long start, size, footer;
    int version;

    start = 0;
    if (*end >= 10 && fseek(fp, 0, SEEK_SET) == 0 && fread(h, 1, 10, fp) == 10
        && memcmp(h, "ID3", 3) == 0) {
        version = h[3];
        size = tag_size(h + 6, 4, 1);
        footer = version == 4 && (h[5] & 0x10) ? 10 : 0;
        if (version >= 2 && version <= 4 && size >= 0 && size <= *end - 10 - footer) {
            start = 10 + size + footer;
            read_frames(fp, 10 + size, version, h[5], tags);
        }
    }
    if (*end - start >= (long)sizeof(h)
        && fseek(fp, *end - (long)sizeof(h), SEEK_SET) == 0
        && fread(h, 1, sizeof(h), fp) == sizeof(h) && memcmp(h, "TAG", 3) == 0) {
        *end -= (long)sizeof(h);
        if (!tags->title[0]) {
            copy_text(tags->title, h + 3, 30, 0);
        }
        if (!tags->artist[0]) {
            copy_text(tags->artist, h + 33, 30, 0);
        }
        if (!tags->album[0]) {
            copy_text(tags->album, h + 63, 30, 0);
        }
    }
    return start;
}

unsigned long long
mp3_xing_samples(const unsigned char *frame, int len, unsigned char *toc)
{
    const unsigned char *tag;
    unsigned long frames;
    int mpeg1, mono, offset, flags, i;

    if (toc != NULL) {
        memset(toc, 0, MP3_XING_TOC_N);
    }
    if (len < 4) {
        return 0;
    }
    mpeg1 = (frame[1] & 0x18) == 0x18;
    mono = (frame[3] & 0xc0) == 0xc0;
    offset = 4 + (mpeg1 ? (mono ? 17 : 32) : (mono ? 9 : 17));
    if (len - offset < 12) {
        return 0;
    }
    tag = frame + offset;
    if (memcmp(tag, "Xing", 4) != 0 && memcmp(tag, "Info", 4) != 0) {
        return 0;
    }
    flags = tag[7];
    if (!(flags & 1)) {
        return 0;
    }
    frames = ((unsigned long)tag[8] << 24) | ((unsigned long)tag[9] << 16)
             | ((unsigned long)tag[10] << 8) | tag[11];
    offset += 12 + ((flags & 2) ? 4 : 0);
    if (toc != NULL && frames > 0 && (flags & 4) && len - offset >= MP3_XING_TOC_N) {
        for (i = 1; i < MP3_XING_TOC_N; i++) {
            if (frame[offset + i] < frame[offset + i - 1]) {
                break;
            }
        }
        if (i == MP3_XING_TOC_N) {
            memcpy(toc, frame + offset, MP3_XING_TOC_N);
        }
    }
    return frames * (mpeg1 ? 1152ull : 576ull);
}
