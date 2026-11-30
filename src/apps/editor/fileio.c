#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>
#include <sys/stat.h>
#include "apps/editor/editor.h"
#include "platform/plat.h"
#include "platform/plat_memory.h"
#include "fs/fs.h"
#include "shell/prefs.h"

static unsigned
max_cap_now(void)
{
    unsigned long rem, cap;
    rem = plat_mem_remaining();
    cap = rem / 4ul;
    if (cap > ED_MAX_BYTES) {
        cap = ED_MAX_BYTES;
    }
    if (cap < 4096ul) {
        cap = 4096ul;
    }
    return (unsigned)cap;
}

/* CRLF contracts in place; lone CR becomes LF. The write index never
 * overtakes the read index, and the caller reserves the NUL byte. */
static unsigned
normalize_text(char *text, unsigned length)
{
    unsigned i, out;

    out = 0;
    for (i = 0; i < length; i++) {
        if (text[i] == '\r') {
            if (i + 1u < length && text[i + 1u] == '\n') {
                continue;
            }
            text[out++] = '\n';
        } else {
            text[out++] = text[i];
        }
    }
    text[out] = '\0';
    return out;
}

static void
adopt_text(EditorDoc *d, const char *logical, char *text, unsigned length,
           unsigned capacity, unsigned max_cap, int readonly)
{
    FinderPrefs pref;

    length = normalize_text(text, length);
    editor_buffer_undo_clear(&d->text);
    editor_buffer_resize(&d->text, d->text.buf, 0);
    d->text.buf = text;
    d->text.len = length;
    /* Capacity counts payload bytes; the allocation also owns one NUL. */
    d->text.cap = capacity;
    d->text.max_cap = max_cap;
    if (logical != d->path) {
        strncpy(d->path, logical, sizeof(d->path) - 1);
        d->path[sizeof(d->path) - 1] = '\0';
    }
    fs_basename(logical, d->title, (int)sizeof(d->title));
    d->text.caret = d->text.sel_a = d->text.sel_b = 0;
    d->text.dirty = 0;
    prefs_get(&pref);
    d->text.wrap = pref.wrap ? 1 : 0;
    d->text.caret_end = 0;
    d->untitled = 0;
    d->scroll_x = d->scroll_y = 0;
    d->text.readonly = readonly;
    editor_buffer_rebuild_lines(&d->text);
}

static int
load_failure(int *error, const char **message, int code, const char *text)
{
    *error = code;
    *message = text;
    return 0;
}

static int
write_zip_entry(EditorDoc *d, const char *logical)
{
    char *raw;
    unsigned long cap, o;
    unsigned i;
    int e;

    cap = (unsigned long)d->text.len * 2ul + 1ul;
    raw = (char *)plat_block_alloc(cap);
    if (raw == NULL) {
        ui_error("There is not enough memory.");
        return 0;
    }
    o = 0;
    for (i = 0; i < d->text.len; i++) {
        if (d->text.buf[i] == '\n') {
            raw[o++] = '\r';
            raw[o++] = '\n';
        } else {
            raw[o++] = d->text.buf[i];
        }
    }
    ui_cursor_begin_io((unsigned long)d->text.len);
    e = fs_zip_write(logical, raw, o);
    plat_block_free(raw);
    ui_cursor_end_io();
    if (e != 0) {
        ui_error(fs_err_text(e));
        return 0;
    }
    strncpy(d->path, logical, sizeof(d->path) - 1);
    d->path[sizeof(d->path) - 1] = '\0';
    fs_basename(logical, d->title, (int)sizeof(d->title));
    editor_buffer_undo_mark_saved(&d->text);
    d->untitled = 0;
    d->text.readonly = 0;
    return 1;
}

