#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "apps/editor/editor.h"
#include "fileui/fileui.h"
#include "fs/fs.h"
#include "host/document.h"
#include "platform/plat.h"
#include "shell/prefs.h"
#include "zip/zipio.h"

#ifdef __DJGPP__
static FILE *g_out;
#endif
static int g_failures;
static int confirm_calls, confirm_result, pick_calls, errors;
static char pick_path[FS_PATH_N];
static char last_error[160];

static int
check(int cond, const char *what)
{
    if (cond) {
        return 1;
    }
    g_failures++;
#ifdef __DJGPP__
    fprintf(g_out, "FAIL %s\n", what);
    fflush(g_out);
#else
    fprintf(stderr, "FAIL %s\n", what);
#endif
    return 0;
}

static void
step(const char *name)
{
#ifdef __DJGPP__
    fprintf(g_out, "step %s\n", name);
    fflush(g_out);
#else
    (void)name;
#endif
}

void
ui_error(const char *message)
{
    errors++;
    snprintf(last_error, sizeof(last_error), "%s", message != NULL ? message : "");
}

int
ui_confirm(const char *msg, const char *cancel, const char *ok)
{
    (void)msg;
    (void)cancel;
    (void)ok;
    confirm_calls++;
    return confirm_result;
}

int
fileui_pick_save(char *out, int n, const char *defname)
{
    (void)defname;
    pick_calls++;
    if (pick_path[0] == '\0' || out == NULL || n < 2) {
        return 0;
    }
    snprintf(out, (size_t)n, "%s", pick_path);
    return 1;
}

void
ui_cursor_begin_io(unsigned long size)
{
    (void)size;
}

void
ui_cursor_end_io(void)
{
}

void
prefs_get(FinderPrefs *prefs)
{
    memset(prefs, 0, sizeof(*prefs));
}

static void
reset_ui(void)
{
    confirm_calls = 0;
    confirm_result = 0;
    pick_calls = 0;
    pick_path[0] = '\0';
    errors = 0;
    last_error[0] = '\0';
    finder_save_set_fault(FINDER_SAVE_FAULT_NONE);
}

static void
write_local(const char *name, const char *bytes, unsigned long length)
{
    char host[PLAT_PATH_N];
    FILE *fp;

    check(plat_host_path(name, host, (int)sizeof(host)) == 0, name);
    fp = fopen(host, "wb");
    check(fp != NULL, name);
    if (fp == NULL) {
        return;
    }
    check(fwrite(bytes, 1, (size_t)length, fp) == length, name);
    check(fclose(fp) == 0, name);
}

static void
add_zip(const char *archive, const char *entry, const char *bytes, unsigned long length)
{
    char host[PLAT_PATH_N];

    check(plat_host_path(archive, host, (int)sizeof(host)) == 0, archive);
    if (access(host, F_OK) != 0) {
        check(zipio_create(host, NULL) == ZIPIO_OK, archive);
    }
    check(zipio_write(host, NULL, entry, bytes, length) == ZIPIO_OK, entry);
}

static int
read_file(const char *logical, char **out, long *n)
{
    char host[PLAT_PATH_N];
    FILE *fp;
    long sz;
    char *buf;

    *out = NULL;
    *n = 0;
    if (plat_host_path(logical, host, (int)sizeof(host)) != 0) {
        return -1;
    }
    fp = fopen(host, "rb");
    if (fp == NULL) {
        return -1;
    }
    if (fseek(fp, 0, SEEK_END) != 0) {
        fclose(fp);
        return -1;
    }
    sz = ftell(fp);
    if (sz < 0 || fseek(fp, 0, SEEK_SET) != 0) {
        fclose(fp);
        return -1;
    }
    buf = (char *)malloc((size_t)sz + 1u);
    if (buf == NULL) {
        fclose(fp);
        return -1;
    }
    if (sz > 0 && fread(buf, 1, (size_t)sz, fp) != (size_t)sz) {
        free(buf);
        fclose(fp);
        return -1;
    }
    fclose(fp);
    buf[sz] = '\0';
    *out = buf;
    *n = sz;
    return 0;
}

