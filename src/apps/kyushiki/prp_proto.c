#include <limits.h>
#include <stdio.h>
#include <string.h>

#include "apps/kyushiki/prp_proto.h"
#include "shell/types.h"

/* Binary selection text can contain line breaks. Only control lines forbid them. */
int
prp_utf8_valid(const void *bytes, size_t n)
{
    const unsigned char *p = bytes;
    unsigned c, min, max;
    size_t i = 0, left;

    while (i < n) {
        c = p[i++];
        if (c < 128) continue;
        if (c < 0xc2 || c > 0xf4) return FINDER_FALSE;
        left = c < 0xe0 ? 1 : c < 0xf0 ? 2 : 3;
        if (left > n - i) return FINDER_FALSE;
        min = c == 0xe0 ? 0xa0 : c == 0xf0 ? 0x90 : 0x80;
        max = c == 0xed ? 0x9f : c == 0xf4 ? 0x8f : 0xbf;
        while (left--) {
            c = p[i++];
            if (c < min || c > max) return FINDER_FALSE;
            min = 0x80;
            max = 0xbf;
        }
    }
    return FINDER_TRUE;
}

int
prp_text_valid(const char *text, size_t n)
{
    return !memchr(text, 0, n) && !memchr(text, '\r', n) && !memchr(text, '\n', n)
           && prp_utf8_valid(text, n);
}

static char *
prp_word(char **rest)
{
    char *start = *rest, *space = strchr(start, ' ');

    if (space) {
        *space = '\0';
        *rest = space + 1;
    } else {
        *rest += strlen(start);
    }
    return start;
}

static int
prp_decimal(const char *word, uint64_t *out)
{
    uint64_t value = 0;
    unsigned digit;

    if (!*word) return -1;
    while (*word) {
        digit = (unsigned char)*word++ - '0';
        if (digit > 9 || value > UINT64_MAX / 10
            || (value == UINT64_MAX / 10 && digit > UINT64_MAX % 10)) {
            return -1;
        }
        value = value * 10 + digit;
    }
    *out = value;
    return 0;
}

static int
prp_integer(const char *word)
{
    uint64_t value;

    if (prp_decimal(word, &value) || value > INT_MAX) return -1;
    return (int)value;
}

static int
prp_number(char **rest)
{
    return prp_integer(prp_word(rest));
}

static const char *const feature_names[] = {"scroll", "multipage", "partial", "resume",
                                            "search", "updates",   "newpage", "auth",
                                            "upload", "selection"};

const char *
prp_popup_name(PrpPopup policy)
{
    static const char *const names[] = {"allow", "block", "samepage"};

    return (unsigned)policy <= PRP_SAMEPAGE ? names[policy] : NULL;
}

int
prp_features(unsigned features, char out[PRP_LINE_N])
{
    unsigned i;

    if (features & ~PRP_F_ALL) return -1;
    strcpy(out, "FEATURES");
    /* Only the fixed tokens above can be appended. */
    for (i = 0; i < sizeof(feature_names) / sizeof(*feature_names); i++) {
        if (features & (1u << i)) {
            strcat(out, " ");
            strcat(out, feature_names[i]);
        }
    }
    strcat(out, "\n");
    return 0;
}

/* Borrow strings for this dispatch only. The cursor cache copies geometry. */
static void
prp_area(char *rest, PrpMessage *m)
{
    PrpArea *a = &m->area;
    const char *x, *y, *type;

    m->area_id = prp_number(&rest);
    if (m->area_id < 0) return;
    x = prp_word(&rest);
    y = prp_word(&rest);
    a->x = prp_integer(x + (*x == '-'));
    a->y = prp_integer(y + (*y == '-'));
    a->width = prp_number(&rest);
    a->height = prp_number(&rest);
    if (a->x < 0 || a->y < 0 || a->width <= 0 || a->height <= 0) return;
    if (*x == '-') {
        a->x = -a->x;
    }
    if (*y == '-') {
        a->y = -a->y;
    }
    m->area_type = type = prp_word(&rest);
    if (*rest) {
        m->href = prp_word(&rest);
    }
    if (!strcmp(type, "a") || !strcmp(type, "link")) {
        a->kind = PRP_AREA_LINK;
    } else if (!strcmp(type, "input") || !strcmp(type, "textarea")
               || !strcmp(type, "text") || !strcmp(type, "password")) {
        a->kind = PRP_AREA_TEXT;
    }
}

