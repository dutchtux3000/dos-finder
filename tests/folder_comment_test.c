#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "fs/fs.h"
#include "platform/plat.h"
#include "shell/folder_comments.h"
#include "ui/ui_metrics.h"

static void
expect(int condition, const char *message)
{
    if (!condition) {
        fprintf(stderr, "FAIL: %s\n", message);
        exit(1);
    }
}

static void
test_first_line(void)
{
    char dst[80];
    char src[80];
    int i;

    folder_comment_first_line(NULL, 4, "abc");
    folder_comment_first_line(dst, 0, "abc");
    folder_comment_first_line(dst, 4, NULL);
    expect(dst[0] == '\0', "a null comment is blank");
    folder_comment_first_line(dst, (int)sizeof(dst), "one\ntwo");
    expect(strcmp(dst, "one") == 0, "a newline keeps the first line");
    folder_comment_first_line(dst, (int)sizeof(dst), "one\r\ntwo");
    expect(strcmp(dst, "one") == 0, "a carriage return keeps the first line");
    folder_comment_first_line(dst, 4, "abcdef");
    expect(strcmp(dst, "abc") == 0, "the destination limit is kept");
    for (i = 0; i < 70; i++) {
        src[i] = 'B';
    }
    src[70] = '\0';
    folder_comment_first_line(dst, (int)sizeof(dst), src);
    expect((int)strlen(dst) == FOLDER_COMMENT_CHARS, "a long line stops at 64");
    expect(dst[0] == 'B' && strchr(dst, '.') == NULL, "a clipped line has no ellipsis");
    expect(folder_comments_sync(NULL, 1) == EINVAL, "a null view is rejected");
}

static void
test_width(void)
{
    int need;

    need = FOLDER_LIST_NAME_MIN + UI_LIST_COL_SIZE + UI_LIST_COL_KIND + UI_LIST_COL_DATE
           + UI_LIST_COL_COMMENT;
    expect(UI_LIST_COMMENT_CHARS == 64, "a stored line is 64 characters");
    expect(FOLDER_COMMENT_CHARS == 64, "stored comments match the text limit");
    expect(UI_LIST_COL_COMMENT == 200, "the comment column is 200 px");
    expect(need == 522, "200 px needs 522 px beside the other columns");
    expect(!folder_list_shows_comment(need - 1, 1, 1),
           "a narrow window hides comments");
    expect(folder_list_shows_comment(need, 1, 1), "a wide window shows comments");
    expect(!folder_list_shows_comment(need + 40, 0, 1), "the setting hides comments");
    expect(!folder_list_shows_comment(need + 40, 1, 0),
           "a missing file hides comments");
}

static void
write_bytes(const char *logical, const void *data, size_t n)
{
    char host[PLAT_PATH_N];
    FILE *fp;

    assert(plat_host_path(logical, host, (int)sizeof(host)) == 0);
    fp = fopen(host, "wb");
    assert(fp != NULL);
    if (n > 0) {
        assert(fwrite(data, 1, n, fp) == n);
    }
    assert(fclose(fp) == 0);
}

static void
write_text(const char *logical, const char *text)
{
    write_bytes(logical, text, text != NULL ? strlen(text) : 0);
}

static const char *
text_of(const FolderView *v, const char *name)
{
    const FolderRecord *rec;
    int i;

    for (i = 0; i < v->data->listing.n; i++) {
        rec = &v->data->listing.ents[i];
        if (rec->label != NULL && plat_pathcasecmp(rec->label, name) == 0) {
            return folder_comments_text(v, rec);
        }
    }
    return NULL;
}

static void
expect_text(const FolderView *v, const char *name, const char *want,
            const char *message)
{
    const char *got;

    got = text_of(v, name);
    expect(got != NULL && strcmp(got, want) == 0, message);
}

static int
log_has(const char *logical, const char *needle)
{
    char host[PLAT_PATH_N];
    char line[512];
    FILE *fp;
    int saw;

    if (plat_host_path(logical, host, (int)sizeof(host)) != 0) {
        return 0;
    }
    fp = fopen(host, "rb");
    if (fp == NULL) {
        return 0;
    }
    saw = 0;
    while (fgets(line, (int)sizeof(line), fp) != NULL) {
        if (strstr(line, needle) != NULL) {
            saw = 1;
            break;
        }
    }
    fclose(fp);
    return saw;
}