static int
expect_file(const char *logical, const char *bytes, long n)
{
    char *got;
    long gn;
    int ok;

    if (!check(read_file(logical, &got, &gn) == 0, logical)) {
        return 0;
    }
    ok = gn == n && (n == 0 || memcmp(got, bytes, (size_t)n) == 0);
    check(ok, logical);
    free(got);
    return ok;
}

static int
expect_missing(const char *logical)
{
    char host[PLAT_PATH_N];

    if (!check(plat_host_path(logical, host, (int)sizeof(host)) == 0, logical)) {
        return 0;
    }
    return check(access(host, F_OK) != 0, logical);
}

/* DOS readdir lowercases an 8.3 name. ~R00001.REC comes back as ~r00001.rec. */
static int
name_has_prefix(const char *name, const char *prefix)
{
    int i;
    unsigned char a, b;

    for (i = 0; prefix[i] != '\0'; i++) {
        a = (unsigned char)name[i];
        b = (unsigned char)prefix[i];
        if (a >= 'a' && a <= 'z') {
            a = (unsigned char)(a - ('a' - 'A'));
        }
        if (b >= 'a' && b <= 'z') {
            b = (unsigned char)(b - ('a' - 'A'));
        }
        if (a == 0 || a != b) {
            return 0;
        }
    }
    return 1;
}

static int
count_prefix(const char *logical_dir, const char *prefix)
{
    char host[PLAT_PATH_N];
    DIR *dir;
    struct dirent *ent;
    int n;

    n = 0;
    if (plat_host_path(logical_dir, host, (int)sizeof(host)) != 0) {
        return 0;
    }
    dir = opendir(host);
    if (dir == NULL) {
        return 0;
    }
    while ((ent = readdir(dir)) != NULL) {
        if (name_has_prefix(ent->d_name, prefix)) {
            n++;
        }
    }
    closedir(dir);
    return n;
}

static void
expect_temps(const char *dir, int recovery)
{
    char what[64];

    snprintf(what, sizeof(what), "%s temps", dir);
    check(count_prefix(dir, "~S") == 0, what);
    check(count_prefix(dir, "~Z") == 0, what);
    check(count_prefix(dir, "~R") == recovery, what);
}

static int
expect_member(const char *logical, const char *bytes, unsigned long n)
{
    void *p;
    unsigned long got;
    int ok;

    p = NULL;
    got = 0;
    if (!check(fs_zip_read(logical, &p, &got) == 0, logical)) {
        return 0;
    }
    ok = got == n && (n == 0 || memcmp(p, bytes, (size_t)n) == 0);
    check(ok, logical);
    free(p);
    return ok;
}

static void
append_byte(const char *logical, int byte)
{
    char host[PLAT_PATH_N];
    FILE *fp;

    check(plat_host_path(logical, host, (int)sizeof(host)) == 0, logical);
    fp = fopen(host, "ab");
    check(fp != NULL, logical);
    if (fp == NULL) {
        return;
    }
    check(fputc(byte, fp) != EOF, logical);
    check(fclose(fp) == 0, logical);
}

static uint32_t
save_bytes(const char *logical, const char *bytes, uint32_t n, int fault)
{
    uint32_t save;

    reset_ui();
    finder_save_set_fault(fault);
    save = finder_save_begin_to(0, logical);
    if (!check(save != 0, logical)) {
        return 0;
    }
    if (n > 0 && !check(finder_save_write(save, bytes, n) == (int)n, logical)) {
        finder_save_abort(save);
        return 0;
    }
    return finder_save_commit(save);
}

static void
recovery_path(char *out, int n)
{
    const char *text, *p;
    int len;

    text = finder_save_message();
    p = strstr(text, "saved as ");
    check(p != NULL, "recovery message");
    if (p == NULL) {
        out[0] = '\0';
        return;
    }
    p += 9;
    len = (int)strlen(p);
    check(len > 1 && p[len - 1] == '.' && len < n, "recovery path");
    if (len < 2 || len >= n) {
        out[0] = '\0';
        return;
    }
    memcpy(out, p, (size_t)(len - 1));
    out[len - 1] = '\0';
}