const char *
prp_format_name(int format)
{
    switch (format) {
    case PRP_PNG:
        return "png";
    case PRP_JPEG:
        return "jpeg";
    case PRP_GIF:
        return "gif";
    default:
        return NULL;
    }
}

static int
prp_format(const char *word)
{
    int bit;

    for (bit = PRP_PNG; bit <= PRP_GIF; bit <<= 1) {
        if (!strcmp(word, prp_format_name(bit))) return bit;
    }
    return 0;
}

static int
prp_unescape(char *text)
{
    char *dst = text;

    while (*text) {
        char c = *text++;

        if (c == '\\') {
            c = *text++;
            if (c == 'n') {
                c = '\n';
            } else if (c == 'r') {
                c = '\r';
            } else if (c != '\\') {
                return -1;
            }
        }
        *dst++ = c;
    }
    *dst = 0;
    return 0;
}

int
prp_encode_dialog(int page, int id, int ok, const char *value, char out[PRP_LINE_N])
{
    int n;

    if (page < 0 || id < 0 || (!ok && value)) return -1;
    n = snprintf(out, PRP_LINE_N, "DIALOGREPLY %d %d %s", page, id,
                 ok ? "ok" : "cancel");
    if (n < 0 || n >= PRP_LINE_N - 2) return -1;
    if (value && *value) {
        out[n++] = ' ';
        while (*value) {
            char c = *value++;

            if (n > PRP_LINE_N - 4) return -1;
            if (c == '\\' || c == '\r' || c == '\n') {
                out[n++] = '\\';
                c = c == '\r' ? 'r' : c == '\n' ? 'n' : '\\';
            }
            out[n++] = c;
        }
    }
    if (!prp_text_valid(out, n)) return -1;
    out[n++] = '\n';
    out[n] = 0;
    return 0;
}