static void
write_notes(void)
{
    static const char head[] = "NOTE.TXT \r\n"
                               "NOTE.TXT later line\r\n"
                               "case.txt lower wins\r\n"
                               "CASE.TXT should lose\r\n"
                               "\"My Notes.txt\" hello there\r\n"
                               "TAB.TXT\thello tab\r\n"
                               "PLAIN.TXT First\\nSecond\r\n"
                               "CR.TXT one\r\n"
                               "SECRET.TXT secretphrase\r\n"
                               "OTHER.TXT\r\n";
    static const char trip[] = "\"Trip notes.txt\" First\\nSecond";
    char host[PLAT_PATH_N];
    char marker[4];
    FILE *fp;
    int i;

    write_bytes("C:/NOTES/DESCRIPT.ION", head, sizeof(head) - 1);
    assert(plat_host_path("C:/NOTES/DESCRIPT.ION", host, (int)sizeof(host)) == 0);
    fp = fopen(host, "ab");
    assert(fp != NULL);
    assert(fwrite(trip, 1, sizeof(trip) - 1, fp) == sizeof(trip) - 1);
    marker[0] = 4;
    marker[1] = (char)194;
    marker[2] = '\r';
    marker[3] = '\n';
    assert(fwrite(marker, 1, sizeof(marker), fp) == sizeof(marker));
    assert(fputs("LONG.TXT ", fp) >= 0);
    for (i = 0; i < 70; i++) {
        assert(fputc('A', fp) == 'A');
    }
    assert(fputs("\r\n", fp) >= 0);
    assert(fclose(fp) == 0);
}