static void
free_doc(EditorDoc *doc)
{
    if (doc->source_doc != 0) {
        finder_document_release(doc->source_doc);
        doc->source_doc = 0;
    }
    editor_buffer_undo_clear(&doc->text);
    editor_buffer_resize(&doc->text, doc->text.buf, 0);
    editor_buffer_resize(&doc->text, doc->text.lines, 0);
    doc->text.buf = NULL;
    doc->text.lines = NULL;
}

static void
test_local(void)
{
    char host[PLAT_PATH_N];
    char recovery[FS_PATH_N];
    uint32_t doc, neu, save;
    char *image;
    long image_n;

    step("local");
    write_local("C:/NOTE.TXT", "abc", 3);
    neu = save_bytes("C:/NOTE.TXT", "NEW", 3, FINDER_SAVE_FAULT_NONE);
    check(neu != 0, "local replace");
    if (neu != 0) {
        finder_document_release(neu);
    }
    expect_file("C:/NOTE.TXT", "NEW", 3);
    expect_temps("C:/", 0);

    reset_ui();
    save = finder_save_begin_to(0, "C:/NOTE.TXT");
    check(save != 0 && finder_save_write(save, "ZZ", 2) == 2, "abort write");
    finder_save_abort(save);
    expect_file("C:/NOTE.TXT", "NEW", 3);
    expect_temps("C:/", 0);

    reset_ui();
    finder_save_set_fault(FINDER_SAVE_FAULT_WRITE);
    save = finder_save_begin_to(0, "C:/NOTE.TXT");
    check(save != 0 && finder_save_write(save, "HELLO", 5) < 0, "write fault");
    check(finder_save_commit(save) == 0, "write fault commit");
    check(last_error[0] != '\0', "write fault message");
    expect_file("C:/NOTE.TXT", "NEW", 3);
    expect_temps("C:/", 0);

    check(save_bytes("C:/NOTE.TXT", "CLOSE", 5, FINDER_SAVE_FAULT_CLOSE) == 0,
          "close fault");
    check(strstr(last_error, "disk is full") != NULL, "close message");
    expect_file("C:/NOTE.TXT", "NEW", 3);
    expect_temps("C:/", 0);

    reset_ui();
    save = finder_save_begin_to(0, "C:/NOTE.TXT");
    check(save != 0 && finder_save_write(save, "QQQ", 3) == 3, "changed write");
    append_byte("C:/NOTE.TXT", 'X');
    confirm_result = 0;
    check(finder_save_commit(save) == 0 && confirm_calls == 1 && errors == 0,
          "changed cancel");
    expect_file("C:/NOTE.TXT", "NEWX", 4);
    expect_temps("C:/", 0);

    reset_ui();
    save = finder_save_begin_to(0, "C:/NOTE.TXT");
    check(save != 0 && finder_save_write(save, "QQQ", 3) == 3, "replace write");
    append_byte("C:/NOTE.TXT", 'Y');
    confirm_result = 2;
    neu = finder_save_commit(save);
    check(neu != 0 && confirm_calls == 1, "changed replace");
    if (neu != 0) {
        finder_document_release(neu);
    }
    expect_file("C:/NOTE.TXT", "QQQ", 3);
    expect_temps("C:/", 0);

    write_local("C:/NOTE.TXT", "OLD", 3);
    check(save_bytes("C:/NOTE.TXT", "NEW", 3, FINDER_SAVE_FAULT_PUBLISH) == 0,
          "publish fault");
    check(strstr(last_error, "could not be saved") != NULL, "publish message");
    expect_file("C:/NOTE.TXT", "OLD", 3);
    expect_temps("C:/", 0);

    check(read_file("C:/NOTE.TXT", &image, &image_n) == 0, "snapshot");
    check(save_bytes("C:/NOTE.TXT", "NEW", 3, FINDER_SAVE_FAULT_ROLLBACK) == 0,
          "rollback fault");
    check(strstr(last_error, "saved as ") != NULL, "rollback message");
    expect_missing("C:/NOTE.TXT");
    expect_temps("C:/", 1);
    recovery_path(recovery, (int)sizeof(recovery));
    expect_file(recovery, image, image_n);
    free(image);
    check(plat_host_path(recovery, host, (int)sizeof(host)) == 0, recovery);
    unlink(host);
    expect_temps("C:/", 0);

    write_local("C:/LOCK.TXT", "abc", 3);
    check(plat_host_path("C:/LOCK.TXT", host, (int)sizeof(host)) == 0, "lock path");
    check(plat_set_readonly(host, 1) == 0, "lock");
    reset_ui();
    check(finder_save_begin_to(0, "C:/LOCK.TXT") == 0, "locked begin");
    check(strstr(last_error, "locked") != NULL, "locked message");
    doc = finder_document_open("C:/LOCK.TXT");
    reset_ui();
    check(doc != 0 && finder_save_begin(doc, DF_APP_DOC_SAVE) == 0, "locked save");
    check(pick_calls == 0 && strstr(last_error, "locked") != NULL, "locked picker");
    if (doc != 0) {
        finder_document_release(doc);
    }
    expect_file("C:/LOCK.TXT", "abc", 3);
    plat_set_readonly(host, 0);

    reset_ui();
    check(finder_save_begin(0, DF_APP_DOC_SAVE_AS) == 0, "cancel picker");
    check(pick_calls == 1 && errors == 0, "cancel is quiet");

    doc = finder_document_open_remote("@1:/pub/NOTE.TXT", "@1:/pub", "/pub/NOTE.TXT",
                                      "NOTE.TXT", 3, 0);
    reset_ui();
    check(doc != 0 && finder_save_begin(doc, DF_APP_DOC_SAVE) == 0, "remote cancel");
    check(pick_calls == 1 && errors == 0, "remote picker");
    reset_ui();
    snprintf(pick_path, sizeof(pick_path), "C:/COPY.TXT");
    save = finder_save_begin(doc, DF_APP_DOC_SAVE);
    check(save != 0 && finder_save_write(save, "copy", 4) == 4, "remote copy");
    neu = finder_save_commit(save);
    check(neu != 0, "remote commit");
    if (neu != 0) {
        finder_document_release(neu);
    }
    expect_file("C:/COPY.TXT", "copy", 4);
    if (doc != 0) {
        finder_document_release(doc);
    }
    expect_temps("C:/", 0);
}