int
prp_parse(char *line, size_t length, unsigned features, PrpMessage *m)
{
    static const char *const names[] = {
        "",          "SESSION", "FEATURES", "FORMATS",  "PAGE",          "TITLE",
        "HISTORY",   "SIZE",    "FRAME",    "MAP",      "AREA",          "FOCUS",
        "SELECTION", "TEXT",    "STATUS",   "DOWNLOAD", "MATCH",         "NOMATCH",
        "CHANGED",   "AUTHREQ", "UPLOAD",   "DIALOG",   "DIALOGDEFAULT", "DIALOGEND",
        "PAGES",     "TEST",    "PING",     "PONG",     "ERROR",         "SHUTDOWN"};
    char *rest = line, *word;
    int i, flag;
    PrpImage *image = &m->image;

    memset(m, 0, sizeof(*m));
    m->page = m->focus = -1;
    if (!length || length > PRP_TEXT_MAX) return -1;
    if (line[length - 1] == '\n') {
        length--;
    }
    if (length && line[length - 1] == '\r') {
        length--;
    }
    if (!length || !prp_text_valid(line, length)) return -1;
    line[length] = '\0';
    word = prp_word(&rest);
    if (!*word) return -1;
    for (i = 1; i <= PRP_SHUTDOWN; i++) {
        if (!strcmp(word, names[i])) {
            m->kind = (PrpKind)i;
            break;
        }
    }
    if (m->kind >= PRP_PAGE && m->kind <= PRP_DIALOGEND) {
        m->page = prp_number(&rest);
        if (m->page < 0) return -1;
    }
    switch (m->kind) {
    case PRP_DIALOG:
    case PRP_DIALOGDEFAULT:
    case PRP_DIALOGEND:
        m->dialog_id = prp_number(&rest);
        if (m->dialog_id < 0) return -1;
        if (m->kind == PRP_DIALOGEND) return *rest ? -1 : 0;
        if (m->kind == PRP_DIALOG) {
            word = prp_word(&rest);
            if (!strcmp(word, "alert")) {
                m->dialog_type = PRP_ALERT;
            } else if (!strcmp(word, "confirm")) {
                m->dialog_type = PRP_CONFIRM;
            } else if (!strcmp(word, "prompt")) {
                m->dialog_type = PRP_PROMPT;
            } else {
                return -1;
            }
            m->origin = prp_word(&rest);
            if (!*m->origin) return -1;
        }
        m->text = rest;
        return prp_unescape(rest);
    case PRP_SESSION:
        m->text = prp_word(&rest);
        return *m->text ? 0 : -1;
    case PRP_FEATURES:
    case PRP_FORMATS:
        while (*rest) {
            word = prp_word(&rest);
            if (!*word) return -1;
            if (m->kind == PRP_FORMATS) {
                m->formats |= prp_format(word);
            } else {
                size_t j;

                for (j = 0; j < sizeof(feature_names) / sizeof(*feature_names); j++) {
                    if (!strcmp(word, feature_names[j])) {
                        m->features |= 1u << j;
                        break;
                    }
                }
            }
        }
        break;
    case PRP_STATUS:
        m->loading = prp_number(&rest);
        if (m->loading < 0 || m->loading > 1) return -1;
        /* fall through */
    case PRP_PAGE:
        m->text = prp_word(&rest);
        return *m->text ? 0 : -1;
    case PRP_TITLE:
    case PRP_SHUTDOWN:
        m->text = rest;
        break;
    case PRP_ERROR:
        if (*rest >= '0' && *rest <= '9' && rest[strspn(rest, "0123456789")] == ' ') {
            m->page = prp_number(&rest);
            if (m->page < 0) return -1;
        }
        m->text = rest;
        if (!*rest) return -1;
        break;
    case PRP_HISTORY:
        m->back = prp_number(&rest);
        m->forward = prp_number(&rest);
        if (m->back < 0 || m->back > 1 || m->forward < 0 || m->forward > 1) return -1;
        break;
    case PRP_SIZE:
        m->width = prp_number(&rest);
        m->height = prp_number(&rest);
        flag = prp_number(&rest);
        if (m->width <= 0 || m->height <= 0 || flag < 0 || flag > 1) return -1;
        m->scroll = flag;
        m->scroll_x = m->scroll_y = -1;
        word = prp_word(&rest);
        if (*rest) {
            m->scroll_x = prp_integer(word);
            m->scroll_y = prp_number(&rest);
            if (m->scroll_x < 0 || m->scroll_y < 0) return -1;
        }
        break;
    case PRP_FRAME:
    case PRP_TEST:
        image->format = prp_format(prp_word(&rest));
        image->width = prp_number(&rest);
        image->height = prp_number(&rest);
        image->length = prp_number(&rest);
        if (!image->format || image->width < 1 || image->width > PRP_WIDTH_MAX
            || image->height < 1 || image->height > PRP_HEIGHT_MAX || image->length < 1
            || (unsigned)image->length > PRP_IMAGE_MAX) {
            return -1;
        }
        /* Without partial the suffix is an extension, including on TEST. */
        if (m->kind == PRP_FRAME && (features & PRP_F_PARTIAL) && *rest) {
            m->patch_x = prp_number(&rest);
            m->patch_y = prp_number(&rest);
            if (m->patch_x < 0 || m->patch_y < 0
                || m->patch_x > PRP_WIDTH_MAX - image->width
                || m->patch_y > PRP_HEIGHT_MAX - image->height) {
                return -1;
            }
            m->patch = FINDER_TRUE;
        }
        break;
    case PRP_MATCH:
        m->index = prp_number(&rest);
        m->count = prp_number(&rest);
        if (m->index < 1 || m->index > m->count) return -1;
        break;
    case PRP_AUTHREQ:
        m->scheme = prp_word(&rest);
        m->text = rest;
        if (!*m->scheme) return -1;
        break;
    case PRP_UPLOAD:
        m->grant = prp_word(&rest);
        m->text = prp_word(&rest);
        if (!*m->grant || !*m->text) return -1;
        break;
    case PRP_SELECTION:
    case PRP_TEXT:
        m->count = prp_number(&rest);
        return m->count < 0 || *rest ? -1 : 0;
    case PRP_PAGES:
    case PRP_MAP:
        m->count = prp_number(&rest);
        if (m->count < 0) return -1;
        break;
    case PRP_AREA:
        prp_area(rest, m);
        break;
    case PRP_FOCUS:
        word = prp_word(&rest);
        if (strcmp(word, "none")) {
            m->focus = prp_integer(word);
            if (m->focus < 0) return -1;
        }
        break;
    case PRP_DOWNLOAD:
        m->grant = prp_word(&rest);
        m->filename = prp_word(&rest);
        if (prp_decimal(prp_word(&rest), &m->file_size)) return -1;
        m->text = prp_word(&rest);
        if (!*m->grant || !*m->filename || !*m->text) return -1;
        break;
    default:
        break;
    }
    return 0;
}

