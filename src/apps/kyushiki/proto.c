#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "apps/kyushiki/kyu_proto.h"
#include "fs/fs.h"
#include "platform/plat.h"
#include "shell/types.h"

static const char *const g_type_label[KYU_TYPE_COUNT] = {"AB8", "ABM", "ABM3",
                                                         "GIF", "PNG", "JPEG"};

static const char *const g_type_token[KYU_TYPE_COUNT] = {"ab8", "abm", "abm3",
                                                         "gif", "png", "jpg"};

static const char *const g_type_accept[KYU_TYPE_COUNT] = {"image/x-ab8",  "image/x-abm",
                                                          "image/x-abm3", "image/gif",
                                                          "image/png",    "image/jpeg"};

static const char *const g_color_name[KYU_COLOR_COUNT] = {"2p",  "2d",   "2n",  "16d",
                                                          "16n", "216n", "256d"};

static const char *const g_zoom_name[KYU_ZOOM_COUNT] = {"0.7", "0.8", "0.9", "1.0",
                                                        "1.1", "1.2", "1.3"};

static const char *const g_action_name[] = {"",       "Go",    "Back",      "Stop",
                                            "Reload", "Click", "Recapture", "Refresh"};

static int
is_digit(int c)
{
    return c >= '0' && c <= '9';
}