static int
load_text(EditorDoc *d, const char *logical, int *error, const char **message)
{
    char host[PLAT_PATH_N];
    FILE *fp;
    char *text;
    struct stat st;
    unsigned long size, nread;
    unsigned cap, i, sniff;
    int e, is_zip, is_dir, readonly, result;

    cap = max_cap_now();
    is_zip = fs_zip_is_inside(logical);
    size = 0;
    if (is_zip) {
        is_dir = 0;
        e = fs_zip_stat(logical, &is_dir, &size, NULL);
        if (e != 0) {
            return load_failure(error, message, e, fs_err_text(e));
        }
        if (is_dir) {
            return load_failure(error, message, EISDIR, fs_err_text(EISDIR));
        }
    } else {
        e = plat_host_path(logical, host, (int)sizeof(host));
        if (e != 0) {
            e = e == PLAT_ERR_SANDBOX ? FS_ERR_SANDBOX : e;
            return load_failure(error, message, e, fs_err_text(e));
        }
        if (stat(host, &st) != 0) {
            e = errno ? errno : ENOENT;
            return load_failure(error, message, e, "The item could not be found.");
        }
        if (st.st_size < 0 || (unsigned long long)st.st_size > (unsigned long long)cap) {
            return load_failure(error, message, EFBIG, "This file is too large to open.");
        }
        size = (unsigned long)st.st_size;
    }
    if (size > (unsigned long)cap) {
        return load_failure(error, message, EFBIG, "This file is too large to open.");
    }
    result = 0;
    fp = NULL;
    ui_cursor_begin_io(size);
    text = (char *)editor_buffer_resize(&d->text, NULL, size + 1ul);
    if (text == NULL) {
        load_failure(error, message, ENOMEM, "There is not enough memory.");
        goto done;
    }
    if (is_zip) {
        e = fs_zip_read_into(logical, text, size, &nread);
        if (e != 0) {
            load_failure(error, message, e,
                         e == EFBIG ? "This file is too large to open." : fs_err_text(e));
            goto done;
        }
        readonly = fs_zip_writable(logical) ? 0 : 1;
    } else {
        fp = fopen(host, "rb");
        if (fp == NULL) {
            e = errno ? errno : ENOENT;
            load_failure(error, message, e, "The item could not be found.");
            goto done;
        }
        nread = (unsigned long)fread(text, 1, (size_t)size, fp);
        if (ferror(fp)) {
            e = errno ? errno : EIO;
            load_failure(error, message, e, "The file could not be read.");
            goto done;
        }
        fclose(fp);
        fp = NULL;
        readonly = access(host, W_OK) == 0 ? 0 : 1;
    }
    sniff = (unsigned)(nread < 512ul ? nread : 512ul);
    for (i = 0; i < sniff; i++) {
        if (text[i] == '\0') {
            load_failure(error, message, EINVAL, "This file does not look like text.");
            goto done;
        }
    }
    adopt_text(d, logical, text, (unsigned)nread, (unsigned)size, cap, readonly);
    text = NULL;
    result = 1;
done:
    if (fp != NULL) {
        fclose(fp);
    }
    editor_buffer_resize(&d->text, text, 0);
    ui_cursor_end_io();
    return result;
}

int
editor_load_into(EditorDoc *d, const char *logical)
{
    unsigned long started;
    const char *message;
    int error, result;

    started = plat_msec();
    error = 0;
    message = NULL;
    result = load_text(d, logical, &error, &message);
    plat_log_step(started, "editor load %s: %u bytes, error %d (%s)", logical,
                  result ? d->text.len : 0u, error,
                  error == 0 ? "ok" : error < 1000 ? strerror(error) : fs_err_text(error));
    if (message != NULL) {
        ui_error(message);
    }
    return result;
}

int
editor_write_path(EditorDoc *d, const char *logical)
{
    char host[PLAT_PATH_N];
    FILE *fp;
    unsigned i;
    int e, rc;
    const char *err;

    err = NULL;
    rc = 0;
    fp = NULL;

    if (fs_zip_is_inside(logical)) {
        return write_zip_entry(d, logical);
    }

    e = plat_host_path(logical, host, (int)sizeof(host));
    if (e != 0) {
        ui_error(fs_err_text(e == PLAT_ERR_SANDBOX ? FS_ERR_SANDBOX : e));
        return 0;
    }

    ui_cursor_begin_io((unsigned long)d->text.len);
    fp = fopen(host, "wb");
    if (fp == NULL) {
        err = "That item is locked or not writable.";
        goto done;
    }
    for (i = 0; i < d->text.len; i++) {
        if (d->text.buf[i] == '\n') {
            if (fputc('\r', fp) == EOF || fputc('\n', fp) == EOF) {
                err = "The disk is full.";
                goto done;
            }
        } else {
            if (fputc((unsigned char)d->text.buf[i], fp) == EOF) {
                err = "The disk is full.";
                goto done;
            }
        }
    }
    fclose(fp);
    fp = NULL;
    ui_cursor_end_io();
    strncpy(d->path, logical, sizeof(d->path) - 1);
    d->path[sizeof(d->path) - 1] = '\0';
    fs_basename(logical, d->title, (int)sizeof(d->title));
    editor_buffer_undo_mark_saved(&d->text);
    d->untitled = 0;
    d->text.readonly = 0;
    rc = 1;
done:
    if (fp != NULL) {
        fclose(fp);
    }
    ui_cursor_end_io();
    if (err) {
        ui_error(err);
    }
    return rc;
}