static void
test_files(const char *root)
{
    static const char *names[] = {"NOTE.TXT",       "CASE.TXT",  "My Notes.txt",
                                  "TAB.TXT",        "PLAIN.TXT", "CR.TXT",
                                  "SECRET.TXT",     "OTHER.TXT", "LONG.TXT",
                                  "Trip notes.txt", "ALONE.TXT"};
    FolderView *notes, *empty, *blank, *lower, *bad, *pack, *zempty;
    char host[PLAT_PATH_N];
    char want[FOLDER_COMMENT_N];
    char note[] = "C:/ZIPF/NOTE.TXT";
    char blankf[] = "C:/ZIPF/EMPTY.TXT";
    char *srcs[1];
    const char *zip_row = "NOTE.TXT packed note\r\n";
    int i;

    assert(fs_mkdir("C:/", "NOTES") == 0);
    assert(fs_mkdir("C:/", "EMPTY") == 0);
    assert(fs_mkdir("C:/", "BLANK") == 0);
    assert(fs_mkdir("C:/", "LOWER") == 0);
    assert(fs_mkdir("C:/", "BAD") == 0);
    assert(fs_mkdir("C:/", "ZIPF") == 0);
    for (i = 0; i < (int)(sizeof(names) / sizeof(names[0])); i++) {
        assert(fs_join(host, (int)sizeof(host), "C:/NOTES", names[i]) == 0);
        write_text(host, "x");
    }
    write_notes();
    assert(plat_host_path("C:/NOTES/SECRET.TXT", host, (int)sizeof(host)) == 0);
    assert(plat_set_attrs(host, PLAT_ATTR_HIDDEN) == 0);
    write_text("C:/EMPTY/ALONE.TXT", "x");
    write_text("C:/BLANK/ALONE.TXT", "x");
    write_text("C:/BLANK/DESCRIPT.ION", "");
    write_text("C:/LOWER/NOTE.TXT", "x");
    write_text("C:/LOWER/descript.ion", "note.txt from lower\r\n");
    write_text("C:/BAD/GOOD.TXT", "x");
    write_text("C:/BAD/DESCRIPT.ION", "GOOD.TXT kept\r\n\"bad\r\n");
    write_text("C:/ZIPF/NOTE.TXT", "x");
    write_text("C:/ZIPF/EMPTY.TXT", "x");
    srcs[0] = note;
    assert(fs_zip_compress_at(srcs, 1, "C:/ZIPF/PACK.ZIP", 1, NULL) == 0);
    assert(fs_zip_write("C:/ZIPF/PACK.ZIP/DESCRIPT.ION", zip_row,
                        (unsigned long)strlen(zip_row))
           == 0);
    srcs[0] = blankf;
    assert(fs_zip_compress_at(srcs, 1, "C:/ZIPF/EMPTY.ZIP", 1, NULL) == 0);
    assert(fs_zip_write("C:/ZIPF/EMPTY.ZIP/DESCRIPT.ION", "", 0) == 0);

    notes = folder_state_acquire("C:/NOTES");
    empty = folder_state_acquire("C:/EMPTY");
    blank = folder_state_acquire("C:/BLANK");
    lower = folder_state_acquire("C:/LOWER");
    bad = folder_state_acquire("C:/BAD");
    pack = folder_state_acquire("C:/ZIPF/PACK.ZIP");
    zempty = folder_state_acquire("C:/ZIPF/EMPTY.ZIP");
    expect(notes && empty && blank && lower && bad && pack && zempty, "open folders");

    plat_log_open("CMT-MISS.LOG");
    expect(folder_comments_sync(empty, 1) == 0, "missing sidecar sync");
    plat_log_close();
    expect(empty->comment_file == 0 && empty->comments == NULL, "missing sidecar");
    expect(!log_has("C:/CMT-MISS.LOG", "read comments"),
           "a missing sidecar is not logged");

    expect(folder_comments_sync(blank, 1) == 0, "empty sidecar sync");
    expect(blank->comment_file == 1, "an empty sidecar is present");
    expect_text(blank, "ALONE.TXT", "", "an empty sidecar has blank cells");

    plat_log_open("CMT.LOG");
    expect(folder_comments_sync(notes, 1) == 0, "notes sync");
    plat_log_close();
    expect(notes->comment_file == 1, "notes have a sidecar");
    expect_text(notes, "NOTE.TXT", "", "a blank first line wins");
    expect_text(notes, "CASE.TXT", "lower wins", "matching ignores case");
    expect_text(notes, "My Notes.txt", "hello there",
                "a quoted name keeps its comment");
    expect_text(notes, "TAB.TXT", "hello tab", "a tab separates the comment");
    expect_text(notes, "PLAIN.TXT", "First\\nSecond",
                "an unmarked escape stays one line");
    expect_text(notes, "CR.TXT", "one", "a record ends at the carriage return");
    expect_text(notes, "SECRET.TXT", "secretphrase", "a hidden file keeps its comment");
    expect_text(notes, "OTHER.TXT", "", "a name without a comment is blank");
    expect_text(notes, "ALONE.TXT", "", "a file missing from the sidecar is blank");
    expect_text(notes, "Trip notes.txt", "First",
                "a multiline comment shows the first line");
    memset(want, 'A', FOLDER_COMMENT_CHARS);
    want[FOLDER_COMMENT_CHARS] = '\0';
    expect_text(notes, "LONG.TXT", want, "a file comment clips at 64 characters");
    expect(log_has("C:/CMT.LOG", "read comments")
               && log_has("C:/CMT.LOG", "DESCRIPT.ION")
               && log_has("C:/CMT.LOG", "9 rows, error 0")
               && !log_has("C:/CMT.LOG", "secretphrase")
               && !log_has("C:/CMT.LOG", "later line"),
           "the log names the sidecar and not the comment");

    folder_state_choose_column(notes, 0);
    expect_text(notes, "TAB.TXT", "hello tab", "sorting keeps the comment on its file");

    assert(plat_host_path("C:/NOTES/DESCRIPT.ION", host, (int)sizeof(host)) == 0);
    assert(plat_set_attrs(host, PLAT_ATTR_HIDDEN) == 0);
    assert(folder_state_reload(notes) == 0);
    expect(notes->comment_file == 0 && notes->comments == NULL,
           "reload drops comments");
    expect(folder_comments_sync(notes, 1) == 0, "reload sync");
    expect(notes->comment_file == 1, "a hidden sidecar still counts");
    expect_text(notes, "Trip notes.txt", "First", "a hidden sidecar still loads");

    plat_log_open("CMT-OFF.LOG");
    expect(folder_comments_sync(notes, 0) == 0, "disable sync");
    plat_log_close();
    expect(notes->comment_file == 0 && notes->comments == NULL,
           "turning comments off clears");
    expect(!log_has("C:/CMT-OFF.LOG", "read comments"),
           "turning comments off does not read");

    expect(folder_comments_sync(lower, 1) == 0, "lower sync");
    expect(lower->comment_file == 1, "a lowercase sidecar counts");
    expect_text(lower, "NOTE.TXT", "from lower",
                "the listing spelling is not required");

    plat_log_open("CMT-BAD.LOG");
    expect(folder_comments_sync(bad, 1) == 0, "bad sync");
    plat_log_close();
    expect(bad->comment_file == 1, "a malformed file is still present");
    expect_text(bad, "GOOD.TXT", "kept", "rows before a malformed row are kept");
    expect(log_has("C:/CMT-BAD.LOG", "read comments")
               && !log_has("C:/CMT-BAD.LOG", "error 0"),
           "a malformed sidecar is logged");

    expect(folder_comments_sync(pack, 1) == 0, "zip sync");
    expect(pack->comment_file == 1, "a zip sidecar counts");
    expect_text(pack, "NOTE.TXT", "packed note", "a zip comment is read");
    expect(folder_comments_sync(zempty, 1) == 0, "empty zip sync");
    expect(zempty->comment_file == 1, "an empty zip sidecar counts");
    expect_text(zempty, "EMPTY.TXT", "", "an empty zip sidecar has blank cells");

    folder_state_release(notes);
    folder_state_release(empty);
    folder_state_release(blank);
    folder_state_release(lower);
    folder_state_release(bad);
    folder_state_release(pack);
    folder_state_release(zempty);
    (void)root;
}

