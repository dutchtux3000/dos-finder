#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "apps/editor/editor.h"
#include "shell/prefs.h"
#include "platform/plat.h"
#include "platform/plat_memory.h"
#include "fs/fs.h"
#include "zip/zipio.h"

#define LARGE_BYTES 131072ul

static struct {
    void *pointer;
    unsigned long bytes;
} blocks[64];
static unsigned long live_bytes, peak_bytes, load_bytes;
static int full_allocations, fail_allocation, read_fault, short_read;
static int grow_zip_on_allocate;
static int cursor_depth, cursor_begins, cursor_ends, errors;
static void *load_pointer;
static char last_error[160];

size_t __real_fread(void *p, size_t size, size_t count, FILE *fp);
size_t __wrap_fread(void *p, size_t size, size_t count, FILE *fp);
int __real_ferror(FILE *fp);
int __wrap_ferror(FILE *fp);

size_t
__wrap_fread(void *p, size_t size, size_t count, FILE *fp)
{
    if (read_fault && count > 3) {
        errno = EIO;
        return __real_fread(p, size, 3, fp);
    }
    if (short_read && count > 1) {
        return __real_fread(p, size, count / 2, fp);
    }
    return __real_fread(p, size, count, fp);
}

int
__wrap_ferror(FILE *fp)
{
    return read_fault ? 1 : __real_ferror(fp);
}

void
ui_error(const char *message)
{
    errors++;
    snprintf(last_error, sizeof(last_error), "%s", message);
}

void
ui_cursor_begin_io(unsigned long size)
{
    (void)size;
    assert(cursor_depth == 0);
    cursor_depth++;
    cursor_begins++;
}

void
ui_cursor_end_io(void)
{
    /* The toolkit's end operation is idempotent. */
    if (cursor_depth == 0) {
        return;
    }
    assert(cursor_depth == 1);
    cursor_depth--;
    cursor_ends++;
}

void
prefs_get(FinderPrefs *prefs)
{
    memset(prefs, 0, sizeof(*prefs));
    prefs->wrap = 1;
}

/* Track the editor's allocator rather than the ZIP decoder's workspace. */
static void *
tracked_resize(void *pointer, unsigned long bytes)
{
    void *result;
    unsigned long old_bytes;
    int i;

    for (i = 0; i < 64; i++) {
        if (blocks[i].pointer == pointer) {
            break;
        }
    }
    assert(i < 64);
    old_bytes = pointer != NULL ? blocks[i].bytes : 0;
    if (bytes == 0) {
        plat_block_free(pointer);
        live_bytes -= old_bytes;
        blocks[i].pointer = NULL;
        blocks[i].bytes = 0;
        return NULL;
    }
    if (pointer == NULL && bytes == load_bytes) {
        full_allocations++;
        if (fail_allocation) {
            return NULL;
        }
    }
    if (grow_zip_on_allocate && pointer == NULL && bytes == load_bytes) {
        char host[PLAT_PATH_N];

        grow_zip_on_allocate = 0;
        assert(plat_host_path("C:/GROW.ZIP", host, (int)sizeof(host)) == 0);
        assert(zipio_write(host, NULL, "TEXT.TXT", "longer text", 11) == ZIPIO_OK);
    }
    result = plat_block_realloc(pointer, bytes);
    assert(result != NULL);
    blocks[i].pointer = result;
    blocks[i].bytes = bytes > old_bytes ? bytes : old_bytes;
    live_bytes += blocks[i].bytes - old_bytes;
    if (live_bytes > peak_bytes) {
        peak_bytes = live_bytes;
    }
    if (pointer == NULL && bytes == load_bytes) {
        load_pointer = result;
    }
    return result;
}

static void
init_doc(EditorDoc *doc)
{
    memset(doc, 0, sizeof(*doc));
    doc->text.resize = tracked_resize;
    doc->text.buf = (char *)tracked_resize(NULL, 4);
    memcpy(doc->text.buf, "old", 4);
    doc->text.len = doc->text.cap = 3;
    doc->text.max_cap = ED_MAX_BYTES;
    doc->text.dirty = 1;
    doc->text.caret = doc->text.sel_a = 2;
    doc->scroll_x = doc->scroll_y = 50;
    doc->untitled = 1;
    strcpy(doc->title, "Old document");
    editor_buffer_rebuild_lines(&doc->text);
}

static void
clear_doc(EditorDoc *doc)
{
    editor_buffer_undo_clear(&doc->text);
    editor_buffer_resize(&doc->text, doc->text.buf, 0);
    editor_buffer_resize(&doc->text, doc->text.lines, 0);
    assert(live_bytes == 0 && cursor_depth == 0 && cursor_begins == cursor_ends);
}