int
prp_endpoint(const char *server, int tls, char out[PRP_ENDPOINT_N])
{
    const char *colon;
    uint64_t port;

    if (!server || strlen(server) > 127) return -1;
    colon = strchr(server, ':');
    if (!colon || colon == server || server[0] == '.' || colon[-1] == '.'
        || strstr(server, "..")
        || strspn(server,
                  "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.-")
               != (size_t)(colon - server)
        || prp_decimal(colon + 1, &port) || !port || port > 65535) {
        return -1;
    }
    snprintf(out, PRP_ENDPOINT_N, "%s://%s/prp", tls ? "wss" : "ws", server);
    return 0;
}

void
prp_scale(char out[PRP_SCALE_N], int percent)
{
    /* Keep one decimal for existing profiles and two for steps like 1.75. */
    if (percent % 10 == 0) {
        snprintf(out, PRP_SCALE_N, "%d.%d", percent / 100, percent % 100 / 10);
    } else {
        snprintf(out, PRP_SCALE_N, "%d.%02d", percent / 100, percent % 100);
    }
}

int
prp_view_valid(PrpView v)
{
    return v.width > 0 && v.width <= PRP_WIDTH_MAX && v.height > 0
           && v.height <= PRP_HEIGHT_MAX && v.percent > 0 && v.percent <= 400;
}

int
prp_hello(PrpView v, const char *token, char out[PRP_LINE_N])
{
    char scale[PRP_SCALE_N];
    int n;

    if (!prp_view_valid(v)) return -1;
    if (token
        && (!*token || strchr(token, ' ') || !prp_text_valid(token, strlen(token)))) {
        return -1;
    }
    prp_scale(scale, v.percent);
    n = snprintf(out, PRP_LINE_N, "HELLO 1 %d %d %s%s%s\n", v.width, v.height, scale,
                 token ? " " : "", token ? token : "");
    return n > 0 && n < PRP_LINE_N ? 0 : -1;
}

static int
prp_key_valid(const char *key, unsigned modifiers)
{
    static const char *const names[] = {
        "shift",  "ctrl",     "alt",  "meta", "enter",  "backspace",
        "tab",    "escape",   "up",   "down", "left",   "right",
        "pageup", "pagedown", "home", "end",  "delete", "space"};
    size_t i;

    if (!key || !*key) return FINDER_FALSE;
    if (!key[1]) return strchr("abcdefghijklmnopqrstuvwxyz0123456789", *key) != NULL;
    for (i = 0; i < sizeof(names) / sizeof(*names); i++) {
        if (!strcmp(key, names[i])) return i >= 4 || !(modifiers & (1u << i));
    }
    return FINDER_FALSE;
}

