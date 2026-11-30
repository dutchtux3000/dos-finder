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
    for (p = s + 1; p < end && *p != ']' && *p != '[' && *p != '\n'; p++) { }
    if (p == s + 1 || end - p <= 2 || *p != ']' || p[1] != '(') return -1;
    target = p + 2;
    for (close = target; close < end && *close != ')' && *close != '\n'; close++) { }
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
        if (in->link < 0 && link_parts(p, in->end, in->resolve,
                                       &in->label_end, &in->after) >= 0) {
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
        if (*c == '\t' || *c == '\r' || *c == '\n') *c = ' ';
        *bold = in->bold;
        *link = in->link;
        return 1;
    }
    return 0;
}

static int
layout(const char *text, int width, HelpGlyph paint, void *ctx, int section, HelpLinkResolve resolve)
{
    const char *s, *end, *next, *q;
    MdInline in, look;
    char c, following;
    int x, y, kind, skip, other, bold, word, indent, count, found, gap;
    int link, look_bold, look_link, in_word;

    width = width / 8;
    if (width < 3) width = 3;
    y = 0;
    count = 0;
    found = -1;
    s = text;
    while (*s) {
        end = strchr(s, '\n');
        if (end == NULL) end = s + strlen(s);
        if (end == s || (end - s == 1 && *s == '\r')) {
            y += 16;
            s = *end ? end + 1 : end;
            continue;
        }
        skip = prefix(s, end, &kind);
        next = *end ? end + 1 : end;
        /* A soft newline in a paragraph is a space. */
        if (kind == 0) {
            while (*next && *next != '\n' && *next != '\r') {
                q = strchr(next, '\n');
                if (q == NULL) q = next + strlen(next);
                if (prefix(next, q, &other)) break;
                end = q;
                next = *end ? end + 1 : end;
            }
        }
        gap = kind == 1 ? 8 : (kind == 2 ? 6 : 0);
        y += gap;
        if (kind == 2 && count++ == section) found = y;
        indent = kind == 3 ? 2 : 0;
        x = indent;
        if (kind == 3 && paint) paint(ctx, 0, y, '\007', 0, kind, -1);
        in.p = s + skip;
        in.end = end;
        in.text = text;
        in.label_end = in.after = NULL;
        in.resolve = resolve;
        in.bold = 0;
        in.link = -1;
        in_word = 0;
        while (next_cell(&in, &c, &bold, &link)) {
            if (c == ' ') {
                in_word = 0;
                if (x > indent) {
                    if (link >= 0 && x < width && paint) paint(ctx, x * 8, y, ' ', bold, kind, link);
                    x++;
                }
                continue;
            }
            if (!in_word) {
                word = 1;
                look = in;
                while (next_cell(&look, &following, &look_bold, &look_link) && following != ' ') word++;
                if (x > indent && x + word > width) {
                    x = indent;
                    y += 16;
                }
                in_word = 1;
            }
            if (paint) paint(ctx, x * 8, y, c, bold || kind == 1 || kind == 2, kind, link);
            x++;
        }
        y += 16;
        s = next;
    }
    return section >= 0 ? (found < 0 ? 0 : found) : y;
}

int
help_markdown(const char *text, int width, HelpGlyph paint, void *ctx)
{
    return layout(text, width, paint, ctx, -1, NULL);
}

int
help_markdown_section(const char *text, int width, int section)
{
    return layout(text, width, NULL, NULL, section, NULL);
}

int
help_markdown_linked(const char *text, int width, HelpGlyph paint, void *ctx,
                      HelpLinkResolve resolve)
{
    return layout(text, width, paint, ctx, -1, resolve);
}

int
help_markdown_target(const char *text, int link, HelpLinkResolve resolve)
{
    const char *end, *label_end, *after;
    end = text + strlen(text);
    if (link < 0 || (size_t)link >= (size_t)(end - text)) return -1;
    return link_parts(text + link, end, resolve, &label_end, &after);
}
