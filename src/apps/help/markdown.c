#include <stddef.h>
#include <string.h>
#include "apps/help/markdown.h"

static int
prefix(const char *s, const char *end, int *kind)
{
    *kind = 0;
    if (end - s >= 2 && s[0] == '#' && s[1] == ' ') {
        *kind = 1;
        return 2;
    }
    if (end - s >= 3 && s[0] == '#' && s[1] == '#' && s[2] == ' ') {
        *kind = 2;
        return 3;
    }
    if (end - s >= 2 && s[0] == '-' && s[1] == ' ') {
        *kind = 3;
        return 2;
    }
    return 0;
}

static int
has_pair(const char *s, const char *end)
{
    for (; end - s >= 2; s++) {
        if (s[0] == '*' && s[1] == '*') return 1;
    }
    return 0;
}

static int
link_parts(const char *s, const char *end, HelpLinkResolve resolve,
           const char **label_end, const char **after)
{
    const char *p, *target, *close;
    int topic;

    if (resolve == NULL || s >= end || *s != '[') return -1;
    for (p = s + 1; p < end && *p != ']' && *p != '[' && *p != '\n'; p++) {
    }
    if (p == s + 1 || end - p <= 2 || *p != ']' || p[1] != '(') return -1;
    target = p + 2;
    for (close = target; close < end && *close != ')' && *close != '\n'; close++) {
    }
    if (close == end || *close != ')') return -1;
    topic = resolve(target, (int)(close - target));
    if (topic < 0) return -1;
    *label_end = p;
    *after = close + 1;
    return topic;
}

typedef struct {
    const char *p, *end, *text, *label_end, *after;
    HelpLinkResolve resolve;
    int bold, link;
} MdInline;

/* Produce visible cells while keeping formatting and link identity.
 * Copies of this small iterator measure a word without splitting its
 * punctuation or formatting boundaries. */
static int
next_cell(MdInline *in, char *c, int *bold, int *link)
{
    const char *p;
    while (in->p < in->end) {
        p = in->p;
        if (p == in->label_end) {
            in->p = in->after;
            in->label_end = in->after = NULL;
            in->link = -1;
            continue;
        }
        if (in->link < 0
            && link_parts(p, in->end, in->resolve, &in->label_end, &in->after) >= 0) {
            in->link = (int)(p - in->text);
            in->p++;
            continue;
        }
        if (in->end - p >= 2 && p[0] == '*' && p[1] == '*'
            && (in->bold || has_pair(p + 2, in->end))) {
            in->bold = !in->bold;
            in->p += 2;
            continue;
        }
        *c = *in->p++;
        if (*c == '\t' || *c == '\r' || *c == '\n') {
            *c = ' ';
        }
        *bold = in->bold;
        *link = in->link;
        return 1;
    }
    return 0;
}

enum { TABLE_HEADER = 4, TABLE_CELL };

static int
layout_inline(MdInline in, int width, int indent, int y, int kind, HelpGlyph paint,
              void *ctx)
{
    MdInline look;
    char c, following;
    int x, bold, word, link, look_bold, look_link, in_word, strong;

    x = indent;
    in_word = 0;
    strong = kind == 1 || kind == 2 || kind == TABLE_HEADER;
    while (next_cell(&in, &c, &bold, &link)) {
        if (c == ' ') {
            in_word = 0;
            if (x > indent) {
                if (link >= 0 && x < width && paint) {
                    paint(ctx, x * 8, y, ' ', bold, kind, link);
                }
                x++;
            }
            continue;
        }
        if (!in_word) {
            word = 1;
            look = in;
            while (next_cell(&look, &following, &look_bold, &look_link)
                   && following != ' ') {
                word++;
            }
            if (x > indent && x + word > width) {
                x = indent;
                y += 16;
            }
            in_word = 1;
        }
        if (kind >= TABLE_HEADER && x == width) {
            x = indent;
            y += 16;
        }
        if (paint) {
            paint(ctx, x * 8, y, c, bold || strong, kind, link);
        }
        x++;
    }
    return y + 16;
}

static const char *
line_end(const char *s)
{
    const char *end;

    end = strchr(s, '\n');
    return end != NULL ? end : s + strlen(s);
}

/* Tables use a pipe-delimited pair of cells. Preserve other lines literally. */
static const char *
table_row(const char *s, const char *end, const char **last_pipe)
{
    const char *mid;

    while (end > s && (end[-1] == '\r' || end[-1] == ' ' || end[-1] == '\t')) {
        end--;
    }
    if (end - s < 3 || *s != '|' || end[-1] != '|') return NULL;
    mid = memchr(s + 1, '|', (size_t)(end - s - 2));
    if (mid == NULL || memchr(mid + 1, '|', (size_t)(end - mid - 2))) return NULL;
    *last_pipe = end - 1;
    return mid;
}