static void
test_editor(void)
{
    EditorDoc doc;
    uint32_t source;
    int undo_saved;
    char host[PLAT_PATH_N];
    char recovery[FS_PATH_N];
    char *image;
    long image_n;

    step("editor");
    write_local("C:/EDIT.TXT", "abc", 3);
    memset(&doc, 0, sizeof(doc));
    doc.text.max_cap = ED_MAX_BYTES;
    check(editor_load_into(&doc, "C:/EDIT.TXT"), "load edit");
    source = doc.source_doc;
    undo_saved = doc.text.undo_saved;
    doc.text.caret = doc.text.sel_a = doc.text.sel_b = doc.text.len;
    check(source != 0 && editor_buffer_insert(&doc.text, "!", 1) && doc.text.dirty,
          "dirty edit");

    reset_ui();
    finder_save_set_fault(FINDER_SAVE_FAULT_WRITE);
    check(!editor_write_path(&doc, doc.path), "editor write fault");
    check(doc.source_doc == source && doc.text.dirty
              && doc.text.undo_saved == undo_saved,
          "editor write identity");
    check(strcmp(doc.text.buf, "abc!") == 0, "editor write text");
    expect_file("C:/EDIT.TXT", "abc", 3);
    expect_temps("C:/", 0);

    reset_ui();
    finder_save_set_fault(FINDER_SAVE_FAULT_CLOSE);
    check(!editor_write_path(&doc, doc.path), "editor close fault");
    check(doc.source_doc == source && doc.text.dirty, "editor close identity");
    expect_file("C:/EDIT.TXT", "abc", 3);
    expect_temps("C:/", 0);

    reset_ui();
    finder_save_set_fault(FINDER_SAVE_FAULT_PUBLISH);
    check(!editor_write_path(&doc, doc.path), "editor publish fault");
    check(doc.source_doc == source && doc.text.dirty, "editor publish identity");
    expect_file("C:/EDIT.TXT", "abc", 3);
    expect_temps("C:/", 0);

    check(read_file("C:/EDIT.TXT", &image, &image_n) == 0, "editor snapshot");
    reset_ui();
    finder_save_set_fault(FINDER_SAVE_FAULT_ROLLBACK);
    check(!editor_write_path(&doc, doc.path), "editor rollback");
    check(doc.source_doc == source && doc.text.dirty
              && strcmp(doc.text.buf, "abc!") == 0,
          "editor rollback identity");
    expect_missing("C:/EDIT.TXT");
    expect_temps("C:/", 1);
    recovery_path(recovery, (int)sizeof(recovery));
    expect_file(recovery, image, image_n);
    free(image);
    check(plat_host_path(recovery, host, (int)sizeof(host)) == 0, recovery);
    unlink(host);
    expect_temps("C:/", 0);

    write_local("C:/EDIT.TXT", "abc", 3);
    reset_ui();
    check(editor_write_path(&doc, doc.path), "editor save");
    check(!doc.text.dirty && doc.source_doc != 0
              && strcmp(doc.path, "C:/EDIT.TXT") == 0,
          "editor saved identity");
    expect_file("C:/EDIT.TXT", "abc!", 4);
    expect_temps("C:/", 0);
    free_doc(&doc);
}

