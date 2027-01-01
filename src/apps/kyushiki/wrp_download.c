#include <string.h>

#include "apps/kyushiki/wrp_proto.h"
#include "fs/fs.h"
#include "shell/types.h"

static int
wrp_percent_byte(const char *s, int *out)
{
    int h, l;

    h = kyu_lower((unsigned char)s[0]);
    l = kyu_lower((unsigned char)s[1]);
    if (h >= 'a' && h <= 'f') {
        h = h - 'a' + 10;
    } else if (kyu_is_digit(h)) {
        h = h - '0';
    } else {
        return FINDER_FALSE;
    }
    if (l >= 'a' && l <= 'f') {
        l = l - 'a' + 10;
    } else if (kyu_is_digit(l)) {
        l = l - '0';
    } else {
        return FINDER_FALSE;
    }
    *out = (h << 4) | l;
    return FINDER_TRUE;
}

static void
wrp_percent_decode(const char *s, char *out, int n)
{
    int i, v;

    i = 0;
    if (out == NULL || n < 2) {
        return;
    }
    while (s != NULL && *s != '\0' && i < n - 1) {
        if (*s == '%' && s[1] != '\0' && s[2] != '\0' && wrp_percent_byte(s + 1, &v)) {
            out[i++] = (char)v;
            s += 3;
        } else if (*s == '+') {
            out[i++] = ' ';
            s++;
        } else {
            out[i++] = *s++;
        }
    }
    out[i] = '\0';
}

static const char *
wrp_find_token(const char *s, const char *token)
{
    int n;

    if (s == NULL) {
        return NULL;
    }
    n = (int)strlen(token);
    for (; *s != '\0'; s++) {
        int i;

        for (i = 0; i < n; i++) {
            if (kyu_lower((unsigned char)s[i]) != token[i]) {
                break;
            }
        }
        if (i == n) {
            return s + n;
        }
    }
    return NULL;
}

static void
wrp_unquote_token(const char *s, char *out, int n)
{
    int i, quote;

    i = 0;
    out[0] = '\0';
    if (s == NULL) {
        return;
    }
    while (*s == ' ' || *s == '\t') {
        s++;
    }
    quote = 0;
    if (*s == '"' || *s == '\'') {
        quote = *s++;
    }
    while (*s != '\0' && i < n - 1) {
        if (quote) {
            if (*s == quote) {
                break;
            }
            if (*s == '\\' && s[1] != '\0') {
                s++;
            }
        } else if (*s == ';' || *s == ' ' || *s == '\t') {
            break;
        }
        out[i++] = *s++;
    }
    out[i] = '\0';
}

void
wrp_disposition_name(const char *header, char *out, int n)
{
    const char *at;
    char token[FS_NAME_N], decoded[FS_NAME_N], leaf[FS_NAME_N];

    if (out == NULL || n < 2) {
        return;
    }
    out[0] = '\0';
    token[0] = '\0';
    at = wrp_find_token(header, "filename=");
    if (at != NULL && kyu_lower((unsigned char)at[0]) != '*') {
        wrp_unquote_token(at, token, (int)sizeof(token));
    }
    if (token[0] == '\0') {
        at = wrp_find_token(header, "filename*=");
        if (at != NULL) {
            const char *q1, *q2;

            q1 = strchr(at, '\'');
            q2 = q1 != NULL ? strchr(q1 + 1, '\'') : NULL;
            wrp_percent_decode(q2 != NULL ? q2 + 1 : at, decoded, (int)sizeof(decoded));
            kyu_copy_text(token, (int)sizeof(token), decoded);
        }
    }
    kyu_leaf_name(token, leaf, (int)sizeof(leaf));
    if (leaf[0] == '\0') {
        kyu_copy_text(out, n, "DOWNLOAD.BIN");
        return;
    }
    kyu_copy_text(out, n, leaf);
}
