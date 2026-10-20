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

void editor_rebuild_lines(EditorDoc *d);
int  editor_grow(EditorDoc *d, unsigned need);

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

    e = plat_host_path(logical, host, (int)sizeof(host));
    if (e != 0) {
        ui_alert(fs_err_text(e == PLAT_ERR_SANDBOX ? FS_ERR_SANDBOX : e));
        return 0;
    }
    if (stat(host, &st) != 0) {
        ui_alert("The item could not be found.");
        return 0;
    }
    flen = (long)st.st_size;
    cap = max_cap_now();
    if (flen < 0 || (unsigned long)flen > (unsigned long)cap) {
        ui_alert("This file is too large to open.");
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
    if (d->buf) {
        free(d->buf);
        d->buf = NULL;
    }
    d->buf = (char *)malloc((size_t)nread + 1u);
    if (d->buf == NULL) {
        err = "There is not enough memory.";
        goto done;
    }
    o = 0;
    for (i = 0; i < (unsigned)nread; i++) {
        if (raw[i] == '\r') {
            if (i + 1 < (unsigned)nread && raw[i + 1] == '\n') {
                continue;
            }
            d->buf[o++] = '\n';
        } else {
            d->buf[o++] = raw[i];
        }
    }
    d->buf[o] = '\0';
    d->len = o;
    d->cap = (unsigned)nread + 1u;
    d->max_cap = cap;
    free(raw);
    raw = NULL;
    strncpy(d->path, logical, sizeof(d->path) - 1);
    d->path[sizeof(d->path) - 1] = '\0';
    fs_basename(logical, d->title, (int)sizeof(d->title));
    d->caret = 0;
    d->sel_a = d->sel_b = 0;
    d->dirty = 0;
    {
        FinderPrefs pref;
        prefs_get(&pref);
        d->wrap = pref.wrap ? 1 : 0;
    }
    d->caret_end = 0;
    d->untitled = 0;
    d->scroll_x = d->scroll_y = 0;
    writable = (access(host, W_OK) == 0);
    d->readonly = writable ? 0 : 1;
    editor_rebuild_lines(d);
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
        ui_alert(err);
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

    e = plat_host_path(logical, host, (int)sizeof(host));
    if (e != 0) {
        ui_alert(fs_err_text(e == PLAT_ERR_SANDBOX ? FS_ERR_SANDBOX : e));
        return 0;
    }

    ui_cursor_begin_io((unsigned long)d->len);
    fp = fopen(host, "wb");
    if (fp == NULL) {
        err = "That item is locked or not writable.";
        goto done;
    }
    for (i = 0; i < d->len; i++) {
        if (d->buf[i] == '\n') {
            if (fputc('\r', fp) == EOF || fputc('\n', fp) == EOF) {
                err = "The disk is full.";
                goto done;
            }
        } else {
            if (fputc((unsigned char)d->buf[i], fp) == EOF) {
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
    d->dirty = 0;
    d->untitled = 0;
    d->readonly = 0;
    rc = 1;
done:
    if (fp != NULL) {
        fclose(fp);
    }
    ui_cursor_end_io();
    if (err) {
        ui_alert(err);
    }
    return rc;
}
