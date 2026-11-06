#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>
#include <sys/stat.h>
#include "editor/editor.h"
#include "platform/plat.h"
#include "fs/fs.h"
#include "app/prefs.h"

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

static int
load_zip_entry(EditorDoc *d, const char *logical)
{
    void *rawp;
    char *raw;
    unsigned long nread;
    unsigned cap, i, o;
    int e;
    const char *err;

    err = NULL;
    rawp = NULL;
    {
        int is_dir;
        unsigned long sz;

        is_dir = 0;
        sz = 0;
        e = fs_zip_stat(logical, &is_dir, &sz, NULL);
        if (e != 0) {
            ui_error(fs_err_text(e));
            return 0;
        }
        if (is_dir) {
            ui_error(fs_err_text(EISDIR));
            return 0;
        }
        cap = max_cap_now();
        if (sz > (unsigned long)cap) {
            ui_error("This file is too large to open.");
            return 0;
        }
    }
    e = fs_zip_read(logical, &rawp, &nread);
    if (e != 0) {
        ui_error(fs_err_text(e));
        return 0;
    }
    raw = (char *)rawp;
    if (nread > (unsigned long)cap) {
        free(raw);
        ui_error("This file is too large to open.");
        return 0;
    }
    ui_cursor_begin_io(nread);
    {
        unsigned long k, sniff;
        sniff = nread < 512ul ? nread : 512ul;
        for (k = 0; k < sniff; k++) {
            if (raw[k] == '\0') {
                err = "This file does not look like text.";
                goto done;
            }
        }
    }
    if (d->text.buf) {
        free(d->text.buf);
        d->text.buf = NULL;
    }
    d->text.buf = (char *)malloc((size_t)nread + 1u);
    if (d->text.buf == NULL) {
        err = "There is not enough memory.";
        goto done;
    }
    o = 0;
    for (i = 0; i < (unsigned)nread; i++) {
        if (raw[i] == '\r') {
            if (i + 1 < (unsigned)nread && raw[i + 1] == '\n') {
                continue;
            }
            d->text.buf[o++] = '\n';
        } else {
            d->text.buf[o++] = raw[i];
        }
    }
    d->text.buf[o] = '\0';
    d->text.len = o;
    d->text.cap = (unsigned)nread + 1u;
    d->text.max_cap = cap;
    strncpy(d->path, logical, sizeof(d->path) - 1);
    d->path[sizeof(d->path) - 1] = '\0';
    fs_basename(logical, d->title, (int)sizeof(d->title));
    d->text.caret = 0;
    d->text.sel_a = d->text.sel_b = 0;
    d->text.dirty = 0;
    {
        FinderPrefs pref;
        prefs_get(&pref);
        d->text.wrap = pref.wrap ? 1 : 0;
    }
    d->text.caret_end = 0;
    d->untitled = 0;
    d->scroll_x = d->scroll_y = 0;
    d->text.readonly = fs_zip_writable(logical) ? 0 : 1;
    editor_buffer_rebuild_lines(&d->text);
done:
    free(raw);
    ui_cursor_end_io();
    if (err) {
        ui_error(err);
        return 0;
    }
    return 1;
}

static int
write_zip_entry(EditorDoc *d, const char *logical)
{
    char *raw;
    unsigned long cap, o;
    unsigned i;
    int e;

    cap = (unsigned long)d->text.len * 2ul + 1ul;
    raw = (char *)malloc((size_t)cap);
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
    free(raw);
    ui_cursor_end_io();
    if (e != 0) {
        ui_error(fs_err_text(e));
        return 0;
    }
    strncpy(d->path, logical, sizeof(d->path) - 1);
    d->path[sizeof(d->path) - 1] = '\0';
    fs_basename(logical, d->title, (int)sizeof(d->title));
    d->text.dirty = 0;
    d->untitled = 0;
    d->text.readonly = 0;
    return 1;
}

int
editor_load_into(EditorDoc *d, const char *logical)
{
    char host[PLAT_PATH_N];
    FILE *fp;
    long flen;
    unsigned cap, i, o;
    char *raw;
    struct stat st;
    int e, writable, rc;
    size_t nread;
    const char *err;

    err = NULL;
    rc = 0;
    raw = NULL;
    fp = NULL;

    if (fs_zip_is_inside(logical)) {
        return load_zip_entry(d, logical);
    }

    e = plat_host_path(logical, host, (int)sizeof(host));
    if (e != 0) {
        ui_error(fs_err_text(e == PLAT_ERR_SANDBOX ? FS_ERR_SANDBOX : e));
        return 0;
    }
    if (stat(host, &st) != 0) {
        ui_error("The item could not be found.");
        return 0;
    }
    flen = (long)st.st_size;
    cap = max_cap_now();
    if (flen < 0 || (unsigned long)flen > (unsigned long)cap) {
        ui_error("This file is too large to open.");
        return 0;
    }

    ui_cursor_begin_io((unsigned long)flen);
    fp = fopen(host, "rb");
    if (fp == NULL) {
        err = "The item could not be found.";
        goto done;
    }
    raw = (char *)malloc((size_t)flen + 1u);
    if (raw == NULL) {
        err = "There is not enough memory.";
        goto done;
    }
    nread = fread(raw, 1, (size_t)flen, fp);
    fclose(fp);
    fp = NULL;
    ui_cursor_end_io();
    raw[nread] = '\0';
    {
        size_t sniff, k;
        sniff = nread < 512 ? nread : 512;
        for (k = 0; k < sniff; k++) {
            if (raw[k] == '\0') {
                err = "This file does not look like text.";
                goto done;
            }
        }
    }
    if (d->text.buf) {
        free(d->text.buf);
        d->text.buf = NULL;
    }
    d->text.buf = (char *)malloc((size_t)nread + 1u);
    if (d->text.buf == NULL) {
        err = "There is not enough memory.";
        goto done;
    }
    o = 0;
    for (i = 0; i < (unsigned)nread; i++) {
        if (raw[i] == '\r') {
            if (i + 1 < (unsigned)nread && raw[i + 1] == '\n') {
                continue;
            }
            d->text.buf[o++] = '\n';
        } else {
            d->text.buf[o++] = raw[i];
        }
    }
    d->text.buf[o] = '\0';
    d->text.len = o;
    d->text.cap = (unsigned)nread + 1u;
    d->text.max_cap = cap;
    free(raw);
    raw = NULL;
    strncpy(d->path, logical, sizeof(d->path) - 1);
    d->path[sizeof(d->path) - 1] = '\0';
    fs_basename(logical, d->title, (int)sizeof(d->title));
    d->text.caret = 0;
    d->text.sel_a = d->text.sel_b = 0;
    d->text.dirty = 0;
    {
        FinderPrefs pref;
        prefs_get(&pref);
        d->text.wrap = pref.wrap ? 1 : 0;
    }
    d->text.caret_end = 0;
    d->untitled = 0;
    d->scroll_x = d->scroll_y = 0;
    writable = (access(host, W_OK) == 0);
    d->text.readonly = writable ? 0 : 1;
    editor_buffer_rebuild_lines(&d->text);
    rc = 1;
done:
    if (fp != NULL) {
        fclose(fp);
    }
    if (raw != NULL) {
        free(raw);
    }
    ui_cursor_end_io();
    if (err) {
        ui_error(err);
    }
    return rc;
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
    d->text.dirty = 0;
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