static int
table_dashes(const char *s, const char *end)
{
    const char *start;

    while (s < end && (*s == ' ' || *s == '\t')) {
        s++;
    }
    start = s;
    while (s < end && *s == '-') {
        s++;
    }
    if (s - start < 3) return 0;
    while (s < end && (*s == ' ' || *s == '\t')) {
        s++;
    }
    return s == end;
}

static const char *
table_body(const char *line, const char *end)
{
    const char *last, *mid, *s;

    if (*end == '\0' || table_row(line, end, &last) == NULL) return NULL;
    s = end + 1;
    end = line_end(s);
    mid = table_row(s, end, &last);
    if (mid == NULL || !table_dashes(s + 1, mid) || !table_dashes(mid + 1, last)) {
        return NULL;
    }
    return *end ? end + 1 : end;
}

static int
layout_table_row(MdInline in, const char *mid, const char *last, int width, int y,
                 int kind, HelpGlyph paint, HelpRow row, void *ctx)
{
    int left, left_end, right_end, bottom, header;

    if (width < 8) {
        width = 8;
    }
    left = width * 2 / 5;
    if (left > 24) {
        left = 24;
    }
    /* Leave one character of padding on each side of both cells. */
    in.p++;
    in.end = mid;
    left_end = layout_inline(in, left + 1, 1, y + 3, kind, paint, ctx);
    in.p = mid + 1;
    in.end = last;
    right_end = layout_inline(in, width - 1, left + 3, y + 3, kind, paint, ctx);
    header = kind == TABLE_HEADER;
    bottom = (left_end > right_end ? left_end : right_end) + 2 + header;
    if (row) {
        row(ctx, y, bottom, (left + 2) * 8, width * 8 - 1, header);
    }
    return bottom;
}

static int
layout(const char *text, int width, HelpGlyph paint, HelpRow row, void *ctx,
       int section, HelpLinkResolve resolve)
{
    const char *s, *end, *next, *q, *body, *mid, *last;
    MdInline in;
    int y, kind, skip, other, indent, count, found;

    width = width / 8;
    if (width < 3) {
        width = 3;
    }
    y = 0;
    count = 0;
    found = -1;
    s = text;
    in.text = text;
    in.label_end = in.after = NULL;
    in.resolve = resolve;
    in.bold = 0;
    in.link = -1;
    while (*s) {
        end = line_end(s);
        if (end == s || (end - s == 1 && *s == '\r')) {
            y += 16;
            s = *end ? end + 1 : end;
            continue;
        }
        body = *s == '|' ? table_body(s, end) : NULL;
        if (body != NULL) {
            mid = table_row(s, end, &last);
            in.p = s;
            y = layout_table_row(in, mid, last, width, y, TABLE_HEADER, paint, row,
                                 ctx);
            s = body;
            while (*s == '|') {
                end = line_end(s);
                mid = table_row(s, end, &last);
                if (mid == NULL || table_body(s, end) != NULL) break;
                in.p = s;
                y = layout_table_row(in, mid, last, width, y, TABLE_CELL, paint, row,
                                     ctx);
                s = *end ? end + 1 : end;
            }
            y++; /* Final bottom border. */
            continue;
        }
        skip = prefix(s, end, &kind);
        next = *end ? end + 1 : end;
        /* A soft newline in a paragraph is a space. */
        if (kind == 0) {
            while (*next && *next != '\n' && *next != '\r') {
                q = line_end(next);
                if (prefix(next, q, &other) || (*next == '|' && table_body(next, q))) {
                    break;
                }
                end = q;
                next = *end ? end + 1 : end;
            }
        }
        y += kind == 1 ? 8 : (kind == 2 ? 6 : 0);
        if (kind == 2 && count++ == section) {
            found = y;
        }
        indent = kind == 3 ? 2 : 0;
        if (kind == 3 && paint) {
            paint(ctx, 0, y, '\007', 0, kind, -1);
        }
        in.p = s + skip;
        in.end = end;
        y = layout_inline(in, width, indent, y, kind, paint, ctx);
        s = next;
    }
    return section >= 0 ? (found < 0 ? 0 : found) : y;
}

int
help_markdown(const char *text, int width, HelpGlyph paint, void *ctx)
{
    return layout(text, width, paint, NULL, ctx, -1, NULL);
}

int
help_markdown_section(const char *text, int width, int section)
{
    return layout(text, width, NULL, NULL, NULL, section, NULL);
}

int
help_markdown_linked(const char *text, int width, HelpGlyph paint, void *ctx,
                     HelpLinkResolve resolve)
{
    return layout(text, width, paint, NULL, ctx, -1, resolve);
}

int
help_markdown_draw(const char *text, int width, HelpGlyph paint, HelpRow row, void *ctx,
                   HelpLinkResolve resolve)
{
    return layout(text, width, paint, row, ctx, -1, resolve);
}

int
help_markdown_target(const char *text, int link, HelpLinkResolve resolve)
{
    const char *end, *label_end, *after;
    end = text + strlen(text);
    if (link < 0 || (size_t)link >= (size_t)(end - text)) return -1;
    return link_parts(text + link, end, resolve, &label_end, &after);
}