int
prp_encode(const PrpRequest *r, int page, char out[PRP_LINE_N])
{
    static const char *const names[] = {"NAV",          "BACK",
                                        "FORWARD",      "RELOAD",
                                        "REFRESH",      "VIEW",
                                        "SCROLL",       "SCROLL",
                                        "CLICK",        "TYPE",
                                        "KEY",          "KEY",
                                        "TEST",         "NEWPAGE",
                                        "LIST",         "CLOSE",
                                        "SEARCH",       "NEXT",
                                        "PREV",         "CLEAR",
                                        "GETSELECTION", "CLEARSELECTION",
                                        "SELECTALL",    "SELECTALL",
                                        "AUTH",         "MOUSE",
                                        "DOWN",         "UP",
                                        "KEY",          "STOP"};
    const char *name, *arg;
    char scale[PRP_SCALE_N];
    int n;
    unsigned mods = r->modifiers;
    char suffix[32];

    if ((unsigned)r->action > PRP_STOP
        || (page < 0 && r->action != PRP_NEWPAGE && r->action != PRP_LIST
            && r->action != PRP_SAMPLE)) {
        return -1;
    }
    if (mods & ~(PRP_SHIFT | PRP_CTRL | PRP_ALT | PRP_META)) return -1;
    if (mods && r->action != PRP_CLICK && r->action != PRP_MOUSE
        && r->action != PRP_DOWN && r->action != PRP_UP && r->action != PRP_KEY) {
        return -1;
    }
    snprintf(suffix, sizeof(suffix), "%s%s%s%s", mods & PRP_SHIFT ? " shift" : "",
             mods & PRP_CTRL ? " ctrl" : "", mods & PRP_ALT ? " alt" : "",
             mods & PRP_META ? " meta" : "");
    name = names[r->action];
    switch (r->action) {
    case PRP_SELECTALL_DOCUMENT:
        n = snprintf(out, PRP_LINE_N, "SELECTALL %d document\n", page);
        break;
    case PRP_REFRESH:
        n = snprintf(out, PRP_LINE_N, "REFRESH %d%s\n", page, r->full ? " full" : "");
        break;
    case PRP_NEWPAGE:
    case PRP_LIST:
        n = snprintf(out, PRP_LINE_N, "%s\n", name);
        break;
    case PRP_KEY:
        if (!prp_key_valid(r->text, mods)) return -1;
        n = snprintf(out, PRP_LINE_N, "KEY %d %s%s\n", page, r->text, suffix);
        break;
    case PRP_AUTH:
        arg = r->text ? r->text : "";
        if (*arg && (!strchr(arg, ':') || !prp_text_valid(arg, strlen(arg)))) return -1;
        n = snprintf(out, PRP_LINE_N, "AUTH %d basic%s%s\n", page, *arg ? " " : "",
                     arg);
        break;
    case PRP_SEARCH:
    case PRP_NAV:
    case PRP_TYPE:
        if (!r->text || (!*r->text && r->action != PRP_SEARCH)
            || !prp_text_valid(r->text, strlen(r->text))) {
            return -1;
        }
        n = snprintf(out, PRP_LINE_N, "%s %d %s\n", name, page, r->text);
        break;
    case PRP_VIEW:
        if (!prp_view_valid(r->view)) return -1;
        prp_scale(scale, r->view.percent);
        n = snprintf(out, PRP_LINE_N, "VIEW %d %d %d %s\n", page, r->view.width,
                     r->view.height, scale);
        break;
    case PRP_WHEEL:
        if (r->x < 0 || r->y < 0 || r->button || r->count) return -1;
        n = snprintf(out, PRP_LINE_N, "SCROLL %d %d %d %d %d\n", page, r->dx, r->dy,
                     r->x, r->y);
        break;
    case PRP_SCROLL:
        if (r->x < 0 || r->y < 0 || r->button || r->count) return -1;
        n = snprintf(out, PRP_LINE_N, "SCROLL %d %d %d -1 -1\n", page, r->x, r->y);
        break;
    case PRP_CLICK:
    case PRP_MOUSE:
    case PRP_DOWN:
    case PRP_UP:
        if (r->x < 0 || r->y < 0 || (unsigned)r->button > 3 || (unsigned)r->count > 3
            || (!r->button
                && (r->count || r->action == PRP_DOWN || r->action == PRP_UP))
            || (r->button && r->action == PRP_MOUSE)) {
            return -1;
        }
        if (r->count) {
            n = snprintf(out, PRP_LINE_N, "%s %d %d %d %d %d%s\n", name, page, r->x,
                         r->y, r->button, r->count, suffix);
        } else if (r->button) {
            n = snprintf(out, PRP_LINE_N, "%s %d %d %d %d%s\n", name, page, r->x, r->y,
                         r->button, suffix);
        } else {
            n = snprintf(out, PRP_LINE_N, "%s %d %d %d%s\n", name, page, r->x, r->y,
                         suffix);
        }
        break;
    case PRP_ENTER:
    case PRP_BACKSPACE:
        n = snprintf(out, PRP_LINE_N, "KEY %d %s\n", page,
                     r->action == PRP_ENTER ? "enter" : "backspace");
        break;
    case PRP_SAMPLE:
        arg = prp_format_name(r->format);
        if (!arg) return -1;
        if (!r->view.width && !r->view.height) {
            n = snprintf(out, PRP_LINE_N, "TEST %s\n", arg);
        } else {
            if (r->view.width < 1 || r->view.width > PRP_WIDTH_MAX || r->view.height < 1
                || r->view.height > PRP_HEIGHT_MAX) {
                return -1;
            }
            n = snprintf(out, PRP_LINE_N, "TEST %s %d %d\n", arg, r->view.width,
                         r->view.height);
        }
        break;
    default:
        n = snprintf(out, PRP_LINE_N, "%s %d\n", name, page);
        break;
    }
    return n > 0 && n < PRP_LINE_N ? 0 : -1;
}