static void
test_zip(void)
{
    EditorDoc doc;
    char *image;
    long image_n;
    char stage[FS_PATH_N];
    uint32_t source, neu, save;

    step("zip");
    add_zip("C:/PACK.ZIP", "NOTE.TXT", "abc", 3);
    add_zip("C:/PACK.ZIP", "OTHER.TXT", "sib", 3);
    check(read_file("C:/PACK.ZIP", &image, &image_n) == 0, "zip snapshot");

    reset_ui();
    finder_save_set_fault(FINDER_SAVE_FAULT_MEMBER);
    save = finder_save_begin_to(0, "C:/PACK.ZIP/NOTE.TXT");
    check(save != 0 && finder_save_write(save, "HELLO", 5) == 5, "member write");
    check(finder_save_commit(save) == 0 && last_error[0] != '\0', "member fault");
    expect_file("C:/PACK.ZIP", image, image_n);
    expect_member("C:/PACK.ZIP/NOTE.TXT", "abc", 3);
    expect_member("C:/PACK.ZIP/OTHER.TXT", "sib", 3);
    expect_temps("C:/", 0);

    reset_ui();
    finder_save_set_fault(FINDER_SAVE_FAULT_WRITE);
    save = finder_save_begin_to(0, "C:/PACK.ZIP/NOTE.TXT");
    check(save != 0 && finder_save_write(save, "HELLO", 5) < 0, "zip write fault");
    check(finder_save_commit(save) == 0, "zip write commit");
    expect_file("C:/PACK.ZIP", image, image_n);
    expect_temps("C:/", 0);

    stage[0] = 'x';
    check(fs_zip_stage_member("C:/PACK.ZIP/NOTE.TXT", "C:/NO-SUCH.DAT", stage,
                              (int)sizeof(stage))
              != 0,
          "missing member data");
    check(stage[0] == '\0', "missing member stage");
    expect_file("C:/PACK.ZIP", image, image_n);
    expect_temps("C:/", 0);
    free(image);

    neu = save_bytes("C:/PACK.ZIP/NOTE.TXT", "XY", 2, FINDER_SAVE_FAULT_NONE);
    check(neu != 0, "zip replace");
    if (neu != 0) {
        finder_document_release(neu);
    }
    expect_member("C:/PACK.ZIP/NOTE.TXT", "XY", 2);
    expect_member("C:/PACK.ZIP/OTHER.TXT", "sib", 3);
    expect_temps("C:/", 0);

    memset(&doc, 0, sizeof(doc));
    doc.text.max_cap = ED_MAX_BYTES;
    check(editor_load_into(&doc, "C:/PACK.ZIP/NOTE.TXT"), "load member");
    source = doc.source_doc;
    doc.text.caret = doc.text.sel_a = doc.text.sel_b = doc.text.len;
    check(editor_buffer_insert(&doc.text, "!", 1) && doc.text.dirty, "dirty member");
    check(read_file("C:/PACK.ZIP", &image, &image_n) == 0, "member snapshot");
    reset_ui();
    finder_save_set_fault(FINDER_SAVE_FAULT_MEMBER);
    check(!editor_write_path(&doc, doc.path), "editor member fault");
    check(doc.source_doc == source && doc.text.dirty, "editor member identity");
    expect_file("C:/PACK.ZIP", image, image_n);
    expect_member("C:/PACK.ZIP/OTHER.TXT", "sib", 3);
    expect_temps("C:/", 0);
    free(image);
    reset_ui();
    check(editor_write_path(&doc, doc.path), "editor member save");
    check(!doc.text.dirty && doc.source_doc != 0, "editor member saved");
    expect_member("C:/PACK.ZIP/NOTE.TXT", "XY!", 3);
    expect_member("C:/PACK.ZIP/OTHER.TXT", "sib", 3);
    expect_temps("C:/", 0);
    free_doc(&doc);

    check(fs_mkdir("C:/", "DIR") == 0, "nested dir");
    add_zip("C:/DIR/PACK.ZIP", "SUB/NOTE.TXT", "old", 3);
    add_zip("C:/DIR/PACK.ZIP", "OTHER.TXT", "sib", 3);
    neu = save_bytes("C:/DIR/PACK.ZIP/SUB/NOTE.TXT", "XY", 2, FINDER_SAVE_FAULT_NONE);
    check(neu != 0, "nested replace");
    if (neu != 0) {
        finder_document_release(neu);
    }
    expect_member("C:/DIR/PACK.ZIP/SUB/NOTE.TXT", "XY", 2);
    expect_member("C:/DIR/PACK.ZIP/OTHER.TXT", "sib", 3);
    expect_temps("C:/DIR", 0);
    expect_temps("C:/", 0);
}