static void
write_local(const char *name, const char *bytes, unsigned long length)
{
    char host[PLAT_PATH_N];
    FILE *fp;

    assert(plat_host_path(name, host, (int)sizeof(host)) == 0);
    fp = fopen(host, "wb");
    assert(fp != NULL);
    assert(fwrite(bytes, 1, (size_t)length, fp) == length);
    assert(fclose(fp) == 0);
}

static void
add_zip(const char *archive, const char *entry, const char *bytes,
        unsigned long length, const char *password)
{
    char host[PLAT_PATH_N];

    assert(plat_host_path(archive, host, (int)sizeof(host)) == 0);
    if (access(host, F_OK) != 0) {
        assert(zipio_create(host, password) == ZIPIO_OK);
    }
    assert(zipio_write(host, password, entry, bytes, length) == ZIPIO_OK);
    if (password != NULL) {
        fs_zip_set_password(archive, password);
    }
}

static void
check_load(const char *path, unsigned long size, const char *expected,
           unsigned length)
{
    EditorDoc doc;
    unsigned long before;
    int errors_before;

    init_doc(&doc);
    load_bytes = size + 1ul;
    full_allocations = 0;
    load_pointer = NULL;
    before = live_bytes;
    peak_bytes = before;
    errors_before = errors;
    assert(editor_load_into(&doc, path));
    assert(errors == errors_before && full_allocations == 1);
    assert(doc.text.buf == load_pointer && doc.text.len == length);
    assert(doc.text.cap == size && doc.text.buf[length] == '\0');
    assert(memcmp(doc.text.buf, expected, length) == 0);
    assert(peak_bytes <= before + size + 1ul);
    assert(!doc.text.dirty && !doc.untitled && doc.text.wrap);
    assert(doc.text.caret == 0 && doc.text.sel_a == 0 && doc.text.sel_b == 0);
    assert(doc.scroll_x == 0 && doc.scroll_y == 0);
    assert(strcmp(doc.path, path) == 0);
    clear_doc(&doc);
    load_bytes = 0;
}

static void
test_failures(void)
{
    EditorDoc doc, before;
    int old_errors;

    init_doc(&doc);
    memcpy(&before, &doc, sizeof(doc));
    old_errors = errors;
    assert(!editor_load_into(&doc, "C:/BINARY.TXT"));
    assert(errors == old_errors + 1 && strstr(last_error, "not look like text") != NULL);
    assert(memcmp(&doc, &before, sizeof(doc)) == 0);
    assert(!editor_load_into(&doc, "C:/LOAD.ZIP/BINARY.TXT"));
    assert(memcmp(&doc, &before, sizeof(doc)) == 0);
    load_bytes = LARGE_BYTES + 1ul;
    fail_allocation = 1;
    assert(!editor_load_into(&doc, "C:/LARGE.TXT"));
    assert(!editor_load_into(&doc, "C:/LOAD.ZIP/LARGE.TXT"));
    assert(strstr(last_error, "not enough memory") != NULL);
    assert(memcmp(&doc, &before, sizeof(doc)) == 0);
    fail_allocation = 0;
    read_fault = 1;
    assert(!editor_load_into(&doc, "C:/LARGE.TXT"));
    assert(strstr(last_error, "could not be read") != NULL);
    assert(memcmp(&doc, &before, sizeof(doc)) == 0);
    read_fault = 0;
    assert(!editor_load_into(&doc, "C:/TOOBIG.TXT"));
    assert(!editor_load_into(&doc, "C:/LOAD.ZIP/TOOBIG.TXT"));
    assert(strstr(last_error, "too large") != NULL);
    assert(memcmp(&doc, &before, sizeof(doc)) == 0);
    assert(!editor_load_into(&doc, "C:/MISSING.TXT"));
    assert(memcmp(&doc, &before, sizeof(doc)) == 0);
    load_bytes = 4;
    grow_zip_on_allocate = 1;
    assert(!editor_load_into(&doc, "C:/GROW.ZIP/TEXT.TXT"));
    assert(!grow_zip_on_allocate && strstr(last_error, "too large") != NULL);
    assert(memcmp(&doc, &before, sizeof(doc)) == 0);
    fs_zip_set_password("C:/SECRET.ZIP", "wrong");
    assert(!editor_load_into(&doc, "C:/SECRET.ZIP/MIXED.TXT"));
    assert(memcmp(&doc, &before, sizeof(doc)) == 0);
    clear_doc(&doc);
    load_bytes = 0;
}