static void
remove_logical(const char *logical)
{
    char host[PLAT_PATH_N];

    if (plat_host_path(logical, host, (int)sizeof(host)) == 0) {
        unlink(host);
    }
}

static void
remove_dir(const char *logical)
{
    char host[PLAT_PATH_N];

    assert(plat_host_path(logical, host, (int)sizeof(host)) == 0);
    assert(rmdir(host) == 0);
}

static void
cleanup(const char *root)
{
    static const char *notes[] = {"NOTE.TXT",       "CASE.TXT",  "My Notes.txt",
                                  "TAB.TXT",        "PLAIN.TXT", "CR.TXT",
                                  "SECRET.TXT",     "OTHER.TXT", "LONG.TXT",
                                  "Trip notes.txt", "ALONE.TXT", "DESCRIPT.ION"};
    char host[PLAT_PATH_N];
    char path[FS_PATH_N];
    int i;

    for (i = 0; i < (int)(sizeof(notes) / sizeof(notes[0])); i++) {
        assert(fs_join(path, (int)sizeof(path), "C:/NOTES", notes[i]) == 0);
        remove_logical(path);
    }
    remove_logical("C:/EMPTY/ALONE.TXT");
    remove_logical("C:/BLANK/ALONE.TXT");
    remove_logical("C:/BLANK/DESCRIPT.ION");
    remove_logical("C:/LOWER/NOTE.TXT");
    remove_logical("C:/LOWER/descript.ion");
    remove_logical("C:/BAD/GOOD.TXT");
    remove_logical("C:/BAD/DESCRIPT.ION");
    remove_logical("C:/ZIPF/NOTE.TXT");
    remove_logical("C:/ZIPF/EMPTY.TXT");
    remove_logical("C:/ZIPF/PACK.ZIP");
    remove_logical("C:/ZIPF/EMPTY.ZIP");
    remove_logical("C:/CMT-MISS.LOG");
    remove_logical("C:/CMT.LOG");
    remove_logical("C:/CMT-OFF.LOG");
    remove_logical("C:/CMT-BAD.LOG");
    remove_dir("C:/NOTES");
    remove_dir("C:/EMPTY");
    remove_dir("C:/BLANK");
    remove_dir("C:/LOWER");
    remove_dir("C:/BAD");
    remove_dir("C:/ZIPF");
    remove_dir("C:/SYSTOOLS");
    snprintf(host, sizeof(host), "%s/C", root);
    assert(rmdir(host) == 0);
    snprintf(host, sizeof(host), "%s/C.VOL", root);
    assert(unlink(host) == 0);
    assert(rmdir(root) == 0);
}

int
main(void)
{
    char root[] = "/tmp/finder-folder-cmt-XXXXXX";

    test_first_line();
    test_width();
    assert(mkdtemp(root) != NULL);
    assert(plat_init_ex(root) == 0);
    assert(fs_refresh_volumes() > 0);
    test_files(root);
    cleanup(root);
    plat_shutdown();
    puts("ok");
    return 0;
}