static void
test_save_result_handle(const char *logical, const char *backing_file)
{
    EditorDoc doc;
    DfAppDocumentInfo info;
    uint32_t held[64], source;
    int count, undo_saved;
    char *original;
    long original_n;

    step(logical);
    memset(&doc, 0, sizeof(doc));
    doc.text.max_cap = ED_MAX_BYTES;
    if (!check(editor_load_into(&doc, logical),
               "load document for handle exhaustion")) {
        free_doc(&doc);
        return;
    }
    source = doc.source_doc;
    undo_saved = doc.text.undo_saved;
    doc.text.caret = doc.text.sel_a = doc.text.sel_b = doc.text.len;
    if (!check(editor_buffer_insert(&doc.text, "!", 1), "edit document")
        || !check(read_file(backing_file, &original, &original_n) == 0,
                  "read original bytes")) {
        free_doc(&doc);
        return;
    }

    /* Each open takes its own handle, even for the same file. Leave the
     * editor's source live while filling the rest of the table. */
    for (count = 0; count < (int)(sizeof(held) / sizeof(held[0])); count++) {
        held[count] = finder_document_open("C:/RESERVE.TXT");
        if (held[count] == 0) {
            break;
        }
    }
    if (check(count > 0 && count < (int)(sizeof(held) / sizeof(held[0])),
              "document handle table is full")) {
        reset_ui();
        check(!editor_write_path(&doc, doc.path)
                  && strstr(last_error, "not enough memory") != NULL,
              "save reports that no result handle is available");
        expect_file(backing_file, original, original_n);
        check(doc.source_doc == source && doc.text.dirty
                  && doc.text.undo_saved == undo_saved
                  && strcmp(doc.text.buf, "abc!") == 0,
              "failed save preserves source, dirty edits and saved undo position");
        expect_temps("C:/", 0);

        finder_document_release(held[--count]);
        reset_ui();
        finder_save_set_fault(FINDER_SAVE_FAULT_PUBLISH);
        check(!editor_write_path(&doc, doc.path),
              "publish fails after reserving a result handle");
        expect_file(backing_file, original, original_n);
        expect_temps("C:/", 0);

        reset_ui();
        check(editor_write_path(&doc, doc.path),
              "retry can reuse the released result handle");
        memset(&info, 0, sizeof(info));
        info.size = sizeof(info);
        check(!doc.text.dirty && finder_document_info(doc.source_doc, &info) == 0
                  && info.size_bytes == 4 && strcmp(info.location, logical) == 0,
              "retry returns the saved source with updated metadata");
        if (strcmp(logical, backing_file) == 0) {
            expect_file(logical, "abc!", 4);
        } else {
            expect_member(logical, "abc!", 4);
            expect_member("C:/RESERVE.ZIP/OTHER.TXT", "sib", 3);
        }
        expect_temps("C:/", 0);
    }
    while (count > 0) {
        finder_document_release(held[--count]);
    }
    free(original);
    free_doc(&doc);
}