static void
test_capacity_and_revert(void)
{
    EditorDoc doc;

    init_doc(&doc);
    assert(editor_load_into(&doc, "C:/EXACT.TXT"));
    assert(doc.text.len == 3 && doc.text.cap == 3);
    doc.text.caret = doc.text.sel_a = doc.text.sel_b = 3;
    assert(editor_buffer_insert(&doc.text, "!", 1));
    assert(strcmp(doc.text.buf, "abc!") == 0);
    assert(editor_load_into(&doc, doc.path));
    assert(strcmp(doc.text.buf, "abc") == 0 && !doc.text.dirty);
    assert(editor_write_path(&doc, "C:/SAVED.TXT"));
    clear_doc(&doc);
}

static void
check_log(void)
{
    char host[PLAT_PATH_N], line[1024];
    FILE *fp;
    int success, failure, entry;

    success = failure = entry = 0;
    assert(plat_host_path("C:/EDITOR.LOG", host, (int)sizeof(host)) == 0);
    fp = fopen(host, "r");
    assert(fp != NULL);
    while (fgets(line, sizeof(line), fp) != NULL) {
        if (strstr(line, "editor load C:/LARGE.TXT: 131072 bytes, error 0") != NULL
            && strstr(line, " ms)") != NULL) {
            success = 1;
        }
        if (strstr(line, "editor load C:/LARGE.TXT: 0 bytes, error ") != NULL
            && strstr(line, " ms)") != NULL) {
            failure = 1;
        }
        if (strstr(line, "zip read into ") != NULL) {
            entry = 1;
        }
        assert(strstr(line, "secret") == NULL);
        assert(strstr(line, "xxxxxxxxxxxxxxxx") == NULL);
    }
    fclose(fp);
    assert(success && failure && entry);
}

int
main(void)
{
    static const char mixed[] = "A\r\nB\rC\n\r\r\nZ\r";
    static const char normalized[] = "A\nB\nC\n\n\nZ\n";
    static const char binary[] = { 'a', '\0', 'b' };
    char root[] = "/tmp/finder-editor-io-XXXXXX";
    char *large;

    assert(mkdtemp(root) != NULL);
    assert(plat_init_ex(root) == 0);
    assert(fs_refresh_volumes() > 0);
    plat_log_open("EDITOR.LOG");
    large = (char *)malloc(ED_MAX_BYTES + 1ul);
    assert(large != NULL);
    memset(large, 'x', ED_MAX_BYTES + 1ul);
    write_local("C:/LARGE.TXT", large, LARGE_BYTES);
    write_local("C:/TOOBIG.TXT", large, ED_MAX_BYTES + 1ul);
    write_local("C:/MIXED.TXT", mixed, sizeof(mixed) - 1);
    write_local("C:/EXACT.TXT", "abc", 3);
    write_local("C:/EMPTY.TXT", "", 0);
    write_local("C:/BINARY.TXT", binary, sizeof(binary));
    add_zip("C:/LOAD.ZIP", "LARGE.TXT", large, LARGE_BYTES, NULL);
    add_zip("C:/LOAD.ZIP", "TOOBIG.TXT", large, ED_MAX_BYTES + 1ul, NULL);
    add_zip("C:/LOAD.ZIP", "MIXED.TXT", mixed, sizeof(mixed) - 1, NULL);
    add_zip("C:/LOAD.ZIP", "EMPTY.TXT", "", 0, NULL);
    add_zip("C:/LOAD.ZIP", "BINARY.TXT", binary, sizeof(binary), NULL);
    add_zip("C:/GROW.ZIP", "TEXT.TXT", "abc", 3, NULL);
    add_zip("C:/SECRET.ZIP", "MIXED.TXT", mixed, sizeof(mixed) - 1, "secret");
    check_load("C:/LARGE.TXT", LARGE_BYTES, large, (unsigned)LARGE_BYTES);
    check_load("C:/LOAD.ZIP/LARGE.TXT", LARGE_BYTES, large, (unsigned)LARGE_BYTES);
    check_load("C:/MIXED.TXT", sizeof(mixed) - 1, normalized, sizeof(normalized) - 1);
    check_load("C:/LOAD.ZIP/MIXED.TXT", sizeof(mixed) - 1, normalized, sizeof(normalized) - 1);
    check_load("C:/SECRET.ZIP/MIXED.TXT", sizeof(mixed) - 1, normalized, sizeof(normalized) - 1);
    check_load("C:/EMPTY.TXT", 0, "", 0);
    check_load("C:/LOAD.ZIP/EMPTY.TXT", 0, "", 0);
    short_read = 1;
    check_load("C:/LARGE.TXT", LARGE_BYTES, large, (unsigned)(LARGE_BYTES / 2));
    short_read = 0;
    test_failures();
    test_capacity_and_revert();
    free(large);
    plat_log_close();
    check_log();
    plat_shutdown();
    puts("Editor file I/O: single-buffer ownership, normalization, ZIP, limits, failure preservation, and capacity passed");
    return 0;
}
