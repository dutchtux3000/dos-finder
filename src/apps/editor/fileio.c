#include <string.h>
#include <errno.h>
#include "apps/editor/editor.h"
#include "platform/plat.h"
#include "fs/fs.h"
#include "host/document.h"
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

/* OLE compound files are binary Word documents. A NUL in the first 512
 * bytes is the other non-text signal. Plain-text .DOC files pass both. */
static int
text_rejected(const char *text, unsigned n)
{
    static const unsigned char ole[] = {0xD0, 0xCF, 0x11, 0xE0, 0xA1, 0xB1, 0x1A, 0xE1};
    unsigned i;

    if (n >= (unsigned)sizeof(ole) && memcmp(text, ole, sizeof(ole)) == 0) {
        return 1;
    }
    if (n > 512u) {
        n = 512u;
    }
    for (i = 0; i < n; i++) {
        if (text[i] == '\0') {
            return 1;
        }
    }
    return 0;
}

static int
load_text(EditorDoc *d, const char *logical, uint32_t supplied, int *error,
          const char **message)
{
    DfAppDocumentInfo info;
    char *text;
    unsigned long size, got;
    unsigned cap;
    uint32_t doc, reader, previous;
    int e, nread, readonly, result;

    cap = max_cap_now();
    doc = supplied;
    if (doc) {
        if (finder_document_retain(doc) != 0) {
            return load_failure(error, message, EINVAL,
                                "The file could not be opened.");
        }
    } else {
        doc = finder_document_open(logical);
    }
    if (doc == 0) {
        return load_failure(error, message, ENOMEM, "There is not enough memory.");
    }
    memset(&info, 0, sizeof(info));
    info.size = sizeof(info);
    e = finder_document_info(doc, &info);
    if (e != 0) {
        finder_document_release(doc);
        return load_failure(error, message, e, fs_err_text(e));
    }
    if (info.size_bytes < 0
        || (unsigned long long)info.size_bytes > (unsigned long long)cap) {
        finder_document_release(doc);
        return load_failure(error, message, EFBIG, "This file is too large to open.");
    }
    size = (unsigned long)info.size_bytes;
    result = 0;
    reader = 0;
    text = NULL;
    /* Allocate before the snapshot so a zip that grows during that
     * allocation is still rejected as too large. */
    ui_cursor_begin_io(size);
    text = (char *)editor_buffer_resize(&d->text, NULL, size + 1ul);
    if (text == NULL) {
        load_failure(error, message, ENOMEM, "There is not enough memory.");
        goto done;
    }
    reader = finder_document_open_read(doc);
    if (reader == 0) {
        e = finder_document_error(doc);
        if (e == 0) {
            e = EIO;
        }
        load_failure(error, message, e,
                     e == EFBIG ? "This file is too large to open." : fs_err_text(e));
        goto done;
    }
    if (finder_document_file_size(doc, &got) != 0) {
        load_failure(error, message, EIO, "The file could not be read.");
        goto done;
    }
    if (got > size) {
        load_failure(error, message, EFBIG, "This file is too large to open.");
        goto done;
    }
    nread = finder_document_read(reader, text, (uint32_t)size);
    if (nread < 0) {
        e = errno ? errno : EIO;
        load_failure(error, message, e, "The file could not be read.");
        goto done;
    }
    finder_document_close(reader);
    reader = 0;
    if (text_rejected(text, (unsigned)nread)) {
        load_failure(error, message, EINVAL, "This file does not look like text.");
        goto done;
    }
    readonly = (info.flags & DF_APP_DOC_SAVE) != 0 ? 0 : 1;
    previous = d->source_doc;
    adopt_text(d, logical, text, (unsigned)nread, (unsigned)size, cap, readonly);
    text = NULL;
    if (previous != 0) {
        finder_document_release(previous);
    }
    d->source_doc = doc;
    doc = 0;
    result = 1;
done:
    if (reader != 0) {
        finder_document_close(reader);
    }
    if (doc != 0) {
        finder_document_release(doc);
    }
    editor_buffer_resize(&d->text, text, 0);
    ui_cursor_end_io();
    return result;
}

int
editor_load_document(EditorDoc *d, const char *logical, uint32_t supplied)
{
    unsigned long started;
    const char *message;
    int error, result;

    started = plat_msec();
    error = 0;
    message = NULL;
    result = load_text(d, logical, supplied, &error, &message);
    plat_log_step(started, "editor load %s: %u bytes, error %d (%s)", logical,
                  result ? d->text.len : 0u, error,
                  error == 0     ? "ok"
                  : error < 1000 ? strerror(error)
                                 : fs_err_text(error));
    if (message != NULL) {
        ui_error(message);
    }
    return result;
}

int
editor_load_into(EditorDoc *d, const char *logical)
{
    return editor_load_document(d, logical, 0);
}

int
editor_write_path(EditorDoc *d, const char *logical)
{
    DfAppDocumentInfo info;
    char chunk[512];
    unsigned i, n;
    uint32_t save, neu, previous;
    int ch;

    ui_cursor_begin_io((unsigned long)d->text.len);
    save = finder_save_begin_to(d->source_doc, logical);
    if (save == 0) {
        ui_cursor_end_io();
        return 0;
    }
    n = 0;
    for (i = 0; i < d->text.len; i++) {
        ch = (unsigned char)d->text.buf[i];
        if (ch == '\n') {
            if (n + 2u > sizeof(chunk)) {
                if (finder_save_write(save, chunk, n) != (int)n) {
                    finder_save_abort(save);
                    ui_cursor_end_io();
                    return 0;
                }
                n = 0;
            }
            chunk[n++] = '\r';
            chunk[n++] = '\n';
        } else {
            if (n + 1u > sizeof(chunk)) {
                if (finder_save_write(save, chunk, n) != (int)n) {
                    finder_save_abort(save);
                    ui_cursor_end_io();
                    return 0;
                }
                n = 0;
            }
            chunk[n++] = (char)ch;
        }
    }
    if (n > 0 && finder_save_write(save, chunk, n) != (int)n) {
        finder_save_abort(save);
        ui_cursor_end_io();
        return 0;
    }
    neu = finder_save_commit(save);
    ui_cursor_end_io();
    if (neu == 0) {
        return 0;
    }
    memset(&info, 0, sizeof(info));
    info.size = sizeof(info);
    if (finder_document_info(neu, &info) != 0 || info.location[0] == '\0') {
        finder_document_release(neu);
        ui_error("The file could not be saved.");
        return 0;
    }
    previous = d->source_doc;
    strncpy(d->path, info.location, sizeof(d->path) - 1);
    d->path[sizeof(d->path) - 1] = '\0';
    fs_basename(info.location, d->title, (int)sizeof(d->title));
    editor_buffer_undo_mark_saved(&d->text);
    d->untitled = 0;
    d->text.readonly = (info.flags & DF_APP_DOC_SAVE) == 0 ? 1 : 0;
    d->source_doc = neu;
    if (previous != 0 && previous != neu) {
        finder_document_release(previous);
    }
    return 1;
}
