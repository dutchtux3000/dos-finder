#include <string.h>
#include <strings.h>
#include "apps/viewer/viewer.h"
#include "host/assoc.h"
#include "host/app_module.h"
#include "apps/picture/picext.h"
#include "platform/plat.h"
#include "shell/prefs.h"

/* Factory rows are shipped data. A bundle that claims the same extension
 * is an alternate handler. It does not replace the factory default until
 * the user saves one. A real bundle with one of these ids replaces that
 * id's rows; the manifest then wins. Picture extensions come from
 * PIC_IMAGE_EXTS. Sound extensions match fs_is_sound_name. */

#define PIC_ROW(ext, id) { (ext) + 1, "PICTURE.APP", "image" },

static const struct {
    const char *ext;
    const char *app;
    const char *icon;
} g_factory[] = {{"TXT", "EDITOR.APP", "document"},
                 {"MD", "EDITOR.APP", "document"},
                 {"C", "EDITOR.APP", "document"},
                 {"H", "EDITOR.APP", "document"},
                 {"LOG", "EDITOR.APP", "document"},
                 {"DOC", "EDITOR.APP", "document"},
                 PIC_IMAGE_EXTS(PIC_ROW){"WAV", "SOUND.APP", "sound"},
                 {"MP3", "SOUND.APP", "sound"},
                 {"MOD", "SOUND.APP", "sound"},
                 {"S3M", "SOUND.APP", "sound"},
                 {"XM", "SOUND.APP", "sound"},
                 {"MID", "SOUND.APP", "midi"},
                 {"MIDI", "SOUND.APP", "midi"},
                 {"MPG", "VIDEO.APP", "movie"},
                 {"MPEG", "VIDEO.APP", "movie"},
                 {"M1V", "VIDEO.APP", "movie"},
                 {"AVI", "VIDEO.APP", "movie"},
                 {"MOV", "VIDEO.APP", "movie"},
                 {"FLI", "VIDEO.APP", "movie"},
                 {"FLC", "VIDEO.APP", "movie"},
                 {"FLX", "VIDEO.APP", "movie"}};

#define FACTORY_N ((int)(sizeof(g_factory) / sizeof(g_factory[0])))

static AssocClaim g_cache[APP_CLAIM_MAX];
static int g_cache_n;
static int g_viewer_installed;
static AssocClaim g_pending[APP_EXT_MAX];
static int g_pending_n;
static char g_pending_id[APP_ID_N];
static int g_pending_drop;
static AssocClaim g_live[APP_CLAIM_MAX];

