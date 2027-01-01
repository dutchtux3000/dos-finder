#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "apps/kyushiki/wrp_proto.h"
#include "fs/fs.h"
#include "shell/types.h"

static const char *const g_type_label[WRP_TYPE_COUNT] = {"AB8", "ABM", "ABM3",
                                                         "GIF", "PNG", "JPEG"};

static const char *const g_type_token[WRP_TYPE_COUNT] = {"ab8", "abm", "abm3",
                                                         "gif", "png", "jpg"};

static const char *const g_type_accept[WRP_TYPE_COUNT] = {"image/x-ab8",  "image/x-abm",
                                                          "image/x-abm3", "image/gif",
                                                          "image/png",    "image/jpeg"};

static const char *const g_color_name[WRP_COLOR_COUNT] = {
    "2n",   "2d",   "2p",   "16n",  "16d",  "16p",
    "216n", "216d", "216p", "256n", "256d", "256p"};

static const char *const g_zoom_name[WRP_ZOOM_COUNT] = {"0.7", "0.8", "0.9", "1.0",
                                                        "1.1", "1.2", "1.3"};

static const char *const g_action_name[] = {"",       "Go",    "Back",      "Stop",
                                            "Reload", "Click", "Recapture", "Refresh"};

static int
wrp_is_alpha(int c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

static int
wrp_is_unreserved(int c)
{
    return wrp_is_alpha(c) || kyu_is_digit(c) || c == '-' || c == '.' || c == '_'
           || c == '~';
}

static int
wrp_is_printable(const char *s)
{
    int i;

    if (s == NULL) {
        return FINDER_FALSE;
    }
    for (i = 0; s[i] != '\0'; i++) {
        if ((unsigned char)s[i] < 32 || (unsigned char)s[i] > 126) {
            return FINDER_FALSE;
        }
    }
    return FINDER_TRUE;
}

static int
wrp_starts_ci(const char *s, const char *prefix)
{
    int i;

    if (s == NULL || prefix == NULL) {
        return FINDER_FALSE;
    }
    for (i = 0; prefix[i] != '\0'; i++) {
        if (kyu_lower((unsigned char)s[i]) != prefix[i]) {
            return FINDER_FALSE;
        }
    }
    return FINDER_TRUE;
}

static int
wrp_same_key(const char *key, const char *lit)
{
    return key != NULL && strcmp(key, lit) == 0;
}

static int
wrp_match_table(const char *value, const char *const *table, int count)
{
    int i;

    if (value == NULL) {
        return -1;
    }
    for (i = 0; i < count; i++) {
        const char *a, *b;

        a = value;
        b = table[i];
        while (*a != '\0' && *b != '\0' && kyu_lower((unsigned char)*a) == *b) {
            a++;
            b++;
        }
        if (*a == '\0' && *b == '\0') {
            return i;
        }
    }
    return -1;
}

static int
wrp_parse_span(const char *text, long lo, long hi, long *out)
{
    const char *s;
    char *end;
    long v;

    if (text == NULL || out == NULL) {
        return FINDER_FALSE;
    }
    s = text;
    while (*s == ' ' || *s == '\t') {
        s++;
    }
    if (!kyu_is_digit((unsigned char)*s)) {
        return FINDER_FALSE;
    }
    v = strtol(s, &end, 10);
    while (*end == ' ' || *end == '\t') {
        end++;
    }
    if (*end != '\0' || v < lo || v > hi) {
        return FINDER_FALSE;
    }
    *out = v;
    return FINDER_TRUE;
}

const char *
wrp_type_label(int type)
{
    if (type < 0 || type >= WRP_TYPE_COUNT) {
        return "";
    }
    return g_type_label[type];
}

const char *
wrp_type_token(int type)
{
    if (type < 0 || type >= WRP_TYPE_COUNT) {
        return "";
    }
    return g_type_token[type];
}

const char *
wrp_type_accept(int type)
{
    if (type < 0 || type >= WRP_TYPE_COUNT) {
        return "";
    }
    return g_type_accept[type];
}

const char *
wrp_capture_type(int type)
{
    if (type == WRP_TYPE_PNG) {
        return "png";
    }
    if (type == WRP_TYPE_JPEG) {
        return "jpg";
    }
    if (type < 0 || type >= WRP_TYPE_COUNT) {
        return "";
    }
    return "gif";
}

int
wrp_capture_colors(int type, int colors)
{
    if (type == WRP_TYPE_ABM || type == WRP_TYPE_ABM3) {
        return WRP_COLOR_2P;
    }
    if (colors < 0 || colors >= WRP_COLOR_COUNT) {
        return WRP_COLOR_16N;
    }
    return colors;
}

const char *
wrp_color_name(int colors)
{
    if (colors < 0 || colors >= WRP_COLOR_COUNT) {
        return "";
    }
    return g_color_name[colors];
}

const char *
wrp_zoom_name(int zoom)
{
    if (zoom < 0 || zoom >= WRP_ZOOM_COUNT) {
        return "";
    }
    return g_zoom_name[zoom];
}

const char *
wrp_action_name(int action)
{
    if (action < 0 || action > WRP_ACT_REFRESH) {
        return "";
    }
    return g_action_name[action];
}

int
wrp_type_is_jpeg(int type)
{
    return type == WRP_TYPE_JPEG;
}

int
wrp_colors_enabled(int type)
{
    return type == WRP_TYPE_GIF || type == WRP_TYPE_PNG || type == WRP_TYPE_AB8;
}

int
wrp_keys_allowed(int kb)
{
    return kb == WRP_KB_TEXT || kb == WRP_KB_PASSWORD;
}

void
wrp_settings_defaults(WrpSettings *s, int ncolors)
{
    if (s == NULL) {
        return;
    }
    memset(s, 0, sizeof(*s));
    s->type = ncolors > 2 ? WRP_TYPE_AB8 : WRP_TYPE_ABM;
    s->colors = ncolors < 256 ? WRP_COLOR_16N : WRP_COLOR_216N;
    s->zoom = WRP_ZOOM_10;
    s->quality = 75;
    s->refresh = 3;
}

int
wrp_refresh_ok(const char *text)
{
    long v;

    return wrp_parse_span(text, 0, 60, &v);
}

int
wrp_settings_apply_line(WrpSettings *s, const char *key, const char *value)
{
    long v;
    int id;

    if (s == NULL || key == NULL || key[0] == '\0') {
        return -1;
    }
    if (value == NULL) {
        value = "";
    }
    if (wrp_same_key(key, "host") || wrp_same_key(key, "download")) {
        if (!wrp_is_printable(value) || (int)strlen(value) >= KYU_HOST_N) {
            return -1;
        }
        if (wrp_same_key(key, "host")) {
            kyu_copy_text(s->host, KYU_HOST_N, value);
        } else {
            kyu_copy_text(s->download, KYU_HOST_N, value);
        }
        return 0;
    }
    if (wrp_same_key(key, "type")) {
        id = wrp_match_table(value, g_type_token, WRP_TYPE_COUNT);
        if (id < 0) {
            return -1;
        }
        s->type = id;
        return 0;
    }
    if (wrp_same_key(key, "colors")) {
        id = wrp_match_table(value, g_color_name, WRP_COLOR_COUNT);
        if (id < 0) {
            return -1;
        }
        s->colors = id;
        return 0;
    }
    if (wrp_same_key(key, "zoom")) {
        id = wrp_match_table(value, g_zoom_name, WRP_ZOOM_COUNT);
        if (id < 0) {
            return -1;
        }
        s->zoom = id;
        return 0;
    }
    if (wrp_same_key(key, "quality")) {
        if (!wrp_parse_span(value, 1, 100, &v)) {
            return -1;
        }
        s->quality = (int)v;
        return 0;
    }
    if (wrp_same_key(key, "refresh")) {
        if (!wrp_parse_span(value, 0, 60, &v)) {
            return -1;
        }
        s->refresh = (int)v;
        return 0;
    }
    return -1;
}

int
wrp_setting_format(const WrpSettings *s, const char *key, char *out, int n)
{
    if (s == NULL || out == NULL || n < 2 || key == NULL) {
        return -1;
    }
    out[0] = '\0';
    if (wrp_same_key(key, "host")) {
        kyu_copy_text(out, n, s->host);
        return 0;
    }
    if (wrp_same_key(key, "download")) {
        kyu_copy_text(out, n, s->download);
        return 0;
    }
    if (wrp_same_key(key, "type")) {
        kyu_copy_text(out, n, wrp_type_token(s->type));
        return 0;
    }
    if (wrp_same_key(key, "colors")) {
        kyu_copy_text(out, n, wrp_color_name(s->colors));
        return 0;
    }
    if (wrp_same_key(key, "zoom")) {
        kyu_copy_text(out, n, wrp_zoom_name(s->zoom));
        return 0;
    }
    if (wrp_same_key(key, "quality")) {
        snprintf(out, (size_t)n, "%d", s->quality);
        return 0;
    }
    if (wrp_same_key(key, "refresh")) {
        snprintf(out, (size_t)n, "%d", s->refresh);
        return 0;
    }
    return -1;
}

int
wrp_origin(const char *host, char *out, int n)
{
    const char *s, *end;
    char buf[KYU_HOST_N + 16];
    int https, len, at;

    if (host == NULL || out == NULL || n < 9) {
        return -1;
    }
    s = host;
    while (*s == ' ' || *s == '\t') {
        s++;
    }
    end = s + strlen(s);
    while (end > s && (end[-1] == ' ' || end[-1] == '\t')) {
        end--;
    }
    if (end == s) {
        return -1;
    }
    https = wrp_starts_ci(s, "https://");
    if (https || wrp_starts_ci(s, "http://")) {
        len = (int)(end - s);
        if (len <= 0 || len >= (int)sizeof(buf)) {
            return -1;
        }
        memmove(buf, s, (size_t)len);
        buf[len] = '\0';
    } else {
        len = (int)(end - s);
        if (len <= 0 || 7 + len >= (int)sizeof(buf)) {
            return -1;
        }
        memmove(buf, "http://", 7);
        memmove(buf + 7, s, (size_t)len);
        buf[7 + len] = '\0';
    }
    len = (int)strlen(buf);
    if (len > 0 && buf[len - 1] == '/') {
        buf[--len] = '\0';
    }
    at = wrp_starts_ci(buf, "https://") ? 8 : 7;
    if (!wrp_starts_ci(buf, "http://") && !wrp_starts_ci(buf, "https://")) {
        return -1;
    }
    if (buf[at] == '\0' || buf[at] == '/') {
        return -1;
    }
    if (len >= n) {
        return -1;
    }
    memmove(out, buf, (size_t)len + 1);
    (void)https;
    return 0;
}

static int
wrp_raw_add(char *out, int n, int *at, const char *s)
{
    int i;

    if (s == NULL) {
        s = "";
    }
    for (i = 0; s[i] != '\0'; i++) {
        if (*at + 1 >= n) {
            return -1;
        }
        out[(*at)++] = s[i];
    }
    out[*at] = '\0';
    return 0;
}

static int
wrp_enc_add(char *out, int n, int *at, const char *s)
{
    static const char hex[] = "0123456789ABCDEF";
    int i, c;

    if (s == NULL) {
        s = "";
    }
    for (i = 0; s[i] != '\0'; i++) {
        c = (unsigned char)s[i];
        if (wrp_is_unreserved(c)) {
            if (*at + 1 >= n) {
                return -1;
            }
            out[(*at)++] = (char)c;
        } else {
            if (*at + 3 >= n) {
                return -1;
            }
            out[(*at)++] = '%';
            out[(*at)++] = hex[(c >> 4) & 15];
            out[(*at)++] = hex[c & 15];
        }
    }
    out[*at] = '\0';
    return 0;
}

static int
wrp_add_pair(char *out, int n, int *at, int *first, const char *key, const char *val)
{
    if (!*first && wrp_raw_add(out, n, at, "&") != 0) {
        return -1;
    }
    *first = 0;
    if (wrp_raw_add(out, n, at, key) != 0 || wrp_raw_add(out, n, at, "=") != 0
        || wrp_enc_add(out, n, at, val) != 0) {
        return -1;
    }
    return 0;
}

int
wrp_keys_body(const char *text, char *out, int n)
{
    int at, first;

    if (text == NULL || text[0] == '\0' || out == NULL || n < 3) {
        return -1;
    }
    at = 0;
    first = 1;
    out[0] = '\0';
    if (wrp_add_pair(out, n, &at, &first, "k", text) != 0) {
        out[0] = '\0';
        return -1;
    }
    return 0;
}

int
wrp_page_query(char *out, int n, const char *url, const char *fn, int w, int h,
               const char *colors, const char *type, const char *zoom, int quality,
               int jpeg)
{
    char num[16];
    int at, first;

    if (out == NULL || n < 16) {
        return -1;
    }
    if (w < 1) {
        w = 1;
    }
    if (h < 1) {
        h = 1;
    }
    at = 0;
    first = 1;
    out[0] = '\0';
    if (url != NULL && url[0] != '\0') {
        if (wrp_add_pair(out, n, &at, &first, "url", url) != 0) {
            return -1;
        }
    }
    if (fn != NULL && fn[0] != '\0') {
        if (wrp_add_pair(out, n, &at, &first, "Fn", fn) != 0) {
            return -1;
        }
    }
    snprintf(num, sizeof(num), "%d", w);
    if (wrp_add_pair(out, n, &at, &first, "w", num) != 0) {
        return -1;
    }
    snprintf(num, sizeof(num), "%d", h);
    if (wrp_add_pair(out, n, &at, &first, "h", num) != 0) {
        return -1;
    }
    if (wrp_add_pair(out, n, &at, &first, "c", colors != NULL ? colors : "") != 0) {
        return -1;
    }
    if (wrp_add_pair(out, n, &at, &first, "t", type != NULL ? type : "") != 0) {
        return -1;
    }
    if (wrp_add_pair(out, n, &at, &first, "z", zoom != NULL ? zoom : "") != 0) {
        return -1;
    }
    if (jpeg) {
        snprintf(num, sizeof(num), "%d", quality);
        if (wrp_add_pair(out, n, &at, &first, "q", num) != 0) {
            return -1;
        }
    }
    if (wrp_add_pair(out, n, &at, &first, "m", "ismap") != 0) {
        return -1;
    }
    if (wrp_add_pair(out, n, &at, &first, "sl", "1") != 0) {
        return -1;
    }
    return 0;
}

int
wrp_request_url(const char *host, const char *query, char *out, int n)
{
    char origin[KYU_URL_N];
    int len, qlen;

    if (wrp_origin(host, origin, (int)sizeof(origin)) != 0 || out == NULL) {
        return -1;
    }
    if (query == NULL) {
        query = "";
    }
    len = (int)strlen(origin);
    qlen = (int)strlen(query);
    if (len + 2 + qlen >= n) {
        return -1;
    }
    memmove(out, origin, (size_t)len);
    out[len] = '/';
    out[len + 1] = '?';
    memmove(out + len + 2, query, (size_t)qlen + 1);
    return 0;
}

int
wrp_resolve(const char *host, const char *ref, char *out, int n)
{
    char origin[KYU_URL_N];
    const char *slash;
    int cut, rlen, olen;

    if (out == NULL || n < 9) {
        return -1;
    }
    if (ref == NULL) {
        ref = "";
    }
    if (wrp_starts_ci(ref, "http://") || wrp_starts_ci(ref, "https://")) {
        if ((int)strlen(ref) >= n) {
            return -1;
        }
        memmove(out, ref, strlen(ref) + 1);
        return 0;
    }
    if (wrp_origin(host, origin, (int)sizeof(origin)) != 0) {
        return -1;
    }
    if (ref[0] == '/') {
        slash = strstr(origin, "://");
        if (slash == NULL) {
            return -1;
        }
        slash += 3;
        while (*slash != '\0' && *slash != '/') {
            slash++;
        }
        cut = (int)(slash - origin);
        rlen = (int)strlen(ref);
        if (cut + rlen >= n) {
            return -1;
        }
        memmove(out, origin, (size_t)cut);
        memmove(out + cut, ref, (size_t)rlen + 1);
        return 0;
    }
    olen = (int)strlen(origin);
    rlen = (int)strlen(ref);
    if (rlen == 0) {
        if (olen >= n) {
            return -1;
        }
        memmove(out, origin, (size_t)olen + 1);
        return 0;
    }
    if (olen + 1 + rlen >= n) {
        return -1;
    }
    memmove(out, origin, (size_t)olen);
    out[olen] = '/';
    memmove(out + olen + 1, ref, (size_t)rlen + 1);
    return 0;
}

static int
wrp_join_query(const char *base, const char *query, char *out, int n)
{
    int len, qlen, has;

    len = (int)strlen(base);
    qlen = (int)strlen(query);
    has = strchr(base, '?') != NULL;
    if (len + 1 + qlen >= n) {
        return -1;
    }
    memmove(out, base, (size_t)len);
    out[len] = has ? '&' : '?';
    memmove(out + len + 1, query, (size_t)qlen + 1);
    return 0;
}

int
wrp_click_url(const char *host, const char *map, int x, int y, char *out, int n)
{
    char resolved[KYU_URL_N], query[32];

    if (map == NULL || map[0] == '\0') {
        return -1;
    }
    if (wrp_resolve(host, map, resolved, (int)sizeof(resolved)) != 0) {
        return -1;
    }
    snprintf(query, sizeof(query), "%d,%d", x, y);
    return wrp_join_query(resolved, query, out, n);
}

int
wrp_slice_url(const char *host, const char *img, int y, int h, char *out, int n)
{
    char resolved[KYU_URL_N], query[40];

    if (img == NULL || img[0] == '\0') {
        return -1;
    }
    if (h < 1) {
        h = 1;
    }
    if (y < 0) {
        y = 0;
    }
    if (wrp_resolve(host, img, resolved, (int)sizeof(resolved)) != 0) {
        return -1;
    }
    snprintf(query, sizeof(query), "y=%d&h=%d", y, h);
    return wrp_join_query(resolved, query, out, n);
}

static int
wrp_tag_is(const char *p, const char *end, const char *name)
{
    int i;

    for (i = 0; name[i] != '\0'; i++) {
        if (p + i >= end || kyu_lower((unsigned char)p[i]) != name[i]) {
            return FINDER_FALSE;
        }
    }
    p += i;
    if (p >= end) {
        return FINDER_TRUE;
    }
    return *p == ' ' || *p == '\t' || *p == '\n' || *p == '\r' || *p == '/';
}

static int
wrp_name_is(const char *name, const char *lit)
{
    int i;

    for (i = 0; lit[i] != '\0'; i++) {
        if (kyu_lower((unsigned char)name[i]) != lit[i]) {
            return FINDER_FALSE;
        }
    }
    return name[i] == '\0';
}

static int
wrp_entity_at(const char *p, const char *end, int *ch, int *used)
{
    int i, v, hex;

    if (p >= end || *p != '&') {
        return FINDER_FALSE;
    }
    if (p + 5 <= end && wrp_starts_ci(p, "&amp;")) {
        *ch = '&';
        *used = 5;
        return FINDER_TRUE;
    }
    if (p + 4 <= end && wrp_starts_ci(p, "&lt;")) {
        *ch = '<';
        *used = 4;
        return FINDER_TRUE;
    }
    if (p + 4 <= end && wrp_starts_ci(p, "&gt;")) {
        *ch = '>';
        *used = 4;
        return FINDER_TRUE;
    }
    if (p + 6 <= end && wrp_starts_ci(p, "&quot;")) {
        *ch = '"';
        *used = 6;
        return FINDER_TRUE;
    }
    if (p + 6 <= end && wrp_starts_ci(p, "&apos;")) {
        *ch = '\'';
        *used = 6;
        return FINDER_TRUE;
    }
    if (p + 3 >= end || p[1] != '#') {
        return FINDER_FALSE;
    }
    v = 0;
    i = 2;
    hex = p[2] == 'x' || p[2] == 'X';
    if (hex) {
        i = 3;
    }
    if (p + i >= end) {
        return FINDER_FALSE;
    }
    for (; p + i < end && p[i] != ';'; i++) {
        int d;

        d = kyu_lower((unsigned char)p[i]);
        if (hex && d >= 'a' && d <= 'f') {
            v = v * 16 + (d - 'a' + 10);
        } else if (kyu_is_digit(d)) {
            v = hex ? v * 16 + (d - '0') : v * 10 + (d - '0');
        } else {
            return FINDER_FALSE;
        }
        if (v > 255) {
            return FINDER_FALSE;
        }
    }
    if (p + i >= end || p[i] != ';' || i == (hex ? 3 : 2)) {
        return FINDER_FALSE;
    }
    *ch = v;
    *used = i + 1;
    return FINDER_TRUE;
}

static const char *
wrp_skip_ws(const char *p, const char *end)
{
    while (p < end && (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r')) {
        p++;
    }
    return p;
}

static int
wrp_take_value(const char **pp, const char *end, char *out, int n)
{
    const char *p;
    int i, quote, ch, used;

    p = wrp_skip_ws(*pp, end);
    i = 0;
    if (n < 2) {
        return FINDER_FALSE;
    }
    out[0] = '\0';
    if (p < end && (*p == '"' || *p == '\'')) {
        quote = *p++;
        while (p < end && *p != quote) {
            used = 1;
            ch = (unsigned char)*p;
            if (*p == '&' && wrp_entity_at(p, end, &ch, &used)) {
                p += used;
            } else {
                p++;
            }
            if (i < n - 1 && ch != 0) {
                out[i++] = (char)ch;
            }
        }
        if (p < end && *p == quote) {
            p++;
        }
    } else {
        while (p < end && *p != ' ' && *p != '\t' && *p != '\n' && *p != '\r'
               && *p != '>') {
            if (i < n - 1) {
                out[i++] = *p;
            }
            p++;
        }
    }
    out[i] = '\0';
    *pp = p;
    return FINDER_TRUE;
}

static int
wrp_next_attr(const char **pp, const char *end, char *name, int name_n, char *value,
              int value_n, int *boolean)
{
    const char *p;
    int i;

    p = wrp_skip_ws(*pp, end);
    if (p >= end || *p == '/' || *p == '>') {
        *pp = p;
        return FINDER_FALSE;
    }
    i = 0;
    while (p < end
           && (wrp_is_alpha((unsigned char)*p) || kyu_is_digit((unsigned char)*p)
               || *p == '-' || *p == '_' || *p == ':')) {
        if (i < name_n - 1) {
            name[i++] = *p;
        }
        p++;
    }
    name[i] = '\0';
    if (i == 0) {
        *pp = p + (p < end ? 1 : 0);
        return FINDER_FALSE;
    }
    p = wrp_skip_ws(p, end);
    *boolean = FINDER_TRUE;
    value[0] = '\0';
    if (p < end && *p == '=') {
        p++;
        *boolean = FINDER_FALSE;
        if (!wrp_take_value(&p, end, value, value_n)) {
            *pp = p;
            return FINDER_FALSE;
        }
    }
    *pp = p;
    return FINDER_TRUE;
}

static int
wrp_parse_height(const char *text)
{
    long v;

    if (!wrp_parse_span(text, 0, 1000000L, &v)) {
        return 0;
    }
    return (int)v;
}

static void
wrp_read_anchor(const char *p, const char *end, WrpPage *page)
{
    char name[32], value[KYU_URL_N];
    int boolean;

    if (page->map[0] != '\0') {
        return;
    }
    while (wrp_next_attr(&p, end, name, (int)sizeof(name), value, (int)sizeof(value),
                         &boolean)) {
        if (!wrp_name_is(name, "href")) {
            continue;
        }
        if (strstr(value, "/map/") != NULL || wrp_starts_ci(value, "map/")) {
            kyu_copy_text(page->map, KYU_URL_N, value);
            return;
        }
    }
}

static int
wrp_starts_lit(const char *s, const char *lit)
{
    int i;

    for (i = 0; lit[i] != '\0'; i++) {
        if (kyu_lower((unsigned char)s[i]) != lit[i]) {
            return FINDER_FALSE;
        }
    }
    return FINDER_TRUE;
}

/* WRP writes the landed page as "Url: https://example.com/, Size: ...". */
static void
wrp_landed_from_alt(const char *alt, char *out, int n)
{
    const char *p, *end, *s, *t;
    int i;

    if (out == NULL || n < 2) {
        return;
    }
    out[0] = '\0';
    if (alt == NULL || !wrp_starts_lit(alt, "url:")) {
        return;
    }
    p = alt + 4;
    while (*p == ' ' || *p == '\t') {
        p++;
    }
    end = p + strlen(p);
    for (s = p; *s != '\0'; s++) {
        if (*s != ',') {
            continue;
        }
        t = s + 1;
        while (*t == ' ' || *t == '\t') {
            t++;
        }
        if (wrp_starts_lit(t, "size")) {
            end = s;
            break;
        }
    }
    i = 0;
    while (p < end && i < n - 1) {
        out[i++] = *p++;
    }
    while (i > 0 && (out[i - 1] == ' ' || out[i - 1] == '\t')) {
        i--;
    }
    out[i] = '\0';
}

static void
wrp_read_img(const char *p, const char *end, WrpPage *page)
{
    char name[32], value[KYU_URL_N + 80], src[KYU_URL_N], height[32];
    char alt[KYU_URL_N + 80], landed[KYU_URL_N + 1];
    int boolean, ismap;

    if (page->img[0] != '\0') {
        return;
    }
    src[0] = '\0';
    height[0] = '\0';
    alt[0] = '\0';
    ismap = FINDER_FALSE;
    while (wrp_next_attr(&p, end, name, (int)sizeof(name), value, (int)sizeof(value),
                         &boolean)) {
        if (wrp_name_is(name, "ismap")) {
            ismap = FINDER_TRUE;
        } else if (wrp_name_is(name, "src") && src[0] == '\0') {
            kyu_copy_text(src, KYU_URL_N, value);
        } else if (wrp_name_is(name, "height") && height[0] == '\0') {
            kyu_copy_text(height, (int)sizeof(height), value);
        } else if (wrp_name_is(name, "alt") && alt[0] == '\0') {
            kyu_copy_text(alt, (int)sizeof(alt), value);
        }
    }
    if (!ismap || src[0] == '\0') {
        return;
    }
    kyu_copy_text(page->img, KYU_URL_N, src);
    page->total_h = height[0] != '\0' ? wrp_parse_height(height) : 0;
    if (page->landed[0] == '\0') {
        wrp_landed_from_alt(alt, landed, sizeof(landed));
        page->url_clipped = strlen(landed) >= KYU_URL_N;
        kyu_copy_text(page->landed, KYU_URL_N, landed);
    }
}

static void
wrp_read_input(const char *p, const char *end, WrpPage *page)
{
    char name[32], value[KYU_URL_N + 1];
    char in_type[32], in_name[32], in_value[KYU_URL_N + 1];
    int boolean;

    in_type[0] = '\0';
    in_name[0] = '\0';
    in_value[0] = '\0';
    while (wrp_next_attr(&p, end, name, (int)sizeof(name), value, (int)sizeof(value),
                         &boolean)) {
        if (wrp_name_is(name, "type") && in_type[0] == '\0') {
            kyu_copy_text(in_type, (int)sizeof(in_type), value);
        } else if (wrp_name_is(name, "name") && in_name[0] == '\0') {
            kyu_copy_text(in_name, (int)sizeof(in_name), value);
        } else if (wrp_name_is(name, "value") && in_value[0] == '\0') {
            kyu_copy_text(in_value, sizeof(in_value), value);
        }
    }
    /* The address is a visible text field on current WRP, or a hidden field. */
    if (wrp_name_is(in_name, "url") && in_value[0] != '\0') {
        page->url_clipped = strlen(in_value) >= KYU_URL_N;
        kyu_copy_text(page->landed, KYU_URL_N, in_value);
    }
    if (!wrp_name_is(in_type, "hidden")) {
        return;
    }
    if (wrp_name_is(in_name, "kb") && page->kb == WRP_KB_NONE) {
        if (wrp_name_is(in_value, "text")) {
            page->kb = WRP_KB_TEXT;
        } else if (wrp_name_is(in_value, "password")) {
            page->kb = WRP_KB_PASSWORD;
        }
    }
}

void
wrp_parse_page(const char *html, long n, WrpPage *page)
{
    const char *p, *end, *tag;

    if (page == NULL) {
        return;
    }
    memset(page, 0, sizeof(*page));
    page->kb = WRP_KB_NONE;
    if (html == NULL || n <= 0) {
        return;
    }
    p = html;
    end = html + n;
    while (p < end) {
        if (*p != '<') {
            p++;
            continue;
        }
        p++;
        if (p < end && *p == '!') {
            if (p + 2 < end && p[1] == '-' && p[2] == '-') {
                p += 3;
                while (p + 2 < end && !(p[0] == '-' && p[1] == '-' && p[2] == '>')) {
                    p++;
                }
            }
            while (p < end && *p != '>') {
                p++;
            }
            continue;
        }
        if (p < end && (*p == '/' || *p == '?')) {
            while (p < end && *p != '>') {
                p++;
            }
            continue;
        }
        tag = p;
        while (p < end && *p != '>') {
            p++;
        }
        if (wrp_tag_is(tag, p, "a")) {
            wrp_read_anchor(tag, p, page);
        } else if (wrp_tag_is(tag, p, "img")) {
            wrp_read_img(tag, p, page);
        } else if (wrp_tag_is(tag, p, "input")) {
            wrp_read_input(tag, p, page);
        }
        if (p < end && *p == '>') {
            p++;
        }
    }
    page->ok = page->map[0] != '\0' && page->img[0] != '\0';
}

void
wrp_stats_clear(WrpStats *st)
{
    if (st == NULL) {
        return;
    }
    memset(st, 0, sizeof(*st));
    st->image_bytes = -1;
}

void
wrp_stats_begin(WrpStats *st, const char *host, int action, const char *url,
                const WrpSettings *set, int w, int h)
{
    int ready;

    if (st == NULL) {
        return;
    }
    ready = st->ready;
    wrp_stats_clear(st);
    st->ready = ready;
    kyu_copy_text(st->host, KYU_HOST_N, host);
    st->action = action;
    kyu_copy_text(st->url, KYU_URL_N, url);
    if (set != NULL) {
        st->type = set->type;
        st->colors = set->colors;
        st->zoom = set->zoom;
        st->quality = set->quality;
        st->refresh = set->refresh;
    }
    st->width = w;
    st->height = h;
}

void
wrp_stats_finish(WrpStats *st, const char *status, unsigned long ms,
                 const WrpPage *page, const char *format, long image_bytes)
{
    if (st == NULL) {
        return;
    }
    st->ready = FINDER_TRUE;
    kyu_copy_text(st->status, WRP_STAT_N, status != NULL ? status : "");
    st->time_ms = ms;
    st->image_bytes = image_bytes;
    kyu_copy_text(st->format, WRP_STAT_N, format != NULL ? format : "");
    if (page != NULL) {
        kyu_copy_text(st->page_url, KYU_URL_N, page->landed);
        st->page_h = page->total_h;
        kyu_copy_text(st->image, KYU_URL_N, page->img);
        st->kb = page->kb;
    }
}

int
wrp_stats_ready(const WrpStats *st)
{
    return st != NULL && st->ready;
}

static void
wrp_put_text(char *out, int n, const char *s)
{
    if (s == NULL || s[0] == '\0') {
        s = "-";
    }
    kyu_copy_text(out, n, s);
}

void
wrp_stats_text(const WrpStats *st, const char *row, char *out, int n)
{
    char buf[80];

    if (out == NULL || n < 2) {
        return;
    }
    out[0] = '\0';
    if (st == NULL || !st->ready || row == NULL) {
        wrp_put_text(out, n, "-");
        return;
    }
    if (wrp_same_key(row, "Host")) {
        wrp_put_text(out, n, st->host);
    } else if (wrp_same_key(row, "Action")) {
        wrp_put_text(out, n, wrp_action_name(st->action));
    } else if (wrp_same_key(row, "URL")) {
        wrp_put_text(out, n, st->url);
    } else if (wrp_same_key(row, "Status")) {
        wrp_put_text(out, n, st->status);
    } else if (wrp_same_key(row, "Time")) {
        if (st->time_ms < 1000) {
            snprintf(buf, sizeof(buf), "%lu ms", st->time_ms);
        } else {
            snprintf(buf, sizeof(buf), "%lu.%lu s", st->time_ms / 1000UL,
                     (st->time_ms % 1000UL) / 100UL);
        }
        wrp_put_text(out, n, buf);
    } else if (wrp_same_key(row, "Image type")) {
        wrp_put_text(out, n, wrp_type_label(st->type));
    } else if (wrp_same_key(row, "Colors")) {
        wrp_put_text(out, n, wrp_color_name(st->colors));
    } else if (wrp_same_key(row, "Zoom")) {
        wrp_put_text(out, n, wrp_zoom_name(st->zoom));
    } else if (wrp_same_key(row, "Width")) {
        snprintf(buf, sizeof(buf), "%d", st->width);
        wrp_put_text(out, n, buf);
    } else if (wrp_same_key(row, "Height")) {
        snprintf(buf, sizeof(buf), "%d", st->height);
        wrp_put_text(out, n, buf);
    } else if (wrp_same_key(row, "Mode")) {
        wrp_put_text(out, n, "ISMAP");
    } else if (wrp_same_key(row, "Slices")) {
        wrp_put_text(out, n, "Yes");
    } else if (wrp_same_key(row, "Typing refresh")) {
        if (st->refresh <= 0) {
            wrp_put_text(out, n, "Off");
        } else {
            snprintf(buf, sizeof(buf), "%d s", st->refresh);
            wrp_put_text(out, n, buf);
        }
    } else if (wrp_same_key(row, "Page URL")) {
        wrp_put_text(out, n, st->page_url);
    } else if (wrp_same_key(row, "Page height")) {
        if (st->page_url[0] == '\0' && st->image[0] == '\0' && st->page_h <= 0) {
            wrp_put_text(out, n, "-");
        } else {
            snprintf(buf, sizeof(buf), "%d", st->page_h);
            wrp_put_text(out, n, buf);
        }
    } else if (wrp_same_key(row, "Image")) {
        wrp_put_text(out, n, st->image);
    } else if (wrp_same_key(row, "Format")) {
        wrp_put_text(out, n, st->format);
    } else if (wrp_same_key(row, "Image size")) {
        if (st->image_bytes < 0) {
            wrp_put_text(out, n, "-");
        } else {
            fs_format_size((unsigned long)st->image_bytes, buf, (int)sizeof(buf));
            wrp_put_text(out, n, buf);
        }
    } else if (wrp_same_key(row, "Focus")) {
        if (st->kb == WRP_KB_TEXT) {
            wrp_put_text(out, n, "Text");
        } else if (st->kb == WRP_KB_PASSWORD) {
            wrp_put_text(out, n, "Password");
        } else {
            wrp_put_text(out, n, "None");
        }
    } else {
        wrp_put_text(out, n, "-");
    }
}