static void
test_save_reservation(void)
{
    write_local("C:/RESERVE.TXT", "abc", 3);
    add_zip("C:/RESERVE.ZIP", "NOTE.TXT", "abc", 3);
    add_zip("C:/RESERVE.ZIP", "OTHER.TXT", "sib", 3);
    test_save_result_handle("C:/RESERVE.TXT", "C:/RESERVE.TXT");
    test_save_result_handle("C:/RESERVE.ZIP/NOTE.TXT", "C:/RESERVE.ZIP");
}

static void
test_long(void)
{
    EditorDoc doc;
    char *text, *got;
    long n;
    unsigned i;

    step("long");
    got = NULL;
    n = 0;
    text = (char *)malloc(301);
    check(text != NULL, "long buffer");
    if (text == NULL) {
        return;
    }
    for (i = 0; i < 300; i++) {
        text[i] = '\n';
    }
    text[300] = '\0';
    memset(&doc, 0, sizeof(doc));
    doc.text.max_cap = ED_MAX_BYTES;
    doc.text.buf = text;
    doc.text.len = 300;
    doc.text.cap = 300;
    reset_ui();
    check(editor_write_path(&doc, "C:/LONG.TXT"), "long save");
    check(read_file("C:/LONG.TXT", &got, &n) == 0, "long read");
    check(n == 600, "long size");
    if (got != NULL && n == 600) {
        check(got[0] == '\r' && got[1] == '\n' && got[598] == '\r' && got[599] == '\n',
              "long crlf");
    }
    free(got);
    expect_temps("C:/", 0);
    free_doc(&doc);
}

static void
prepare(void)
{
    check(fs_mkdir("C:/", "TEMP") == 0, "temp dir");
    check(setenv("TEMP", "C:/TEMP", 1) == 0, "temp env");
}

#ifdef __DJGPP__
int
main(int argc, char **argv)
{
    (void)argc;
    g_out = fopen("C:/SAVE.OUT", "w");
    if (g_out == NULL) {
        return 1;
    }
    plat_set_exe(argv[0]);
    if (!check(plat_init() == 0, "plat_init")) {
        fclose(g_out);
        return 1;
    }
    if (!check(fs_refresh_volumes() > 0, "volumes")) {
        fclose(g_out);
        return 1;
    }
    prepare();
    test_local();
    test_editor();
    test_zip();
    test_save_reservation();
    test_long();
    if (g_failures == 0) {
        fputs("RESULT OK\n", g_out);
    }
    fclose(g_out);
    return g_failures == 0 ? 0 : 1;
}
#else
int
main(void)
{
    char root[] = "/tmp/finder-save-XXXXXX";

    check(mkdtemp(root) != NULL, "sandbox");
    check(plat_init_ex(root) == 0, "plat_init_ex");
    check(fs_refresh_volumes() > 0, "volumes");
    prepare();
    test_local();
    test_editor();
    test_zip();
    test_save_reservation();
    test_long();
    plat_shutdown();
    if (g_failures != 0) {
        return 1;
    }
    puts("Save transaction passed");
    return 0;
}
#endif