static void
copy_cap(char *dst, int n, const char *src)
{
    int i;

    if (n <= 0) {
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

static void
upper_copy(char *dst, int n, const char *src)
{
    int i;

    copy_cap(dst, n, src);
    for (i = 0; dst[i] != '\0'; i++) {
        if (dst[i] >= 'a' && dst[i] <= 'z') {
            dst[i] = (char)(dst[i] - 'a' + 'A');
        }
    }
}

static int
same_text(const char *a, const char *b)
{
    if (a == NULL || b == NULL) {
        return 0;
    }
    return strcasecmp(a, b) == 0;
}

static const char *
file_base(const char *name)
{
    const char *slash;

    if (name == NULL) {
        return "";
    }
    slash = strrchr(name, '/');
    if (slash == NULL) {
        slash = strrchr(name, '\\');
    }
    return slash != NULL ? slash + 1 : name;
}

static int
ext_token_ok(const char *token, char *dst, int n)
{
    int i, len;

    if (token == NULL) {
        return 0;
    }
    len = (int)strlen(token);
    if (len < 1 || len > 12 || len >= n) {
        return 0;
    }
    if (strchr(token, '*') != NULL || strchr(token, '?') != NULL) {
        return 0;
    }
    for (i = 0; i < len; i++) {
        char c;

        c = token[i];
        if (c >= 'a' && c <= 'z') {
            c = (char)(c - 'a' + 'A');
        }
        if (!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'))) {
            return 0;
        }
        dst[i] = c;
    }
    dst[len] = '\0';
    return 1;
}

void
assoc_ext_of(const char *filename, char *ext, int cap)
{
    const char *base, *dot;
    char token[APP_EXT_N];

    if (ext != NULL && cap > 0) {
        ext[0] = '\0';
    }
    if (ext == NULL || cap <= 1) {
        return;
    }
    base = file_base(filename);
    dot = strrchr(base, '.');
    if (dot == NULL || dot[1] == '\0') {
        return;
    }
    if (!ext_token_ok(dot + 1, token, (int)sizeof(token))) {
        return;
    }
    copy_cap(ext, cap, token);
}

int
assoc_parse_extension_list(const char *list, char exts[][APP_EXT_N], int max)
{
    const char *p;
    int n, dropped;

    n = 0;
    dropped = 0;
    if (list == NULL || max <= 0) {
        return 0;
    }
    p = list;
    while (*p != '\0') {
        const char *start;
        char piece[32], token[APP_EXT_N];
        int i, len;

        while (*p == ' ' || *p == '\t' || *p == ',') {
            p++;
        }
        if (*p == '\0') {
            break;
        }
        start = p;
        while (*p != '\0' && *p != ',') {
            p++;
        }
        while (p > start && (p[-1] == ' ' || p[-1] == '\t')) {
            p--;
        }
        len = (int)(p - start);
        while (*p != '\0' && *p != ',') {
            p++;
        }
        if (len <= 0) {
            continue;
        }
        if (len >= (int)sizeof(piece)) {
            dropped = 1;
            continue;
        }
        memcpy(piece, start, (size_t)len);
        piece[len] = '\0';
        if (!ext_token_ok(piece, token, (int)sizeof(token))) {
            dropped = 1;
            continue;
        }
        for (i = 0; i < n; i++) {
            if (strcmp(exts[i], token) == 0) {
                break;
            }
        }
        if (i < n) {
            continue;
        }
        if (n >= max) {
            dropped = 1;
            continue;
        }
        copy_cap(exts[n], APP_EXT_N, token);
        n++;
    }
    (void)dropped;
    return n;
}

int
assoc_icon_name_ok(const char *name)
{
    int i, n, digits;

    if (name == NULL) {
        return 0;
    }
    n = (int)strlen(name);
    if (n < 1 || n >= APP_ICON_N) {
        return 0;
    }
    digits = 1;
    for (i = 0; i < n; i++) {
        char c;

        c = name[i];
        if (c >= 'A' && c <= 'Z') {
            c = (char)(c - 'A' + 'a');
        }
        if (c >= '0' && c <= '9') {
            continue;
        }
        digits = 0;
        if (!((c >= 'a' && c <= 'z') || c == '_')) {
            return 0;
        }
    }
    return !digits;
}

int
assoc_factory_count(void)
{
    return FACTORY_N;
}

void
assoc_factory_row(int index, char *ext, int ext_n, char *app, int app_n, char *icon,
                  int icon_n)
{
    if (index < 0 || index >= FACTORY_N) {
        if (ext != NULL && ext_n > 0) {
            ext[0] = '\0';
        }
        if (app != NULL && app_n > 0) {
            app[0] = '\0';
        }
        if (icon != NULL && icon_n > 0) {
            icon[0] = '\0';
        }
        return;
    }
    copy_cap(ext, ext_n, g_factory[index].ext);
    copy_cap(app, app_n, g_factory[index].app);
    copy_cap(icon, icon_n, g_factory[index].icon);
}

int
assoc_factory(const char *ext, char *app, int app_n, char *icon, int icon_n)
{
    int i;

    if (app != NULL && app_n > 0) {
        app[0] = '\0';
    }
    if (icon != NULL && icon_n > 0) {
        icon[0] = '\0';
    }
    if (ext == NULL || ext[0] == '\0') {
        return 0;
    }
    for (i = 0; i < FACTORY_N; i++) {
        if (!same_text(g_factory[i].ext, ext)) {
            continue;
        }
        copy_cap(app, app_n, g_factory[i].app);
        copy_cap(icon, icon_n, g_factory[i].icon);
        return 1;
    }
    return 0;
}

const char *
assoc_resident_name(const char *id)
{
    if (same_text(id, "EDITOR.APP")) {
        return "Text Editor";
    }
    if (same_text(id, "PICTURE.APP")) {
        return "Picture Viewer";
    }
    if (same_text(id, "VIDEO.APP")) {
        return "Video Player";
    }
    if (same_text(id, "SOUND.APP")) {
        return "Sound Player";
    }
    return NULL;
}

static int
claims_ext(const AssocClaim *claims, int n, const char *app, const char *ext)
{
    int i;

    /* Viewer accepts explicit choices without competing for the default. */
    if (same_text(app, VIEWER_APP_ID) && ext && ext[0]) return assoc_viewer_available();
    for (i = 0; i < n; i++) {
        if (same_text(claims[i].app, app) && same_text(claims[i].ext, ext)) {
            return 1;
        }
    }
    return 0;
}

static int
claimant_count(const AssocClaim *claims, int n, const char *ext, char *first,
               int first_n)
{
    int i, j, count;

    count = 0;
    if (first != NULL && first_n > 0) {
        first[0] = '\0';
    }
    for (i = 0; i < n; i++) {
        if (!same_text(claims[i].ext, ext)) {
            continue;
        }
        for (j = 0; j < i; j++) {
            if (same_text(claims[j].ext, ext)
                && same_text(claims[j].app, claims[i].app)) {
                break;
            }
        }
        if (j < i) {
            continue;
        }
        if (count == 0) {
            copy_cap(first, first_n, claims[i].app);
        }
        count++;
    }
    return count;
}

static void
fill_icon(const AssocClaim *claims, int n, const char *app, const char *ext,
          const char *factory_app, const char *factory_icon, char *icon, int icon_n)
{
    int i;

    if (icon == NULL || icon_n <= 0) {
        return;
    }
    icon[0] = '\0';
    for (i = 0; i < n; i++) {
        if (!same_text(claims[i].app, app) || !same_text(claims[i].ext, ext)) {
            continue;
        }
        if (claims[i].icon[0] != '\0') {
            copy_cap(icon, icon_n, claims[i].icon);
            return;
        }
        break;
    }
    if (factory_app != NULL && same_text(app, factory_app)) {
        copy_cap(icon, icon_n, factory_icon);
    }
}

void
assoc_decide(const AssocClaim *claims, int n, const char *ext, const char *saved_app,
             AssocDecision *out)
{
    char factory_app[APP_ID_N], factory_icon[APP_ICON_N], sole[APP_ID_N];
    int has_factory, claimants;

    if (out == NULL) {
        return;
    }
    memset(out, 0, sizeof(*out));
    if (claims == NULL) {
        n = 0;
    }
    if (ext == NULL) {
        ext = "";
    }
    if (saved_app == NULL) {
        saved_app = "";
    }
    has_factory = assoc_factory(ext, factory_app, (int)sizeof(factory_app),
                                factory_icon, (int)sizeof(factory_icon));
    claimants = claimant_count(claims, n, ext, sole, (int)sizeof(sole));
    if (ext[0] == '\0') {
        out->kind = ASSOC_TEXT;
        return;
    }
    if (saved_app[0] != '\0') {
        copy_cap(out->app, (int)sizeof(out->app), saved_app);
        if (claims_ext(claims, n, saved_app, ext)) {
            out->kind = ASSOC_OPEN;
            out->declares = 1;
            fill_icon(claims, n, saved_app, ext, has_factory ? factory_app : NULL,
                      factory_icon, out->icon, (int)sizeof(out->icon));
            return;
        }
        out->kind = ASSOC_MISSING;
        return;
    }
    if (has_factory && claims_ext(claims, n, factory_app, ext)) {
        out->kind = ASSOC_OPEN;
        out->declares = 1;
        copy_cap(out->app, (int)sizeof(out->app), factory_app);
        fill_icon(claims, n, factory_app, ext, factory_app, factory_icon, out->icon,
                  (int)sizeof(out->icon));
        return;
    }
    if (claimants == 1) {
        out->kind = ASSOC_OPEN;
        out->declares = 1;
        copy_cap(out->app, (int)sizeof(out->app), sole);
        fill_icon(claims, n, sole, ext, has_factory ? factory_app : NULL, factory_icon,
                  out->icon, (int)sizeof(out->icon));
        return;
    }
    if (claimants > 1) {
        out->kind = ASSOC_CHOOSE;
        return;
    }
    out->kind = has_factory ? ASSOC_NONE : ASSOC_TEXT;
}

int
assoc_icon_of(const AssocClaim *claims, int n, const char *filename,
              const char *saved_app, char *icon, int cap)
{
    AssocDecision decision;
    char ext[APP_EXT_N];

    if (icon != NULL && cap > 0) {
        icon[0] = '\0';
    }
    assoc_ext_of(filename, ext, (int)sizeof(ext));
    if (ext[0] == '\0') {
        return 0;
    }
    assoc_decide(claims, n, ext, saved_app, &decision);
    if (decision.kind != ASSOC_OPEN || decision.icon[0] == '\0') {
        return 0;
    }
    copy_cap(icon, cap, decision.icon);
    return 1;
}

void
assoc_cache_reset(void)
{
    g_cache_n = 0;
    g_viewer_installed = FINDER_FALSE;
    memset(g_cache, 0, sizeof(g_cache));
    assoc_parse_abort();
}

void
assoc_parse_begin(const char *id)
{
    memset(g_pending, 0, sizeof(g_pending));
    g_pending_n = 0;
    g_pending_drop = 0;
    g_pending_id[0] = '\0';
    upper_copy(g_pending_id, (int)sizeof(g_pending_id), id);
}

int
assoc_parse_extensions(const char *list)
{
    char exts[APP_EXT_MAX + 8][APP_EXT_N];
    int n, i, kept;

    n = assoc_parse_extension_list(list, exts, APP_EXT_MAX + 8);
    kept = 0;
    for (i = 0; i < n; i++) {
        int j;

        for (j = 0; j < g_pending_n; j++) {
            if (strcmp(g_pending[j].ext, exts[i]) == 0) {
                break;
            }
        }
        if (j < g_pending_n) {
            continue;
        }
        if (g_pending_n >= APP_EXT_MAX) {
            g_pending_drop = 1;
            continue;
        }
        copy_cap(g_pending[g_pending_n].app, APP_ID_N, g_pending_id);
        copy_cap(g_pending[g_pending_n].ext, APP_EXT_N, exts[i]);
        g_pending[g_pending_n].icon[0] = '\0';
        g_pending_n++;
        kept++;
    }
    if (n > kept) {
        g_pending_drop = 1;
    }
    return g_pending_n;
}

void
assoc_parse_icon(const char *ext, const char *icon)
{
    char token[APP_EXT_N];
    int i;

    if (!ext_token_ok(ext, token, (int)sizeof(token))) {
        return;
    }
    for (i = 0; i < g_pending_n; i++) {
        if (strcmp(g_pending[i].ext, token) != 0) {
            continue;
        }
        g_pending[i].icon[0] = '\0';
        if (assoc_icon_name_ok(icon)) {
            copy_cap(g_pending[i].icon, APP_ICON_N, icon);
        }
        return;
    }
}

int
assoc_parse_dropped(void)
{
    return g_pending_drop;
}

void
assoc_parse_commit(void)
{
    int i;

    if (g_pending_id[0] == '\0') {
        assoc_parse_abort();
        return;
    }
    /* Viewer has no extension rows but accepts any file by explicit choice. */
    if (same_text(g_pending_id, VIEWER_APP_ID)) {
        g_viewer_installed = FINDER_TRUE;
    }
    for (i = 0; i < g_pending_n && g_cache_n < APP_CLAIM_MAX; i++) {
        g_cache[g_cache_n] = g_pending[i];
        copy_cap(g_cache[g_cache_n].app, APP_ID_N, g_pending_id);
        g_cache_n++;
    }
    if (i < g_pending_n) {
        g_pending_drop = 1;
    }
    assoc_parse_abort();
}

void
assoc_parse_abort(void)
{
    memset(g_pending, 0, sizeof(g_pending));
    g_pending_n = 0;
    g_pending_id[0] = '\0';
}

static int
cache_has_app(const char *id)
{
    int i;

    for (i = 0; i < g_cache_n; i++) {
        if (same_text(g_cache[i].app, id)) {
            return 1;
        }
    }
    return 0;
}

int
assoc_collect(AssocClaim *out, int cap)
{
    int n, i, room, linked_defaults;

    if (out == NULL || cap <= 0) {
        return 0;
    }
    /* DOS apps claim extensions only through installed manifests. The
     * Linux build can also route to its linked editor and media players. */
    linked_defaults = !plat_is_dos();
    room = cap - (linked_defaults ? FACTORY_N : 0);
    if (room < 0) {
        room = 0;
    }
    n = g_cache_n;
    if (n > room) {
        n = room;
    }
    if (n > 0) {
        memcpy(out, g_cache, (size_t)n * sizeof(*out));
    }
    for (i = 0; linked_defaults && i < FACTORY_N && n < cap; i++) {
        if (cache_has_app(g_factory[i].app)) {
            continue;
        }
        memset(&out[n], 0, sizeof(out[n]));
        copy_cap(out[n].app, APP_ID_N, g_factory[i].app);
        copy_cap(out[n].ext, APP_EXT_N, g_factory[i].ext);
        copy_cap(out[n].icon, APP_ICON_N, g_factory[i].icon);
        n++;
    }
    return n;
}

int
assoc_viewer_available(void)
{
    return !plat_is_dos() || g_viewer_installed;
}

int
assoc_text_available(void)
{
    return !plat_is_dos() || app_catalog_cached("EDITOR.APP", NULL, 0);
}

void
assoc_saved(const char *ext, char *app, int app_n)
{
    FinderPrefs prefs;
    int i;

    if (app == NULL || app_n <= 0) {
        return;
    }
    app[0] = '\0';
    if (ext == NULL || ext[0] == '\0') {
        return;
    }
    prefs_get(&prefs);
    for (i = 0; i < prefs.assoc_count; i++) {
        if (!same_text(prefs.assoc_ext[i], ext)) {
            continue;
        }
        copy_cap(app, app_n, prefs.assoc_app[i]);
        return;
    }
}

int
assoc_store(const char *ext, const char *app)
{
    FinderPrefs prefs;
    char token[APP_EXT_N];
    int i, j;

    if (!ext_token_ok(ext, token, (int)sizeof(token))) {
        return -1;
    }
    prefs_get(&prefs);
    for (i = 0; i < prefs.assoc_count; i++) {
        if (same_text(prefs.assoc_ext[i], token)) {
            break;
        }
    }
    if (app == NULL || app[0] == '\0') {
        if (i < prefs.assoc_count) {
            for (j = i; j < prefs.assoc_count - 1; j++) {
                memcpy(prefs.assoc_ext[j], prefs.assoc_ext[j + 1], APP_EXT_N);
                memcpy(prefs.assoc_app[j], prefs.assoc_app[j + 1], APP_ID_N);
            }
            prefs.assoc_count--;
        }
    } else if (i < prefs.assoc_count) {
        upper_copy(prefs.assoc_app[i], APP_ID_N, app);
    } else if (prefs.assoc_count < APP_ASSOC_MAX) {
        copy_cap(prefs.assoc_ext[prefs.assoc_count], APP_EXT_N, token);
        upper_copy(prefs.assoc_app[prefs.assoc_count], APP_ID_N, app);
        prefs.assoc_count++;
    } else {
        return -1;
    }
    prefs_set(&prefs);
    return 0;
}

int
assoc_app_declares(const char *id, const char *ext)
{
    int n;

    n = assoc_collect(g_live, APP_CLAIM_MAX);
    return claims_ext(g_live, n, id, ext);
}

void
assoc_decide_live(const char *filename, AssocDecision *out)
{
    char ext[APP_EXT_N], saved[APP_ID_N];
    int n;

    assoc_ext_of(filename, ext, (int)sizeof(ext));
    saved[0] = '\0';
    if (ext[0] != '\0') {
        assoc_saved(ext, saved, (int)sizeof(saved));
    }
    n = assoc_collect(g_live, APP_CLAIM_MAX);
    assoc_decide(g_live, n, ext, saved, out);
}

int
assoc_icon_name(const char *filename, char *icon, int n)
{
    AssocDecision decision;

    if (icon != NULL && n > 0) {
        icon[0] = '\0';
    }
    assoc_decide_live(filename, &decision);
    if (decision.kind != ASSOC_OPEN || decision.icon[0] == '\0') {
        return 0;
    }
    copy_cap(icon, n, decision.icon);
    return 1;
}