static int
is_alpha(int c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

static int
lower(int c)
{
    if (c >= 'A' && c <= 'Z') {
        return c + ('a' - 'A');
    }
    return c;
}

static int
is_unreserved(int c)
{
    return is_alpha(c) || is_digit(c) || c == '-' || c == '.' || c == '_' || c == '~';
}

static int
is_printable(const char *s)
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
starts_ci(const char *s, const char *prefix)
{
    int i;

    if (s == NULL || prefix == NULL) {
        return FINDER_FALSE;
    }
    for (i = 0; prefix[i] != '\0'; i++) {
        if (lower((unsigned char)s[i]) != prefix[i]) {
            return FINDER_FALSE;
        }
    }
    return FINDER_TRUE;
}

static void
copy_text(char *dst, int n, const char *src)
{
    int i;

    if (dst == NULL || n < 1) {
        return;
    }
    if (src == NULL) {
        src = "";
    }
    for (i = 0; i < n - 1 && src[i] != '\0'; i++) {
        dst[i] = src[i];
    }
    dst[i] = '\0';
}

static int
same_key(const char *key, const char *lit)
{
    return key != NULL && strcmp(key, lit) == 0;
}

static int
match_table(const char *value, const char *const *table, int count)
{
    int i;

    if (value == NULL) {
        return -1;
    }
    for (i = 0; i < count; i++) {
        const char *a, *b;

        a = value;
        b = table[i];
        while (*a != '\0' && *b != '\0' && lower((unsigned char)*a) == *b) {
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
parse_span(const char *text, long lo, long hi, long *out)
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
    if (!is_digit((unsigned char)*s)) {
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

int
kyu_plan_view(int held, int busy, int size_changed, int scroll_changed)
{
    if (busy || (size_changed == 0 && scroll_changed == 0)) {
        return KYU_VIEW_IDLE;
    }
    if (held) {
        return KYU_VIEW_PARK;
    }
    if (size_changed) {
        return KYU_VIEW_RECAPTURE;
    }
    return KYU_VIEW_SLICE;
}

unsigned
kyu_view_delay(int action)
{
    /* Longer than the default 250 ms key delay and the scrollbar arrow's
     * first repeat, so a hold does not fetch early. A parked drag waits
     * only for the pointer. */
    if (action == KYU_VIEW_PARK) {
        return 100u;
    }
    return 400u;
}

int
kyu_pointer(int loading, int on_address)
{
    if (loading) {
        return KYU_PTR_PROGRESS;
    }
    if (on_address) {
        return KYU_PTR_IBEAM;
    }
    return KYU_PTR_ARROW;
}

static void
byte_text(char *out, int n, long count)
{
    const char *unit;

    if (count < 0) {
        count = 0;
    }
    if (count < 1024L) {
        unit = count == 1 ? "byte" : "bytes";
        snprintf(out, (size_t)n, "%ld %s", count, unit);
        return;
    }
    if (count < 1024L * 1024L) {
        snprintf(out, (size_t)n, "%ld KB", (count + 512L) / 1024L);
        return;
    }
    snprintf(out, (size_t)n, "%ld MB", (count + 512L * 1024L) / (1024L * 1024L));
}

void
kyu_download_meter(long now, long total, char *detail, int n, unsigned long *done,
                   unsigned long *bar_total)
{
    char got[24], all[24];

    if (now < 0) {
        now = 0;
    }
    if (total < 0) {
        total = 0;
    }
    if (total > 0 && now > total) {
        now = total;
    }
    if (done != NULL) {
        *done = total > 0 ? (unsigned long)now : 0ul;
    }
    if (bar_total != NULL) {
        *bar_total = total > 0 ? (unsigned long)total : 1ul;
    }
    if (detail == NULL || n < 2) {
        return;
    }
    if (total > 0) {
        byte_text(got, (int)sizeof(got), now);
        byte_text(all, (int)sizeof(all), total);
        snprintf(detail, (size_t)n, "%s of %s", got, all);
    } else if (now > 0) {
        byte_text(detail, n, now);
    } else {
        snprintf(detail, (size_t)n, "Starting");
    }
}

void
kyu_status_text(int phase, const char *detail, char *out, int n)
{
    if (out == NULL || n < 1) {
        return;
    }
    out[0] = '\0';
    if (n < 2) {
        return;
    }
    if (phase == KYU_BAR_DOWNLOADING) {
        if (detail != NULL && detail[0] != '\0' && strcmp(detail, "Starting") != 0) {
            snprintf(out, (size_t)n, "Downloading %s", detail);
        } else {
            snprintf(out, (size_t)n, "Downloading");
        }
        return;
    }
    if (phase == KYU_BAR_DONE) {
        if (detail != NULL && detail[0] != '\0') {
            snprintf(out, (size_t)n, "Done in %s", detail);
        } else {
            snprintf(out, (size_t)n, "Done");
        }
    } else if (phase == KYU_BAR_STOPPED) {
        snprintf(out, (size_t)n, "Stopped");
    } else if (phase == KYU_BAR_CANCELLED) {
        snprintf(out, (size_t)n, "Cancelled");
    } else if (phase == KYU_BAR_FAILED) {
        snprintf(out, (size_t)n, "Failed");
    }
}

const char *
kyu_type_label(int type)
{
    if (type < 0 || type >= KYU_TYPE_COUNT) {
        return "";
    }
    return g_type_label[type];
}

const char *
kyu_type_token(int type)
{
    if (type < 0 || type >= KYU_TYPE_COUNT) {
        return "";
    }
    return g_type_token[type];
}

const char *
kyu_type_accept(int type)
{
    if (type < 0 || type >= KYU_TYPE_COUNT) {
        return "";
    }
    return g_type_accept[type];
}

const char *
kyu_capture_type(int type)
{
    if (type == KYU_TYPE_PNG) {
        return "png";
    }
    if (type == KYU_TYPE_JPEG) {
        return "jpg";
    }
    if (type < 0 || type >= KYU_TYPE_COUNT) {
        return "";
    }
    return "gif";
}

int
kyu_capture_colors(int type, int colors)
{
    if (type == KYU_TYPE_ABM || type == KYU_TYPE_ABM3) {
        return KYU_COLOR_2P;
    }
    if (colors < 0 || colors >= KYU_COLOR_COUNT) {
        return KYU_COLOR_16N;
    }
    return colors;
}

const char *
kyu_color_name(int colors)
{
    if (colors < 0 || colors >= KYU_COLOR_COUNT) {
        return "";
    }
    return g_color_name[colors];
}

const char *
kyu_zoom_name(int zoom)
{
    if (zoom < 0 || zoom >= KYU_ZOOM_COUNT) {
        return "";
    }
    return g_zoom_name[zoom];
}

const char *
kyu_action_name(int action)
{
    if (action < 0 || action > KYU_ACT_REFRESH) {
        return "";
    }
    return g_action_name[action];
}

int
kyu_type_is_jpeg(int type)
{
    return type == KYU_TYPE_JPEG;
}

int
kyu_colors_enabled(int type)
{
    return type == KYU_TYPE_GIF || type == KYU_TYPE_AB8;
}

int
kyu_keys_allowed(int kb)
{
    return kb == KYU_KB_TEXT || kb == KYU_KB_PASSWORD;
}

void
kyu_settings_defaults(KyuSettings *s, int ncolors)
{
    if (s == NULL) {
        return;
    }
    memset(s, 0, sizeof(*s));
    s->type = ncolors > 2 ? KYU_TYPE_AB8 : KYU_TYPE_ABM;
    s->colors = ncolors < 256 ? KYU_COLOR_16N : KYU_COLOR_216N;
    s->zoom = KYU_ZOOM_10;
    s->quality = 75;
    s->refresh = 3;
}

int
kyu_refresh_ok(const char *text)
{
    long v;

    return parse_span(text, 0, 60, &v);
}

int
kyu_settings_apply_line(KyuSettings *s, const char *key, const char *value)
{
    long v;
    int id;

    if (s == NULL || key == NULL || key[0] == '\0') {
        return -1;
    }
    if (value == NULL) {
        value = "";
    }
    if (same_key(key, "host") || same_key(key, "download")) {
        if (!is_printable(value) || (int)strlen(value) >= KYU_HOST_N) {
            return -1;
        }
        if (same_key(key, "host")) {
            copy_text(s->host, KYU_HOST_N, value);
        } else {
            copy_text(s->download, KYU_HOST_N, value);
        }
        return 0;
    }
    if (same_key(key, "type")) {
        id = match_table(value, g_type_token, KYU_TYPE_COUNT);
        if (id < 0) {
            return -1;
        }
        s->type = id;
        return 0;
    }
    if (same_key(key, "colors")) {
        id = match_table(value, g_color_name, KYU_COLOR_COUNT);
        if (id < 0) {
            return -1;
        }
        s->colors = id;
        return 0;
    }
    if (same_key(key, "zoom")) {
        id = match_table(value, g_zoom_name, KYU_ZOOM_COUNT);
        if (id < 0) {
            return -1;
        }
        s->zoom = id;
        return 0;
    }
    if (same_key(key, "quality")) {
        if (!parse_span(value, 1, 100, &v)) {
            return -1;
        }
        s->quality = (int)v;
        return 0;
    }
    if (same_key(key, "refresh")) {
        if (!parse_span(value, 0, 60, &v)) {
            return -1;
        }
        s->refresh = (int)v;
        return 0;
    }
    return -1;
}

int
kyu_setting_format(const KyuSettings *s, const char *key, char *out, int n)
{
    if (s == NULL || out == NULL || n < 2 || key == NULL) {
        return -1;
    }
    out[0] = '\0';
    if (same_key(key, "host")) {
        copy_text(out, n, s->host);
        return 0;
    }
    if (same_key(key, "download")) {
        copy_text(out, n, s->download);
        return 0;
    }
    if (same_key(key, "type")) {
        copy_text(out, n, kyu_type_token(s->type));
        return 0;
    }
    if (same_key(key, "colors")) {
        copy_text(out, n, kyu_color_name(s->colors));
        return 0;
    }
    if (same_key(key, "zoom")) {
        copy_text(out, n, kyu_zoom_name(s->zoom));
        return 0;
    }
    if (same_key(key, "quality")) {
        snprintf(out, (size_t)n, "%d", s->quality);
        return 0;
    }
    if (same_key(key, "refresh")) {
        snprintf(out, (size_t)n, "%d", s->refresh);
        return 0;
    }
    return -1;
}

int
kyu_origin(const char *host, char *out, int n)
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
    https = starts_ci(s, "https://");
    if (https || starts_ci(s, "http://")) {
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
    at = starts_ci(buf, "https://") ? 8 : 7;
    if (!starts_ci(buf, "http://") && !starts_ci(buf, "https://")) {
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
raw_add(char *out, int n, int *at, const char *s)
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
enc_add(char *out, int n, int *at, const char *s)
{
    static const char hex[] = "0123456789ABCDEF";
    int i, c;

    if (s == NULL) {
        s = "";
    }
    for (i = 0; s[i] != '\0'; i++) {
        c = (unsigned char)s[i];
        if (is_unreserved(c)) {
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
add_pair(char *out, int n, int *at, int *first, const char *key, const char *val)
{
    if (!*first && raw_add(out, n, at, "&") != 0) {
        return -1;
    }
    *first = 0;
    if (raw_add(out, n, at, key) != 0 || raw_add(out, n, at, "=") != 0
        || enc_add(out, n, at, val) != 0) {
        return -1;
    }
    return 0;
}

int
kyu_keys_body(const char *text, char *out, int n)
{
    int at, first;

    if (text == NULL || text[0] == '\0' || out == NULL || n < 3) {
        return -1;
    }
    at = 0;
    first = 1;
    out[0] = '\0';
    if (add_pair(out, n, &at, &first, "k", text) != 0) {
        out[0] = '\0';
        return -1;
    }
    return 0;
}

void
kyu_keys_echo(char *line, int cap, const char *sent, int mask)
{
    int n, i;
    unsigned char ch;

    if (line == NULL || cap < 2 || sent == NULL) {
        return;
    }
    line[cap - 1] = '\0';
    n = (int)strlen(line);
    if (n > cap - 1) {
        n = cap - 1;
    }
    for (i = 0; sent[i] != '\0'; i++) {
        ch = (unsigned char)sent[i];
        if (ch == 8) {
            if (n > 0) {
                n--;
                line[n] = '\0';
            }
            continue;
        }
        if (ch < 32 || ch > 126) {
            continue;
        }
        if (n >= cap - 1) {
            memmove(line, line + 1, (size_t)(n - 1));
            n--;
            line[n] = '\0';
        }
        line[n++] = mask ? '*' : (char)ch;
        line[n] = '\0';
    }
}

void
kyu_keys_push(char *pending, int cap, const char *text)
{
    int i, n;
    unsigned char ch;

    if (pending == NULL || cap < 2 || text == NULL) {
        return;
    }
    pending[cap - 1] = '\0';
    n = (int)strlen(pending);
    if (n > cap - 1) {
        n = cap - 1;
    }
    for (i = 0; text[i] != '\0'; i++) {
        ch = (unsigned char)text[i];
        if (ch == 8) {
            if (n > 0 && (unsigned char)pending[n - 1] >= 32) {
                n--;
                pending[n] = '\0';
            } else if (n < cap - 1) {
                pending[n++] = '\x08';
                pending[n] = '\0';
            }
            continue;
        }
        if (ch < 32 || ch > 126) {
            continue;
        }
        if (n >= cap - 1) {
            memmove(pending, pending + 1, (size_t)(n - 1));
            n--;
            pending[n] = '\0';
        }
        pending[n++] = (char)ch;
        pending[n] = '\0';
    }
}

void
kyu_keys_status(const char *typed, int max_chars, char *out, int n)
{
    static const char prefix[] = "Keyboard: ";
    int typed_n, keep;

    if (out == NULL || n < 1) {
        return;
    }
    out[0] = '\0';
    if (typed == NULL || typed[0] == '\0' || n < 12 || max_chars < 11) {
        return;
    }
    typed_n = (int)strlen(typed);
    if (typed_n <= max_chars - 10) {
        if (n < 10 + typed_n + 1) {
            return;
        }
        memcpy(out, prefix, 10);
        memcpy(out + 10, typed, (size_t)typed_n + 1);
        return;
    }
    keep = max_chars - 13;
    if (keep < 1 || n < 10 + 3 + keep + 1) {
        return;
    }
    if (keep > typed_n) {
        keep = typed_n;
    }
    memcpy(out, prefix, 10);
    memcpy(out + 10, "...", 3);
    memcpy(out + 13, typed + typed_n - keep, (size_t)keep + 1);
}

int
kyu_page_query(char *out, int n, const char *url, const char *fn, int w, int h,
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
        if (add_pair(out, n, &at, &first, "url", url) != 0) {
            return -1;
        }
    }
    if (fn != NULL && fn[0] != '\0') {
        if (add_pair(out, n, &at, &first, "Fn", fn) != 0) {
            return -1;
        }
    }
    snprintf(num, sizeof(num), "%d", w);
    if (add_pair(out, n, &at, &first, "w", num) != 0) {
        return -1;
    }
    snprintf(num, sizeof(num), "%d", h);
    if (add_pair(out, n, &at, &first, "h", num) != 0) {
        return -1;
    }
    if (add_pair(out, n, &at, &first, "c", colors != NULL ? colors : "") != 0) {
        return -1;
    }
    if (add_pair(out, n, &at, &first, "t", type != NULL ? type : "") != 0) {
        return -1;
    }
    if (add_pair(out, n, &at, &first, "z", zoom != NULL ? zoom : "") != 0) {
        return -1;
    }
    if (jpeg) {
        snprintf(num, sizeof(num), "%d", quality);
        if (add_pair(out, n, &at, &first, "q", num) != 0) {
            return -1;
        }
    }
    if (add_pair(out, n, &at, &first, "m", "ismap") != 0) {
        return -1;
    }
    if (add_pair(out, n, &at, &first, "sl", "1") != 0) {
        return -1;
    }
    return 0;
}

int
kyu_request_url(const char *host, const char *query, char *out, int n)
{
    char origin[KYU_URL_N];
    int len, qlen;

    if (kyu_origin(host, origin, (int)sizeof(origin)) != 0 || out == NULL) {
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
kyu_resolve(const char *host, const char *ref, char *out, int n)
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
    if (starts_ci(ref, "http://") || starts_ci(ref, "https://")) {
        if ((int)strlen(ref) >= n) {
            return -1;
        }
        memmove(out, ref, strlen(ref) + 1);
        return 0;
    }
    if (kyu_origin(host, origin, (int)sizeof(origin)) != 0) {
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
join_query(const char *base, const char *query, char *out, int n)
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
kyu_click_url(const char *host, const char *map, int x, int y, char *out, int n)
{
    char resolved[KYU_URL_N], query[32];

    if (map == NULL || map[0] == '\0') {
        return -1;
    }
    if (kyu_resolve(host, map, resolved, (int)sizeof(resolved)) != 0) {
        return -1;
    }
    snprintf(query, sizeof(query), "%d,%d", x, y);
    return join_query(resolved, query, out, n);
}

int
kyu_slice_url(const char *host, const char *img, int y, int h, char *out, int n)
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
    if (kyu_resolve(host, img, resolved, (int)sizeof(resolved)) != 0) {
        return -1;
    }
    snprintf(query, sizeof(query), "y=%d&h=%d", y, h);
    return join_query(resolved, query, out, n);
}

static int
tag_is(const char *p, const char *end, const char *name)
{
    int i;

    for (i = 0; name[i] != '\0'; i++) {
        if (p + i >= end || lower((unsigned char)p[i]) != name[i]) {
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
name_is(const char *name, const char *lit)
{
    int i;

    for (i = 0; lit[i] != '\0'; i++) {
        if (lower((unsigned char)name[i]) != lit[i]) {
            return FINDER_FALSE;
        }
    }
    return name[i] == '\0';
}

static int
entity_at(const char *p, const char *end, int *ch, int *used)
{
    int i, v, hex;

    if (p >= end || *p != '&') {
        return FINDER_FALSE;
    }
    if (p + 5 <= end && starts_ci(p, "&amp;")) {
        *ch = '&';
        *used = 5;
        return FINDER_TRUE;
    }
    if (p + 4 <= end && starts_ci(p, "&lt;")) {
        *ch = '<';
        *used = 4;
        return FINDER_TRUE;
    }
    if (p + 4 <= end && starts_ci(p, "&gt;")) {
        *ch = '>';
        *used = 4;
        return FINDER_TRUE;
    }
    if (p + 6 <= end && starts_ci(p, "&quot;")) {
        *ch = '"';
        *used = 6;
        return FINDER_TRUE;
    }
    if (p + 6 <= end && starts_ci(p, "&apos;")) {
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

        d = lower((unsigned char)p[i]);
        if (hex && d >= 'a' && d <= 'f') {
            v = v * 16 + (d - 'a' + 10);
        } else if (is_digit(d)) {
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
skip_ws(const char *p, const char *end)
{
    while (p < end && (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r')) {
        p++;
    }
    return p;
}

static int
take_value(const char **pp, const char *end, char *out, int n)
{
    const char *p;
    int i, quote, ch, used;

    p = skip_ws(*pp, end);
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
            if (*p == '&' && entity_at(p, end, &ch, &used)) {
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
next_attr(const char **pp, const char *end, char *name, int name_n, char *value,
          int value_n, int *boolean)
{
    const char *p;
    int i;

    p = skip_ws(*pp, end);
    if (p >= end || *p == '/' || *p == '>') {
        *pp = p;
        return FINDER_FALSE;
    }
    i = 0;
    while (p < end
           && (is_alpha((unsigned char)*p) || is_digit((unsigned char)*p) || *p == '-'
               || *p == '_' || *p == ':')) {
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
    p = skip_ws(p, end);
    *boolean = FINDER_TRUE;
    value[0] = '\0';
    if (p < end && *p == '=') {
        p++;
        *boolean = FINDER_FALSE;
        if (!take_value(&p, end, value, value_n)) {
            *pp = p;
            return FINDER_FALSE;
        }
    }
    *pp = p;
    return FINDER_TRUE;
}

static int
parse_height(const char *text)
{
    long v;

    if (!parse_span(text, 0, 1000000L, &v)) {
        return 0;
    }
    return (int)v;
}

static void
read_anchor(const char *p, const char *end, KyuPage *page)
{
    char name[32], value[KYU_URL_N];
    int boolean;

    if (page->map[0] != '\0') {
        return;
    }
    while (next_attr(&p, end, name, (int)sizeof(name), value, (int)sizeof(value),
                     &boolean)) {
        if (!name_is(name, "href")) {
            continue;
        }
        if (strstr(value, "/map/") != NULL || starts_ci(value, "map/")) {
            copy_text(page->map, KYU_URL_N, value);
            return;
        }
    }
}

static int
starts_lit(const char *s, const char *lit)
{
    int i;

    for (i = 0; lit[i] != '\0'; i++) {
        if (lower((unsigned char)s[i]) != lit[i]) {
            return FINDER_FALSE;
        }
    }
    return FINDER_TRUE;
}

/* WRP writes the landed page as "Url: https://example.com/, Size: ...". */
static void
landed_from_alt(const char *alt, char *out, int n)
{
    const char *p, *end, *s, *t;
    int i;

    if (out == NULL || n < 2) {
        return;
    }
    out[0] = '\0';
    if (alt == NULL || !starts_lit(alt, "url:")) {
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
        if (starts_lit(t, "size")) {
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
read_img(const char *p, const char *end, KyuPage *page)
{
    char name[32], value[KYU_URL_N + 80], src[KYU_URL_N], height[32];
    char alt[KYU_URL_N + 80];
    int boolean, ismap;

    if (page->img[0] != '\0') {
        return;
    }
    src[0] = '\0';
    height[0] = '\0';
    alt[0] = '\0';
    ismap = FINDER_FALSE;
    while (next_attr(&p, end, name, (int)sizeof(name), value, (int)sizeof(value),
                     &boolean)) {
        if (name_is(name, "ismap")) {
            ismap = FINDER_TRUE;
        } else if (name_is(name, "src") && src[0] == '\0') {
            copy_text(src, KYU_URL_N, value);
        } else if (name_is(name, "height") && height[0] == '\0') {
            copy_text(height, (int)sizeof(height), value);
        } else if (name_is(name, "alt") && alt[0] == '\0') {
            copy_text(alt, (int)sizeof(alt), value);
        }
    }
    if (!ismap || src[0] == '\0') {
        return;
    }
    copy_text(page->img, KYU_URL_N, src);
    page->total_h = height[0] != '\0' ? parse_height(height) : 0;
    if (page->landed[0] == '\0') {
        landed_from_alt(alt, page->landed, KYU_URL_N);
    }
}

static void
read_input(const char *p, const char *end, KyuPage *page)
{
    char name[32], value[KYU_URL_N];
    char in_type[32], in_name[32], in_value[KYU_URL_N];
    int boolean;

    in_type[0] = '\0';
    in_name[0] = '\0';
    in_value[0] = '\0';
    while (next_attr(&p, end, name, (int)sizeof(name), value, (int)sizeof(value),
                     &boolean)) {
        if (name_is(name, "type") && in_type[0] == '\0') {
            copy_text(in_type, (int)sizeof(in_type), value);
        } else if (name_is(name, "name") && in_name[0] == '\0') {
            copy_text(in_name, (int)sizeof(in_name), value);
        } else if (name_is(name, "value") && in_value[0] == '\0') {
            copy_text(in_value, KYU_URL_N, value);
        }
    }
    /* The address is a visible text field on current WRP, or a hidden field. */
    if (name_is(in_name, "url") && in_value[0] != '\0') {
        copy_text(page->landed, KYU_URL_N, in_value);
    }
    if (!name_is(in_type, "hidden")) {
        return;
    }
    if (name_is(in_name, "kb") && page->kb == KYU_KB_NONE) {
        if (name_is(in_value, "text")) {
            page->kb = KYU_KB_TEXT;
        } else if (name_is(in_value, "password")) {
            page->kb = KYU_KB_PASSWORD;
        }
    }
}

void
kyu_parse_page(const char *html, long n, KyuPage *page)
{
    const char *p, *end, *tag;

    if (page == NULL) {
        return;
    }
    memset(page, 0, sizeof(*page));
    page->kb = KYU_KB_NONE;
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
        if (tag_is(tag, p, "a")) {
            read_anchor(tag, p, page);
        } else if (tag_is(tag, p, "img")) {
            read_img(tag, p, page);
        } else if (tag_is(tag, p, "input")) {
            read_input(tag, p, page);
        }
        if (p < end && *p == '>') {
            p++;
        }
    }
    page->ok = page->map[0] != '\0' && page->img[0] != '\0';
}

static int
percent_byte(const char *s, int *out)
{
    int h, l;

    h = lower((unsigned char)s[0]);
    l = lower((unsigned char)s[1]);
    if (h >= 'a' && h <= 'f') {
        h = h - 'a' + 10;
    } else if (is_digit(h)) {
        h = h - '0';
    } else {
        return FINDER_FALSE;
    }
    if (l >= 'a' && l <= 'f') {
        l = l - 'a' + 10;
    } else if (is_digit(l)) {
        l = l - '0';
    } else {
        return FINDER_FALSE;
    }
    *out = (h << 4) | l;
    return FINDER_TRUE;
}

static void
percent_decode(const char *s, char *out, int n)
{
    int i, v;

    i = 0;
    if (out == NULL || n < 2) {
        return;
    }
    while (s != NULL && *s != '\0' && i < n - 1) {
        if (*s == '%' && s[1] != '\0' && s[2] != '\0' && percent_byte(s + 1, &v)) {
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

static void
leaf_name(const char *raw, char *out, int n)
{
    const char *start, *p;
    int len;

    if (out == NULL || n < 2) {
        return;
    }
    out[0] = '\0';
    if (raw == NULL) {
        return;
    }
    start = raw;
    for (p = raw; *p != '\0'; p++) {
        if (*p == '/' || *p == '\\') {
            start = p + 1;
        }
    }
    if (start[0] == '\0' || strcmp(start, ".") == 0 || strcmp(start, "..") == 0) {
        return;
    }
    len = (int)strlen(start);
    if (len >= n) {
        start += len - (n - 1);
        len = n - 1;
    }
    memmove(out, start, (size_t)len);
    out[len] = '\0';
}

static const char *
find_token(const char *s, const char *token)
{
    int n;

    if (s == NULL) {
        return NULL;
    }
    n = (int)strlen(token);
    for (; *s != '\0'; s++) {
        int i;

        for (i = 0; i < n; i++) {
            if (lower((unsigned char)s[i]) != token[i]) {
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
unquote_token(const char *s, char *out, int n)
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
kyu_disposition_name(const char *header, char *out, int n)
{
    const char *at;
    char token[FS_NAME_N], decoded[FS_NAME_N], leaf[FS_NAME_N];

    if (out == NULL || n < 2) {
        return;
    }
    out[0] = '\0';
    token[0] = '\0';
    at = find_token(header, "filename=");
    if (at != NULL && lower((unsigned char)at[0]) != '*') {
        unquote_token(at, token, (int)sizeof(token));
    }
    if (token[0] == '\0') {
        at = find_token(header, "filename*=");
        if (at != NULL) {
            const char *q1, *q2;

            q1 = strchr(at, '\'');
            q2 = q1 != NULL ? strchr(q1 + 1, '\'') : NULL;
            percent_decode(q2 != NULL ? q2 + 1 : at, decoded, (int)sizeof(decoded));
            copy_text(token, (int)sizeof(token), decoded);
        }
    }
    leaf_name(token, leaf, (int)sizeof(leaf));
    if (leaf[0] == '\0') {
        copy_text(out, n, "DOWNLOAD.BIN");
        return;
    }
    copy_text(out, n, leaf);
}

int
kyu_clean_download_name(const char *raw, const char *dir, char *out, int n)
{
    char leaf[FS_NAME_N], fitted[FS_NAME_N];
    int limit, lfn;

    if (dir == NULL || out == NULL || n < 2) {
        return -1;
    }
    if (raw == NULL || raw[0] == '\0') {
        raw = "DOWNLOAD.BIN";
    }
    leaf_name(raw, leaf, (int)sizeof(leaf));
    if (leaf[0] == '\0') {
        copy_text(leaf, (int)sizeof(leaf), "DOWNLOAD.BIN");
    }
    if (fs_valid_name(dir, leaf)) {
        if ((int)strlen(leaf) >= n) {
            return -1;
        }
        copy_text(out, n, leaf);
        return 0;
    }
    limit = fs_name_max(dir);
    if (limit < 1) {
        return -1;
    }
    lfn = limit > 12;
    if (fs_fit_copy_name(leaf, 0, lfn, limit, 0, fitted) != 0) {
        return -1;
    }
    if (!fs_valid_name(dir, fitted) || (int)strlen(fitted) >= n) {
        return -1;
    }
    copy_text(out, n, fitted);
    return 0;
}

static int
ensure_download_dir(const char *download, char *dir, int n)
{
    char parent[FS_PATH_N], base[FS_NAME_N], joined[FS_PATH_N];
    int e;

    if (download == NULL || download[0] == '\0') {
        if (fs_desktop_path(parent, (int)sizeof(parent)) != 0) {
            return -1;
        }
        if (fs_join(joined, (int)sizeof(joined), parent, "DOWNLOAD") != 0) {
            return -1;
        }
        if (!fs_is_dir(joined)) {
            e = fs_mkdir(parent, "DOWNLOAD");
            if (e != 0 && e != EEXIST) {
                return -1;
            }
            if (!fs_is_dir(joined)) {
                return -1;
            }
        }
        if ((int)strlen(joined) >= n) {
            return -1;
        }
        copy_text(dir, n, joined);
        return 0;
    }
    if (fs_is_dir(download)) {
        if ((int)strlen(download) >= n) {
            return -1;
        }
        copy_text(dir, n, download);
        return 0;
    }
    if (fs_parent(download, parent, (int)sizeof(parent)) != 0) {
        return -1;
    }
    if (fs_basename(download, base, (int)sizeof(base)) != 0) {
        return -1;
    }
    if (!fs_is_dir(parent)) {
        return -1;
    }
    e = fs_mkdir(parent, base);
    if (e != 0 && e != EEXIST) {
        return -1;
    }
    if (!fs_is_dir(download) || (int)strlen(download) >= n) {
        return -1;
    }
    copy_text(dir, n, download);
    return 0;
}

int
kyu_save_download(const unsigned char *data, long nbytes, const char *download,
                  const char *raw_name, char *written, int written_n)
{
    char dir[FS_PATH_N], name[FS_NAME_N], path[FS_PATH_N], host[4096];
    FILE *fp;
    size_t wrote;

    if (data == NULL || nbytes < 0) {
        return -1;
    }
    if (ensure_download_dir(download, dir, (int)sizeof(dir)) != 0) {
        return -1;
    }
    if (kyu_clean_download_name(raw_name, dir, name, (int)sizeof(name)) != 0) {
        return -1;
    }
    if (fs_join(path, (int)sizeof(path), dir, name) != 0) {
        return -1;
    }
    if (fs_exists(path)) {
        if (fs_duplicate_name(dir, name, name, (int)sizeof(name)) != 0) {
            return -1;
        }
        if (fs_join(path, (int)sizeof(path), dir, name) != 0) {
            return -1;
        }
    }
    if (plat_host_path(path, host, (int)sizeof(host)) != 0) {
        return -1;
    }
    fp = fopen(host, "wb");
    if (fp == NULL) {
        return -1;
    }
    wrote = nbytes > 0 ? fwrite(data, 1, (size_t)nbytes, fp) : 0;
    if (fclose(fp) != 0 || (long)wrote != nbytes) {
        unlink(host);
        return -1;
    }
    if (written != NULL && written_n > 0) {
        if ((int)strlen(path) >= written_n) {
            unlink(host);
            return -1;
        }
        copy_text(written, written_n, path);
    }
    return 0;
}

void
kyu_stats_clear(KyuStats *st)
{
    if (st == NULL) {
        return;
    }
    memset(st, 0, sizeof(*st));
    st->image_bytes = -1;
}

void
kyu_stats_begin(KyuStats *st, const char *host, int action, const char *url,
                const KyuSettings *set, int w, int h)
{
    int ready;

    if (st == NULL) {
        return;
    }
    ready = st->ready;
    kyu_stats_clear(st);
    st->ready = ready;
    copy_text(st->host, KYU_HOST_N, host);
    st->action = action;
    copy_text(st->url, KYU_URL_N, url);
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
kyu_stats_finish(KyuStats *st, const char *status, unsigned long ms,
                 const KyuPage *page, const char *format, long image_bytes)
{
    if (st == NULL) {
        return;
    }
    st->ready = FINDER_TRUE;
    copy_text(st->status, KYU_STAT_N, status != NULL ? status : "");
    st->time_ms = ms;
    st->image_bytes = image_bytes;
    copy_text(st->format, KYU_STAT_N, format != NULL ? format : "");
    if (page != NULL) {
        copy_text(st->page_url, KYU_URL_N, page->landed);
        st->page_h = page->total_h;
        copy_text(st->image, KYU_URL_N, page->img);
        st->kb = page->kb;
    }
}

int
kyu_stats_ready(const KyuStats *st)
{
    return st != NULL && st->ready;
}

static void
put_text(char *out, int n, const char *s)
{
    if (s == NULL || s[0] == '\0') {
        s = "-";
    }
    copy_text(out, n, s);
}

void
kyu_stats_text(const KyuStats *st, const char *row, char *out, int n)
{
    char buf[80];

    if (out == NULL || n < 2) {
        return;
    }
    out[0] = '\0';
    if (st == NULL || !st->ready || row == NULL) {
        put_text(out, n, "-");
        return;
    }
    if (same_key(row, "Host")) {
        put_text(out, n, st->host);
    } else if (same_key(row, "Action")) {
        put_text(out, n, kyu_action_name(st->action));
    } else if (same_key(row, "URL")) {
        put_text(out, n, st->url);
    } else if (same_key(row, "Status")) {
        put_text(out, n, st->status);
    } else if (same_key(row, "Time")) {
        if (st->time_ms < 1000) {
            snprintf(buf, sizeof(buf), "%lu ms", st->time_ms);
        } else {
            snprintf(buf, sizeof(buf), "%lu.%lu s", st->time_ms / 1000UL,
                     (st->time_ms % 1000UL) / 100UL);
        }
        put_text(out, n, buf);
    } else if (same_key(row, "Image type")) {
        put_text(out, n, kyu_type_label(st->type));
    } else if (same_key(row, "Colors")) {
        put_text(out, n, kyu_color_name(st->colors));
    } else if (same_key(row, "Zoom")) {
        put_text(out, n, kyu_zoom_name(st->zoom));
    } else if (same_key(row, "Width")) {
        snprintf(buf, sizeof(buf), "%d", st->width);
        put_text(out, n, buf);
    } else if (same_key(row, "Height")) {
        snprintf(buf, sizeof(buf), "%d", st->height);
        put_text(out, n, buf);
    } else if (same_key(row, "Mode")) {
        put_text(out, n, "ISMAP");
    } else if (same_key(row, "Slices")) {
        put_text(out, n, "Yes");
    } else if (same_key(row, "Typing refresh")) {
        if (st->refresh <= 0) {
            put_text(out, n, "Off");
        } else {
            snprintf(buf, sizeof(buf), "%d s", st->refresh);
            put_text(out, n, buf);
        }
    } else if (same_key(row, "Page URL")) {
        put_text(out, n, st->page_url);
    } else if (same_key(row, "Page height")) {
        if (st->page_url[0] == '\0' && st->image[0] == '\0' && st->page_h <= 0) {
            put_text(out, n, "-");
        } else {
            snprintf(buf, sizeof(buf), "%d", st->page_h);
            put_text(out, n, buf);
        }
    } else if (same_key(row, "Image")) {
        put_text(out, n, st->image);
    } else if (same_key(row, "Format")) {
        put_text(out, n, st->format);
    } else if (same_key(row, "Image size")) {
        if (st->image_bytes < 0) {
            put_text(out, n, "-");
        } else {
            fs_format_size((unsigned long)st->image_bytes, buf, (int)sizeof(buf));
            put_text(out, n, buf);
        }
    } else if (same_key(row, "Focus")) {
        if (st->kb == KYU_KB_TEXT) {
            put_text(out, n, "Text");
        } else if (st->kb == KYU_KB_PASSWORD) {
            put_text(out, n, "Password");
        } else {
            put_text(out, n, "None");
        }
    } else {
        put_text(out, n, "-");
    }
}