static unsigned
prp_be16(const unsigned char *p)
{
    return (unsigned)p[0] * 256 + p[1];
}

/* Bound the raster before passing it to the picture decoder. The consumer must
 * still reject decode errors and verify the resulting dimensions. */
int
prp_image_matches(const PrpImage *im, const unsigned char *p, size_t n)
{
    size_t i, length;
    unsigned marker, w = (unsigned)im->width, h = (unsigned)im->height;

    if (n != (size_t)im->length) return FINDER_FALSE;
    if (im->format == PRP_PNG) {
        return n >= 33 && !memcmp(p, "\211PNG\r\n\032\n\0\0\0\015IHDR", 16)
               && !prp_be16(p + 16) && prp_be16(p + 18) == w && !prp_be16(p + 20)
               && prp_be16(p + 22) == h;
    }
    if (im->format == PRP_GIF) {
        return n >= 13 && (!memcmp(p, "GIF87a", 6) || !memcmp(p, "GIF89a", 6))
               && p[6] + 256u * p[7] == w && p[8] + 256u * p[9] == h;
    }
    if (im->format != PRP_JPEG || n < 4 || p[0] != 255 || p[1] != 216) {
        return FINDER_FALSE;
    }
    i = 2;
    while (i < n && p[i] == 255) {
        while (i < n && p[i] == 255) {
            i++;
        }
        if (n - i < 3) break;
        marker = p[i++];
        if (marker == 0xda || marker == 0xd9) break;
        length = prp_be16(p + i);
        if (length < 2 || length > n - i) break;
        if (marker >= 0xc0 && marker <= 0xc2) {
            return length >= 8 && prp_be16(p + i + 3) == h && prp_be16(p + i + 5) == w;
        }
        i += length;
    }
    return FINDER_FALSE;
}
