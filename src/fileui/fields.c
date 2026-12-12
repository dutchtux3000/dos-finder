#include <string.h>
#include "fileui/fileui.h"
#include "fs/fs.h"
#include "platform/plat.h"

static int
is_83_char(int ch)
{
    if ((ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z')
        || (ch >= '0' && ch <= '9')) {
        return 1;
    }
    return strchr("!#$%&'()-@^_`{}~", ch) != NULL;
}

static int
partial_83(const char *s)
{
    int stem, ext, dot, i;
    unsigned char c;

    stem = 0;
    ext = 0;
    dot = 0;
    if (s == NULL) {
        return 0;
    }
    for (i = 0; s[i] != '\0'; i++) {
        c = (unsigned char)s[i];
        if (c == '.') {
            if (dot || stem == 0) {
                return 0;
            }
            dot = 1;
            continue;
        }
        if (!is_83_char((int)c)) {
            return 0;
        }
        if (dot) {
            ext++;
            if (ext > 3) {
                return 0;
            }
        } else {
            stem++;
            if (stem > 8) {
                return 0;
            }
        }
    }
    return 1;
}

static int
accept_short(void *ctx, const char *text)
{
    (void)ctx;
    return partial_83(text);
}

static int
accept_lfn(void *ctx, const char *text)
{
    (void)ctx;
    return strpbrk(text, "\\/:*?\"<>|") == NULL;
}

static int
accept_volume(void *ctx, const char *text)
{
    (void)ctx;
    return strpbrk(text, "*?/\\|.,;:+=<>[]\"") == NULL;
}

void
fileui_field_short_set(char *text, UiTextField *f, const char *name, int select_all)
{
    ui_field_set(text, f, name, select_all, 13);
    f->accept = accept_short;
    f->byte_max = 126;
}

void
fileui_field_volume_set(char *text, UiTextField *f, const char *name, int select_all)
{
    ui_field_set(text, f, name, select_all, 12);
    f->accept = accept_volume;
    f->byte_max = 126;
}

void
fileui_field_name_set(char *text, UiTextField *f, const char *name, int select_all,
                      const char *dir)
{
    int c, p, lfn, limit;
    char saved[UI_FIELD_N];

    lfn = plat_name_limits(dir, &c, &p);
    limit = fs_name_max(dir);
    if (limit < 0) {
        limit = 0;
    }
    if (limit >= UI_FIELD_N) {
        limit = UI_FIELD_N - 1;
    }
    strncpy(saved, name != NULL ? name : "", sizeof(saved) - 1);
    saved[sizeof(saved) - 1] = '\0';
    name = saved;
    ui_field_set(text, f, "", 0, UI_FIELD_N);
    /* Preserve the full default even if a different target cannot store it. */
    strcpy(text, saved);
    f->caret = (int)strlen(text);
    f->sel_a = select_all ? 0 : f->caret;
    f->sel_b = f->caret;
    f->maxlen = limit;
    f->accept = lfn ? accept_lfn : accept_short;
    f->byte_max = lfn ? 255 : 126;
}

static int
valid_name(void *ctx, const char *text)
{
    const UiTextField *options;

    options = (const UiTextField *)ctx;
    return options->accept == accept_lfn ? fs_valid_component(text) : fs_valid_83(text);
}

static int
valid_volume(void *ctx, const char *text)
{
    (void)ctx;
    return fs_valid_volume_label(text);
}

/* Same bytes ftp_child_path accepts for one remote component. */
static int
accept_remote(void *ctx, const char *text)
{
    const unsigned char *p;

    (void)ctx;
    if (text == NULL) {
        return 0;
    }
    for (p = (const unsigned char *)text; *p != '\0'; p++) {
        if (*p < 32 || *p == 127 || *p == '/' || *p == '\\') {
            return 0;
        }
    }
    return 1;
}

int
fileui_remote_name_ok(const char *name)
{
    if (name == NULL || name[0] == '\0' || !accept_remote(NULL, name)) {
        return 0;
    }
    if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0) {
        return 0;
    }
    return strlen(name) < (size_t)FS_NAME_N;
}

void
fileui_field_remote_set(char *text, UiTextField *f, const char *name, int select_all)
{
    ui_field_set(text, f, name != NULL ? name : "", select_all, UI_FIELD_N);
    f->maxlen = FS_NAME_N - 1;
    f->accept = accept_remote;
    f->byte_max = 255;
}

static int
valid_remote(void *ctx, const char *text)
{
    (void)ctx;
    return fileui_remote_name_ok(text);
}

int
fileui_prompt_remote_name(const char *msg, const char *ok, const char *def, char *out,
                          int n)
{
    UiTextField options;
    char initial[UI_FIELD_N];

    memset(&options, 0, sizeof(options));
    fileui_field_remote_set(initial, &options, def, 1);
    return ui_prompt_field(msg, ok, initial, out, n, &options, valid_remote, NULL);
}

int
fileui_prompt_name(const char *msg, const char *ok, const char *def, char *out, int n,
                   const char *dir)
{
    UiTextField options;
    char initial[UI_FIELD_N];

    memset(&options, 0, sizeof(options));
    fileui_field_name_set(initial, &options, def, 1, dir);
    return ui_prompt_field(msg, ok, initial, out, n, &options, valid_name, &options);
}

int
fileui_prompt_volume(const char *def, char *out, int n)
{
    UiTextField options;
    char initial[12];

    memset(&options, 0, sizeof(options));
    fileui_field_volume_set(initial, &options, def, 1);
    return ui_prompt_field("Rename this disk (1-11 characters):", "Rename", initial,
                           out, n, &options, valid_volume, NULL);
}
