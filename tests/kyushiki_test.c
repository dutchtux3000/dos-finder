#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <time.h>
#include <unistd.h>
#include <curl/curl.h>

#include "apps/kyushiki/kyu_profiles.h"
#include "apps/kyushiki/prp_picture.h"
#include "apps/kyushiki/prp_swap.h"
#include "platform/plat_memory.h"
#include "apps/kyushiki/prp_download.h"
#include "apps/kyushiki/wrp_http.h"
#include "apps/kyushiki/wrp_picfmt.h"
#include "apps/kyushiki/wrp_proto.h"
#include "fs/fs.h"
#include "host/app_storage.h"
#include "apps/kyushiki/bookmarks.h"
#include "platform/curl_dxe.h"
#include "platform/plat.h"
#include "fixtures/kyushiki/pics.h"
#ifdef PRP_REFERENCE
#include "prp_reference.h"
#endif

static char g_root[512];
static int g_lfn = 1;
static FILE *g_reqlog;

static void
expect_mem(const void *got, const void *want, int n, const char *label)
{
    if (n < 0 || memcmp(got, want, (size_t)n) != 0) {
        fprintf(stderr, "FAIL %s\n", label);
        exit(1);
    }
}

int
plat_install_dir(char *logical, int n)
{
    if (logical == NULL || n < 3) {
        return -1;
    }
    memcpy(logical, "C:", 3);
    return 0;
}

int
plat_host_path(const char *logical, char *out, int n)
{
    const char *rel;
    char *slash;
    int len;

    if (logical == NULL || out == NULL || n < 2 || g_root[0] == '\0') {
        return -1;
    }
    rel = logical;
    if (rel[0] != '\0' && rel[1] == ':') {
        rel += 2;
    }
    while (*rel == '/' || *rel == '\\') {
        rel++;
    }
    if (rel[0] == '\0') {
        len = snprintf(out, (size_t)n, "%s", g_root);
    } else {
        len = snprintf(out, (size_t)n, "%s/%s", g_root, rel);
    }
    if (len < 0 || len >= n) {
        return -1;
    }
    for (slash = out; *slash != '\0'; slash++) {
        if (*slash == '\\') {
            *slash = '/';
        }
    }
    return 0;
}

static int read_only_cache;

int
plat_mkdir(const char *host)
{
    if (read_only_cache && strstr(host, "/CACHE")) return EACCES;
    if (host == NULL || mkdir(host, 0755) != 0) {
        return errno ? errno : EIO;
    }
    return 0;
}

int
plat_pathcasecmp(const char *a, const char *b)
{
    return strcasecmp(a != NULL ? a : "", b != NULL ? b : "");
}

int
plat_natcasecmp(const char *a, const char *b)
{
    return plat_pathcasecmp(a, b);
}

int
plat_name_limits(const char *logical, int *component, int *path)
{
    (void)logical;
    if (component != NULL) {
        *component = g_lfn ? 255 : 12;
    }
    if (path != NULL) {
        *path = 260;
    }
    return g_lfn;
}

int
plat_cd_busy(int letter)
{
    (void)letter;
    return 0;
}

static uint32_t clock_ms;
static int live_clock;

unsigned long
plat_msec(void)
{
    struct timespec ts;

    if (!live_clock) return clock_ms;
    assert(!clock_gettime(CLOCK_MONOTONIC, &ts));
    return (unsigned long)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

void
plat_log(const char *fmt, ...)
{
    (void)fmt;
}

void
plat_log_step(unsigned long started, const char *fmt, ...)
{
    (void)started;
    (void)fmt;
}

void
fs_trash_note_rename(const char *src, const char *name)
{
    (void)src;
    (void)name;
}

int
fs_trash_is(const char *path)
{
    (void)path;
    return 0;
}

int
fs_trash_private_name(const char *name)
{
    (void)name;
    return 0;
}

static int
test_ca(void *easy)
{
    (void)easy;
    return 0;
}

static int
test_pump(void *ctx, long dl_now, long dl_total)
{
    (void)ctx;
    (void)dl_now;
    (void)dl_total;
    return 0;
}

static void
fill_curl(CurlApi *api)
{
    memset(api, 0, sizeof(*api));
    api->global_init = curl_global_init;
    api->global_cleanup = curl_global_cleanup;
    api->easy_init = curl_easy_init;
    api->easy_cleanup = curl_easy_cleanup;
    api->easy_getinfo = curl_easy_getinfo;
    api->easy_perform = curl_easy_perform;
    api->easy_setopt = curl_easy_setopt;
    api->easy_strerror = curl_easy_strerror;
    api->slist_append = curl_slist_append;
    api->slist_free_all = curl_slist_free_all;
}

static void
test_view_settle(void)
{
    assert(wrp_plan_view(1, 0, 1, 0) == WRP_VIEW_PARK);
    assert(wrp_plan_view(1, 0, 0, 1) == WRP_VIEW_PARK);
    assert(wrp_plan_view(1, 0, 1, 1) == WRP_VIEW_PARK);
    assert(wrp_plan_view(0, 0, 1, 1) == WRP_VIEW_RECAPTURE);
    assert(wrp_plan_view(0, 0, 0, 1) == WRP_VIEW_SLICE);
    assert(wrp_plan_view(0, 1, 1, 1) == WRP_VIEW_IDLE);
    assert(wrp_plan_view(1, 1, 1, 0) == WRP_VIEW_IDLE);
    assert(wrp_plan_view(0, 0, 0, 0) == WRP_VIEW_IDLE);
    assert(wrp_view_delay(WRP_VIEW_PARK) == 100u);
    assert(wrp_view_delay(WRP_VIEW_SLICE) >= 400u);
    assert(wrp_view_delay(WRP_VIEW_RECAPTURE) > wrp_view_delay(WRP_VIEW_PARK));
    assert(kyu_pointer(1, 1) == KYU_PTR_PROGRESS);
    assert(kyu_pointer(1, 0) == KYU_PTR_PROGRESS);
    assert(kyu_pointer(0, 1) == KYU_PTR_IBEAM);
    assert(kyu_pointer(0, 0) == KYU_PTR_ARROW);
}

static void
test_download_meter(void)
{
    char detail[80];
    unsigned long done, total;

    kyu_download_meter(0, 0, detail, (int)sizeof(detail), &done, &total);
    assert(strcmp(detail, "Starting") == 0);
    assert(done == 0 && total == 1);
    kyu_download_meter(1536, 0, detail, (int)sizeof(detail), &done, &total);
    assert(strcmp(detail, "2 KB") == 0);
    assert(done == 0 && total == 1);
    kyu_download_meter(512, 2048, detail, (int)sizeof(detail), &done, &total);
    assert(strcmp(detail, "512 bytes of 2 KB") == 0);
    assert(done == 512ul && total == 2048ul);
    kyu_download_meter(1, 1, detail, (int)sizeof(detail), &done, &total);
    assert(strcmp(detail, "1 byte of 1 byte") == 0);
    kyu_download_meter(3000, 1000, detail, (int)sizeof(detail), &done, &total);
    assert(done == 1000ul && total == 1000ul);
    kyu_download_meter(-4, -8, detail, (int)sizeof(detail), &done, &total);
    assert(strcmp(detail, "Starting") == 0);
    assert(done == 0 && total == 1);
}

static void
test_status_line(void)
{
    char line[80];

    kyu_status_text(KYU_BAR_CLEAR, NULL, line, (int)sizeof(line));
    assert(line[0] == '\0');
    kyu_status_text(KYU_BAR_DOWNLOADING, NULL, line, (int)sizeof(line));
    assert(strcmp(line, "Downloading") == 0);
    kyu_status_text(KYU_BAR_DOWNLOADING, "Starting", line, (int)sizeof(line));
    assert(strcmp(line, "Downloading") == 0);
    kyu_status_text(KYU_BAR_DOWNLOADING, "", line, (int)sizeof(line));
    assert(strcmp(line, "Downloading") == 0);
    kyu_status_text(KYU_BAR_DOWNLOADING, "2 KB", line, (int)sizeof(line));
    assert(strcmp(line, "Downloading 2 KB") == 0);
    kyu_status_text(KYU_BAR_DOWNLOADING, "512 bytes of 2 KB", line, (int)sizeof(line));
    assert(strcmp(line, "Downloading 512 bytes of 2 KB") == 0);
    kyu_status_text(KYU_BAR_DONE, NULL, line, (int)sizeof(line));
    assert(strcmp(line, "Done") == 0);
    kyu_status_text(KYU_BAR_DONE, "1.2s", line, (int)sizeof(line));
    assert(strcmp(line, "Done in 1.2s") == 0);
    kyu_status_text(KYU_BAR_STOPPED, "x", line, (int)sizeof(line));
    assert(strcmp(line, "Stopped") == 0);
    kyu_status_text(KYU_BAR_CANCELLED, NULL, line, (int)sizeof(line));
    assert(strcmp(line, "Cancelled") == 0);
    kyu_status_text(KYU_BAR_FAILED, NULL, line, (int)sizeof(line));
    assert(strcmp(line, "Failed") == 0);
    kyu_status_text(KYU_BAR_DONE, NULL, line, 1);
    assert(line[0] == '\0');
}

static void
test_query(void)
{
    char query[1600], url[KYU_URL_N], click[KYU_URL_N], slice[KYU_URL_N];
    WrpPage page;

    assert(wrp_origin("", url, (int)sizeof(url)) != 0);
    assert(wrp_origin("http://", url, (int)sizeof(url)) != 0);
    assert(wrp_origin("wrp.example/app/", url, (int)sizeof(url)) == 0);
    assert(strcmp(url, "http://wrp.example/app") == 0);
    assert(wrp_origin("https://WRP.Example/", url, (int)sizeof(url)) == 0);
    assert(strcmp(url, "https://WRP.Example") == 0);
    assert(wrp_page_query(query, (int)sizeof(query), "hello world", NULL, 0, 0, "16n",
                          "abm", "1.0", 75, 0)
           == 0);
    assert(strstr(query, "sl=1") != NULL);
    assert(strstr(query, "m=ismap") != NULL);
    assert(strstr(query, "url=hello%20world") != NULL);
    assert(strstr(query, "c=16n") != NULL);
    assert(strstr(query, "&q=") == NULL);
    assert(strcmp(wrp_capture_type(WRP_TYPE_AB8), "gif") == 0);
    assert(strcmp(wrp_capture_type(WRP_TYPE_ABM), "gif") == 0);
    assert(strcmp(wrp_capture_type(WRP_TYPE_ABM3), "gif") == 0);
    assert(strcmp(wrp_capture_type(WRP_TYPE_GIF), "gif") == 0);
    assert(strcmp(wrp_capture_type(WRP_TYPE_PNG), "png") == 0);
    assert(strcmp(wrp_capture_type(WRP_TYPE_JPEG), "jpg") == 0);
    assert(wrp_capture_colors(WRP_TYPE_ABM, WRP_COLOR_216N) == WRP_COLOR_2P);
    assert(wrp_capture_colors(WRP_TYPE_ABM3, WRP_COLOR_16N) == WRP_COLOR_2P);
    assert(wrp_capture_colors(WRP_TYPE_AB8, WRP_COLOR_216N) == WRP_COLOR_216N);
    assert(wrp_capture_colors(WRP_TYPE_GIF, WRP_COLOR_2D) == WRP_COLOR_2D);
    assert(wrp_colors_enabled(WRP_TYPE_PNG) && wrp_colors_enabled(WRP_TYPE_GIF));
    assert(!wrp_colors_enabled(WRP_TYPE_JPEG));
    assert(wrp_request_url("wrp.example/app/", query, url, (int)sizeof(url)) == 0);
    assert(strncmp(url, "http://wrp.example/app/?", 23) == 0);
    assert(wrp_page_query(query, (int)sizeof(query), NULL, "Bk", 12, 8, "216n", "jpg",
                          "1.0", 80, 1)
           == 0);
    assert(strstr(query, "Fn=Bk") != NULL && strstr(query, "q=80") != NULL);
    assert(wrp_click_url("wrp.example", "/map/a", 3, 10, click, (int)sizeof(click))
           == 0);
    assert(strcmp(click, "http://wrp.example/map/a?3,10") == 0);
    assert(wrp_slice_url("wrp.example", "/img/p", 20, 100, slice, (int)sizeof(slice))
           == 0);
    assert(strcmp(slice, "http://wrp.example/img/p?y=20&h=100") == 0);
    {
        const char *html;

        html = "<html><a href=\"/map/abc?z=1\">x</a>"
               "<img ismap src=\"/img/p&amp;q\" height=\"400\">"
               "<input type=\"hidden\" name=\"kb\" value=\"text\">"
               "<input type=\"hidden\" name=\"url\" value=\"http://landed/page\">"
               "</html>";
        wrp_parse_page(html, (long)strlen(html), &page);
    }
    assert(page.ok == 1);
    assert(strcmp(page.map, "/map/abc?z=1") == 0);
    assert(strcmp(page.img, "/img/p&q") == 0);
    assert(page.total_h == 400);
    assert(page.kb == WRP_KB_TEXT);
    assert(strcmp(page.landed, "http://landed/page") == 0);
    memset(&page, 0, sizeof(page));
    {
        const char *html;

        html = "<a href=\"/map/only\"></a><img ismap src=\"/img/only\">";
        wrp_parse_page(html, (long)strlen(html), &page);
    }
    assert(page.ok == 1 && page.total_h == 0 && page.kb == WRP_KB_NONE);
    memset(&page, 0, sizeof(page));
    {
        const char *html;

        html = "<html>empty</html>";
        wrp_parse_page(html, (long)strlen(html), &page);
    }
    assert(page.ok == 0 && page.kb == WRP_KB_NONE);
    memset(&page, 0, sizeof(page));
    {
        const char *html;

        html =
            "<INPUT TYPE=\"TEXT\" NAME=\"url\" VALUE=\"https://example.com/?a=1&amp;b=2\">"
            "<INPUT TYPE=\"HIDDEN\" NAME=\"kb\" VALUE=\"none\">"
            "<A HREF=\"/map/abc\">"
            "<IMG SRC=\"/img/abc.gif\" HEIGHT=\"720\" ISMAP "
            "ALT=\"Url: https://ignored.example/, Size: slices\">"
            "</A>";
        wrp_parse_page(html, (long)strlen(html), &page);
    }
    assert(page.ok == 1);
    assert(strcmp(page.landed, "https://example.com/?a=1&b=2") == 0);
    assert(page.kb == WRP_KB_NONE);
    assert(page.total_h == 720);
    memset(&page, 0, sizeof(page));
    {
        const char *html;

        html = "<a href=\"/map/x\"><img ismap src=\"/img/x\" height=\"10\" "
               "alt=\"Url: http://from-alt.example/a,b, Size: 1 KB\"></a>";
        wrp_parse_page(html, (long)strlen(html), &page);
    }
    assert(page.ok == 1);
    assert(strcmp(page.landed, "http://from-alt.example/a,b") == 0);
    memset(&page, 0, sizeof(page));
    {
        const char *html;

        html = "<img ismap src=\"/img/x\" height=\"8\" "
               "alt=\"Url: http://from-alt.example/\">"
               "<input type=\"text\" name=\"url\" value=\"\">"
               "<a href=\"/map/x\"></a>";
        wrp_parse_page(html, (long)strlen(html), &page);
    }
    assert(strcmp(page.landed, "http://from-alt.example/") == 0);
}

static void
test_names(void)
{
    char name[FS_NAME_N];

    g_lfn = 1;
    assert(
        kyu_clean_download_name("dir\\sub/c.txt", "C:/DESKTOP", name, (int)sizeof(name))
        == 0);
    assert(strcmp(name, "c.txt") == 0);
    assert(kyu_clean_download_name(NULL, "C:/DESKTOP", name, (int)sizeof(name)) == 0);
    assert(strcmp(name, "DOWNLOAD.BIN") == 0);
    wrp_disposition_name("attachment; filename=\"a/b/Report.TXT\"", name,
                         (int)sizeof(name));
    assert(strcmp(name, "Report.TXT") == 0);
    wrp_disposition_name("attachment; filename*=UTF-8''Hello%20There.TXT", name,
                         (int)sizeof(name));
    assert(strcmp(name, "Hello There.TXT") == 0);
    wrp_disposition_name("attachment", name, (int)sizeof(name));
    assert(strcmp(name, "DOWNLOAD.BIN") == 0);
    g_lfn = 0;
    assert(kyu_clean_download_name("thisnameislong.txt", "C:/DESKTOP", name,
                                   (int)sizeof(name))
           == 0);
    assert(fs_valid_83(name));
    assert(kyu_clean_download_name("a:b*.txt", "C:/DESKTOP", name, (int)sizeof(name))
           == 0);
    assert(fs_valid_83(name));
    assert(strchr(name, ':') == NULL && strchr(name, '*') == NULL);
    g_lfn = 1;
}

static void
test_pictures(void)
{
    WrpPic pic;

    assert(wrp_decode_picture(kyu_fix_ab8, kyu_fix_ab8_N, &pic) == 0);
    assert(pic.kind == WRP_PIC_INDEX && pic.w == KYU_FIX_AB8_W
           && pic.h == KYU_FIX_AB8_H);
    assert(pic.colors == KYU_FIX_AB8_C);
    expect_mem(pic.pix, kyu_fix_ab8_pix, kyu_fix_ab8_pix_N, "ab8 pixels");
    wrp_pic_free(&pic);
    assert(wrp_decode_picture(kyu_fix_abm, kyu_fix_abm_N, &pic) == 0);
    assert(pic.kind == WRP_PIC_BITS && pic.w == KYU_FIX_ABM_W
           && pic.h == KYU_FIX_ABM_H);
    expect_mem(pic.pix, kyu_fix_abm_bits, kyu_fix_abm_bits_N, "abm bits");
    wrp_pic_free(&pic);
    assert(wrp_decode_picture(kyu_fix_abm3, kyu_fix_abm3_N, &pic) == 0);
    assert(pic.w == KYU_FIX_ABM3_W && pic.h == KYU_FIX_ABM3_H);
    expect_mem(pic.pix, kyu_fix_abm3_bits, kyu_fix_abm3_bits_N, "abm3 bits");
    wrp_pic_free(&pic);
    assert(wrp_decode_picture(kyu_fix_short, kyu_fix_short_N, &pic) == 0);
    assert(pic.w == KYU_FIX_SHORT_W && pic.h == KYU_FIX_SHORT_H);
    expect_mem(pic.pix, kyu_fix_short_bits, kyu_fix_short_bits_N, "short abm");
    wrp_pic_free(&pic);
    assert(wrp_decode_picture((const unsigned char *)"XXXX", 4, &pic) != 0);
    assert(pic.pix == NULL && pic.w == 0);
    assert(wrp_decode_picture(kyu_fix_abm, 10, &pic) != 0);
}

static int fail_commit, commits;

int __real_app_storage_commit(AppStorage *store, const char *id);
int __wrap_app_storage_commit(AppStorage *store, const char *id);

int
__wrap_app_storage_commit(AppStorage *store, const char *id)
{
    commits++;
    return fail_commit ? -1 : __real_app_storage_commit(store, id);
}

static FILE *fault_stream;
static int short_read, short_write, bad_close;
size_t __real_fread(void *, size_t, size_t, FILE *);
size_t __real_fwrite(const void *, size_t, size_t, FILE *);
int __real_fclose(FILE *);
size_t __wrap_fread(void *, size_t, size_t, FILE *);
size_t __wrap_fwrite(const void *, size_t, size_t, FILE *);
int __wrap_fclose(FILE *);

size_t
__wrap_fread(void *data, size_t size, size_t count, FILE *fp)
{
    if (fp == fault_stream && short_read && count) {
        count--;
    }
    return __real_fread(data, size, count, fp);
}

size_t
__wrap_fwrite(const void *data, size_t size, size_t count, FILE *fp)
{
    if (fp == fault_stream && short_write && count) {
        count--;
    }
    return __real_fwrite(data, size, count, fp);
}

int
__wrap_fclose(FILE *fp)
{
    int fail = fp == fault_stream && bad_close;

    return __real_fclose(fp) || fail ? EOF : 0;
}

static int
finish_swap(PrpSwap *swap, const unsigned char *src, PrpSwapFile **file,
            unsigned char **dst)
{
    int rc;

    do {
        rc = prp_swap_step(swap, src, file, dst);
    } while (rc == SWAP_MORE);
    return rc;
}

static void
test_swap(void)
{
    static const char cache[] = "C:/APPDATA/KYUSHIKI.APP/CACHE";
    static const int depths[] = {1, 4, 8, 16, 24, 32};
    PrpSwap swap = {0};
    PrpSwapFile *file = NULL;
    PrpSwapKey key = {9, 705, 6, 8, 3, 511, 313, 1};
    unsigned char *src = malloc(511 * 313 * 4), *dst = NULL;
    char path[600], collision[600], line[PRP_LINE_N];
    PrpRequest request = {.action = PRP_REFRESH, .full = 1};
    FILE *fp;
    int i;
    size_t n;

    assert(!prp_encode(&request, 705, line) && !strcmp(line, "REFRESH 705 full\n"));
    assert(src && !fs_exists(cache));
    for (n = 0; n < 511 * 313 * 4; n++) {
        src[n] = (unsigned char)(n * 17 + 3);
    }
    read_only_cache = 1;
    assert(prp_swap_save(&swap, &key) == SWAP_FAILURE && !fs_exists(cache));
    read_only_cache = 0;
    assert(prp_swap_save(&swap, &key) == SWAP_MORE);
    assert(fs_exists(cache));
    assert(!plat_host_path(swap.current->path, path, sizeof(path)));
    assert(prp_swap_step(&swap, src, &file, &dst) == SWAP_MORE);
    prp_swap_cancel(&swap);
    assert(!prp_swap_collect(&swap) && access(path, F_OK) && !file);
    assert(!plat_host_path("C:/APPDATA/KYUSHIKI.APP/CACHE/KY000002.SWP", collision,
                           sizeof(collision)));
    fp = fopen(collision, "wb");
    assert(fp && fputs("other", fp) >= 0 && !fclose(fp));
    key.bits = 15;
    assert(prp_swap_save(&swap, &key) == SWAP_FAILURE);
    for (i = 0; i < (int)(sizeof(depths) / sizeof(depths[0])); i++) {
        size_t bits = 511 * 313 * depths[i];

        key.bits = depths[i];
        n = (bits + 7) / 8;
        assert(prp_swap_save(&swap, &key) == SWAP_MORE);
        assert(finish_swap(&swap, src, &file, &dst) == SWAP_DONE && file->length == n);
        assert(!plat_host_path(file->path, path, sizeof(path))
               && strcmp(path, collision));
        key.slot_generation++;
        assert(prp_swap_load(&swap, &key, file) == SWAP_FAILURE && !swap.buffer);
        key.slot_generation--;
        assert(prp_swap_load(&swap, &key, file) == SWAP_MORE);
        prp_swap_cancel(&swap);
        assert(!prp_swap_collect(&swap) && !access(path, F_OK));
        assert(prp_swap_load(&swap, &key, file) == SWAP_MORE);
        assert(finish_swap(&swap, NULL, &file, &dst) == SWAP_DONE);
        assert(!memcmp(src, dst, n - 1));
        assert(dst[n - 1] == (src[n - 1] & (0xffu << ((8 - bits) & 7))));
        plat_block_free(dst);
        dst = NULL;
        assert(!prp_swap_collect(&swap) && access(path, F_OK));
    }
    for (i = 0; i < 3; i++) {
        assert(prp_swap_save(&swap, &key) == SWAP_MORE);
        fault_stream = swap.stream;
        short_write = i == 0;
        bad_close = i == 1;
        if (i == 2) {
            while (!swap.buffer) {
                assert(prp_swap_step(&swap, src, &file, &dst) == SWAP_MORE);
            }
            fault_stream = swap.stream;
            short_read = 1;
        }
        assert(finish_swap(&swap, src, &file, &dst) == SWAP_FAILURE);
        fault_stream = NULL;
        short_read = short_write = bad_close = 0;
        assert(!swap.current && !swap.buffer && !prp_swap_collect(&swap));
    }
    assert(prp_swap_save(&swap, &key) == SWAP_MORE);
    assert(!finish_swap(&swap, src, &file, &dst));
    assert(!plat_host_path(file->path, path, sizeof(path)));
    fp = fopen(path, "r+b");
    assert(fp && !fseek(fp, 50, SEEK_SET) && fputc(0, fp) == 0 && !fclose(fp));
    assert(prp_swap_load(&swap, &key, file) == SWAP_MORE);
    assert(finish_swap(&swap, NULL, &file, &dst) == SWAP_FAILURE && !dst);
    assert(!truncate(path, 60));
    assert(prp_swap_load(&swap, &key, file) == SWAP_FAILURE && !swap.buffer);
    assert(!prp_swap_dispose(&swap) && access(path, F_OK));
    assert(fs_exists("C:/APPDATA/KYUSHIKI.APP/SETTINGS.INI"));
    fp = fopen(collision, "rb");
    assert(fp && fgets(line, sizeof(line), fp) && !strcmp(line, "other")
           && !fclose(fp));
    assert(!unlink(collision));
    free(src);
}

static void
test_picture_state(void)
{
    PrpPicture picture = {0};

    assert(picture.storage == PRP_PIC_NONE && picture.work == PRP_PIC_IDLE);
    prp_picture_begin(&picture);
    prp_picture_publish(&picture);
    assert(picture.storage == PRP_PIC_RAM && picture.revision == 1
           && !picture.needs_render);
    prp_picture_invalidate(&picture);
    prp_picture_begin(&picture);
    prp_picture_invalidate(&picture);
    assert(picture.revision == 1 && picture.work == PRP_PIC_RENDERING);
    prp_picture_publish(&picture);
    assert(picture.needs_render && picture.work == PRP_PIC_IDLE);
    prp_picture_publish(&picture);
    assert(picture.needs_render && picture.revision == 3);
    prp_picture_begin(&picture);
    prp_picture_publish(&picture);
    assert(!picture.needs_render && picture.revision == 4);
}

/* Start from the seven-key file written by test_settings_and_stats. */
static void
test_profiles(void)
{
    static const char id[] = "KYUSHIKI.APP";
    AppStorage store = {0};
    WrpSettings wrp;
    PrpSettings prp;
    int selected, before, i;
    char value[129], path[600];
    FILE *fp;

    fail_commit = 1;
    assert(kyu_profiles_load(&wrp, &prp, &selected, 16) == -2);
    assert(prp.inactive_tabs == PRP_INACTIVE_ALL);
    assert(prp_delays_ms[prp.delay_index] == 500);
    assert(prp.level == 1 && prp.mouse_rate == 20 && prp.updates == 4
           && prp.popup == PRP_ALLOW);
    assert(!selected && wrp.refresh == 0 && !strcmp(wrp.host, "wrp.example:8080"));
    assert(wrp.quality == 40 && prp.quality == 75 && !*prp.host && !prp.tls);
    assert(app_storage_get(&store, id, "host", value, sizeof(value)) == 1);
    assert(app_storage_get(&store, id, "wrp_host", value, sizeof(value)) == 0);
    app_storage_dispose(&store);
    fail_commit = 0;
    assert(!kyu_profiles_load(&wrp, &prp, &selected, 16));
    before = commits;
    assert(!kyu_profiles_load(&wrp, &prp, &selected, 16) && commits == before);
    assert(!strcmp(prp.type, "png") && prp.zoom == 100 && !strcmp(prp.colors, "full"));
    assert(!strcmp(wrp.host, "wrp.example:8080") && wrp.refresh == 0);
    memset(value, 'a', 128);
    value[128] = 0;
    assert(wrp_settings_apply_line(&wrp, "download", value));
    value[127] = 0;
    assert(!wrp_settings_apply_line(&wrp, "download", value));
    strcpy(prp.host, "home:4173");
    prp.tls = 1;
    prp.zoom = 175;
    assert(!kyu_profiles_save(&wrp, &prp, 1));
    assert(!kyu_profiles_load(&wrp, &prp, &selected, 16));
    assert(selected && prp.tls && prp.zoom == 175 && !strcmp(prp.host, "home:4173"));
    assert(!strcmp(wrp.download, value) && wrp.zoom == WRP_ZOOM_10);
    store = (AppStorage){0};
    assert(!app_storage_set(&store, id, "prp_level", "2"));
    assert(prp.mouse_rate == 20);
    assert(!app_storage_set(&store, id, "prp_mouse", "off"));
    assert(!app_storage_set(&store, id, "prp_updates", "off"));
    assert(!app_storage_set(&store, id, "prp_newpage", "samepage"));
    assert(!app_storage_commit(&store, id));
    app_storage_dispose(&store);
    assert(!kyu_profiles_load(&wrp, &prp, &selected, 16));
    assert(!kyu_profiles_save(&wrp, &prp, 0));
    store = (AppStorage){0};
    assert(app_storage_get(&store, id, "prp_level", value, sizeof(value)) == 1);
    assert(!strcmp(value, "2"));
    assert(!kyu_profiles_load(&wrp, &prp, &selected, 16));
    assert(!selected && prp.level == 2 && !prp.mouse_rate && !prp.updates
           && prp.popup == PRP_SAMEPAGE);
    prp.level = 1;
    fail_commit = 1;
    assert(kyu_profiles_save(&wrp, &prp, 1));
    fail_commit = 0;
    assert(!kyu_profiles_load(&wrp, &prp, &selected, 16) && prp.level == 2
           && !selected);
    assert(!app_storage_set(&store, id, "prp_level", "2x"));
    assert(!app_storage_set(&store, id, "prp_debounce", "750ms"));
    assert(!app_storage_set(&store, id, "prp_mouse", "31"));
    assert(!app_storage_set(&store, id, "prp_updates", "31"));
    assert(!app_storage_set(&store, id, "prp_newpage", "unknown"));
    assert(!app_storage_commit(&store, id));
    app_storage_dispose(&store);
    assert(!kyu_profiles_load(&wrp, &prp, &selected, 16));
    assert(prp.level == 1 && prp.mouse_rate == 20 && prp.updates == 4
           && prp.popup == PRP_ALLOW);
    assert(prp_delays_ms[prp.delay_index] == 500);
    for (i = 0; i < PRP_DELAY_COUNT; i++) {
        static const char *const delays[] = {"100", "250", "500", "750", "1000"};

        store = (AppStorage){0};
        prp.delay_index = i;
        assert(!kyu_profiles_save(&wrp, &prp, 1));
        assert(app_storage_get(&store, id, "prp_debounce", value, sizeof(value)) == 1);
        assert(!strcmp(value, delays[i]));
        app_storage_dispose(&store);
        assert(!kyu_profiles_load(&wrp, &prp, &selected, 16) && prp.delay_index == i);
    }
    for (i = PRP_INACTIVE_ALL; i < PRP_PAGE_LIMIT; i++) {
        static const char *const values[] = {"all", "0", "1", "2", "3",
                                             "4",   "5", "6", "7"};

        prp.level = 2;
        prp.inactive_tabs = i;
        assert(!kyu_profiles_save(&wrp, &prp, 1));
        store = (AppStorage){0};
        assert(app_storage_get(&store, id, "prp_inactive_tabs", value, sizeof(value))
               == 1);
        assert(!strcmp(value, values[i + 1]));
        app_storage_dispose(&store);
        assert(!kyu_profiles_load(&wrp, &prp, &selected, 16));
        assert(selected && prp.level == 2 && prp.inactive_tabs == i);
        prp.level = 1;
        assert(!kyu_profiles_save(&wrp, &prp, 0));
        assert(!kyu_profiles_load(&wrp, &prp, &selected, 16));
        assert(!selected && prp.level == 1 && prp.inactive_tabs == i);
    }
    for (i = 0;; i++) {
        static const char *const bad[] = {"8", "-1", "00", "1x", "none", "", NULL};

        if (!bad[i]) {
            break;
        }
        store = (AppStorage){0};
        assert(!app_storage_set(&store, id, "prp_inactive_tabs", bad[i]));
        assert(!app_storage_commit(&store, id));
        app_storage_dispose(&store);
        assert(!kyu_profiles_load(&wrp, &prp, &selected, 16));
        assert(prp.inactive_tabs == PRP_INACTIVE_ALL);
    }
    prp.inactive_tabs = PRP_PAGE_LIMIT;
    assert(kyu_profiles_save(&wrp, &prp, 1) == -1);
    prp.inactive_tabs = PRP_INACTIVE_ALL;
    prp.delay_index = PRP_DELAY_COUNT;
    assert(kyu_profiles_save(&wrp, &prp, 1) == -1);
    prp.delay_index = PRP_DELAY_DEFAULT;
    prp.updates = 30;
    prp.popup = PRP_BLOCK;
    assert(!kyu_profiles_save(&wrp, &prp, 1));
    assert(!kyu_profiles_load(&wrp, &prp, &selected, 16));
    assert(selected && prp.updates == 30 && prp.popup == PRP_BLOCK);
    assert(!plat_host_path("C:/APPDATA/KYUSHIKI.APP/SETTINGS.INI", path, sizeof(path)));
    fp = fopen(path, "a");
    assert(fp);
    fputs("[Settings]\nhost=old\ninvalid key=bad\n", fp);
    assert(!fclose(fp));
    before = commits;
    assert(kyu_profiles_load(&wrp, &prp, &selected, 16) == -1 && commits == before);
}

static void
test_settings_and_stats(void)
{
    WrpSettings set, loaded;
    AppStorage store;
    WrpStats stats;
    WrpPage page;
    char buf[KYU_HOST_N], text[80];
    const char *keys[] = {"host", "download", "type",   "colors",
                          "zoom", "quality",  "refresh"};
    int i;

    wrp_settings_defaults(&set, 16);
    assert(set.type == WRP_TYPE_AB8 && set.colors == WRP_COLOR_16N && set.refresh == 3);
    wrp_settings_defaults(&set, 256);
    assert(set.type == WRP_TYPE_AB8 && set.colors == WRP_COLOR_216N);
    wrp_settings_defaults(&set, 2);
    assert(set.type == WRP_TYPE_ABM);
    assert(wrp_settings_apply_line(&set, "refresh", "61") != 0);
    assert(set.refresh == 3);
    assert(wrp_settings_apply_line(&set, "refresh", "0") == 0 && set.refresh == 0);
    assert(wrp_settings_apply_line(&set, "host", "wrp.example:8080") == 0);
    assert(wrp_settings_apply_line(&set, "download", "") == 0);
    assert(wrp_settings_apply_line(&set, "type", "png") == 0);
    assert(wrp_settings_apply_line(&set, "quality", "40") == 0);
    memset(&store, 0, sizeof(store));
    for (i = 0; i < 7; i++) {
        assert(wrp_setting_format(&set, keys[i], buf, (int)sizeof(buf)) == 0);
        assert(app_storage_set(&store, "KYUSHIKI.APP", keys[i], buf) == 0);
    }
    assert(app_storage_commit(&store, "KYUSHIKI.APP") == 0);
    app_storage_dispose(&store);
    memset(&store, 0, sizeof(store));
    memset(&loaded, 0, sizeof(loaded));
    wrp_settings_defaults(&loaded, 16);
    for (i = 0; i < 7; i++) {
        assert(app_storage_get(&store, "KYUSHIKI.APP", keys[i], buf, sizeof(buf)) == 1);
        assert(wrp_settings_apply_line(&loaded, keys[i], buf) == 0);
    }
    app_storage_dispose(&store);
    assert(strcmp(loaded.host, "wrp.example:8080") == 0);
    assert(loaded.download[0] == '\0');
    assert(loaded.type == WRP_TYPE_PNG && loaded.quality == 40 && loaded.refresh == 0);

    wrp_stats_clear(&stats);
    assert(!wrp_stats_ready(&stats));
    wrp_stats_text(&stats, "Action", text, (int)sizeof(text));
    assert(strcmp(text, "-") == 0);
    wrp_stats_begin(&stats, "wrp.example", WRP_ACT_GO, "notes", &loaded, 320, 200);
    assert(!wrp_stats_ready(&stats));
    memset(&page, 0, sizeof(page));
    page.ok = 1;
    page.total_h = 900;
    page.kb = WRP_KB_PASSWORD;
    memcpy(page.landed, "http://landed", 14);
    memcpy(page.img, "/img/p", 7);
    wrp_stats_finish(&stats, "200", 1500, &page, "image/png", 40);
    assert(wrp_stats_ready(&stats));
    wrp_stats_text(&stats, "Action", text, (int)sizeof(text));
    assert(strcmp(text, "Go") == 0);
    wrp_stats_text(&stats, "Time", text, (int)sizeof(text));
    assert(strcmp(text, "1.5 s") == 0);
    wrp_stats_text(&stats, "Mode", text, (int)sizeof(text));
    assert(strcmp(text, "ISMAP") == 0);
    wrp_stats_text(&stats, "Slices", text, (int)sizeof(text));
    assert(strcmp(text, "Yes") == 0);
    wrp_stats_text(&stats, "Typing refresh", text, (int)sizeof(text));
    assert(strcmp(text, "Off") == 0);
    wrp_stats_text(&stats, "Focus", text, (int)sizeof(text));
    assert(strcmp(text, "Password") == 0);
    wrp_stats_text(&stats, "Page URL", text, (int)sizeof(text));
    assert(strcmp(text, "http://landed") == 0);
    wrp_stats_text(&stats, "Image size", text, (int)sizeof(text));
    assert(strcmp(text, "40B") == 0);
    wrp_stats_finish(&stats, "200", 1500, &page, "image/png", 65539);
    wrp_stats_text(&stats, "Image size", text, (int)sizeof(text));
    assert(strcmp(text, "64.00KB") == 0);
}

static void
test_keys_body(void)
{
    char body[KYU_KEYS_BODY_N];

    assert(!wrp_keys_allowed(WRP_KB_NONE));
    assert(wrp_keys_allowed(WRP_KB_TEXT));
    assert(wrp_keys_allowed(WRP_KB_PASSWORD));
    assert(wrp_keys_body(NULL, body, (int)sizeof(body)) != 0);
    assert(wrp_keys_body("", body, (int)sizeof(body)) != 0);
    assert(wrp_keys_body("a", body, (int)sizeof(body)) == 0);
    assert(strcmp(body, "k=a") == 0);
    assert(wrp_keys_body("hello world", body, (int)sizeof(body)) == 0);
    assert(strcmp(body, "k=hello%20world") == 0);
    assert(wrp_keys_body("a+b&c", body, (int)sizeof(body)) == 0);
    assert(strcmp(body, "k=a%2Bb%26c") == 0);
    assert(wrp_keys_body("\x08", body, (int)sizeof(body)) == 0);
    assert(strcmp(body, "k=%08") == 0);
    assert(wrp_keys_body("ab", body, 4) != 0);
}

static void
test_keys_echo(void)
{
    char line[16];
    char shown[80];

    line[0] = '\0';
    wrp_keys_echo(line, (int)sizeof(line), "ab", 0);
    assert(strcmp(line, "ab") == 0);
    wrp_keys_echo(line, (int)sizeof(line), "c", 0);
    assert(strcmp(line, "abc") == 0);
    wrp_keys_echo(line, (int)sizeof(line), "\x08", 0);
    assert(strcmp(line, "ab") == 0);
    wrp_keys_echo(line, (int)sizeof(line), "\x08\x08\x08", 0);
    assert(line[0] == '\0');
    wrp_keys_echo(line, (int)sizeof(line), "a\nb", 0);
    assert(strcmp(line, "ab") == 0);
    line[0] = '\0';
    wrp_keys_echo(line, (int)sizeof(line),
                  "a\x08"
                  "c",
                  0);
    assert(strcmp(line, "c") == 0);
    wrp_keys_echo(NULL, 8, "a", 0);
    wrp_keys_echo(line, 1, "z", 0);
    assert(strcmp(line, "c") == 0);
    line[0] = '\0';
    wrp_keys_echo(line, (int)sizeof(line), "secret", 1);
    assert(strcmp(line, "******") == 0);
    wrp_keys_echo(line, (int)sizeof(line), "\x08x", 1);
    assert(strcmp(line, "******") == 0);
    line[0] = '\0';
    wrp_keys_echo(line, 4, "abcd", 0);
    assert(strcmp(line, "bcd") == 0);

    wrp_keys_status("", 40, shown, (int)sizeof(shown));
    assert(shown[0] == '\0');
    wrp_keys_status(NULL, 40, shown, (int)sizeof(shown));
    assert(shown[0] == '\0');
    wrp_keys_status("hi", 40, shown, (int)sizeof(shown));
    assert(strcmp(shown, "Keyboard: hi") == 0);
    wrp_keys_status("hi", 10, shown, (int)sizeof(shown));
    assert(shown[0] == '\0');
    wrp_keys_status("hello", 14, shown, (int)sizeof(shown));
    assert(strcmp(shown, "Keyboard: ...o") == 0);
    wrp_keys_status("hello", 16, shown, (int)sizeof(shown));
    assert(strcmp(shown, "Keyboard: hello") == 0);
}

static void
test_keys_push(void)
{
    char line[8];

    line[0] = '\0';
    wrp_keys_push(line, (int)sizeof(line), "ab");
    assert(strcmp(line, "ab") == 0);
    wrp_keys_push(line, (int)sizeof(line), "\x08");
    assert(strcmp(line, "a") == 0);
    wrp_keys_push(line, (int)sizeof(line), "\x08\x08");
    assert(strcmp(line, "\x08") == 0);
    wrp_keys_push(line, (int)sizeof(line), "c");
    assert(strcmp(line, "\x08"
                        "c")
           == 0);
    line[0] = '\0';
    wrp_keys_push(line, 4, "abcd");
    assert(strcmp(line, "bcd") == 0);
    wrp_keys_push(NULL, 4, "a");
    wrp_keys_push(line, 4, NULL);
}

static void
serve_one(int client)
{
    char req[2048], line[256];
    const char *path, *end, *body, *extra;
    int n, got;

    got = 0;
    while (got < (int)sizeof(req) - 1) {
        n = (int)recv(client, req + got, (size_t)((int)sizeof(req) - 1 - got), 0);
        if (n <= 0) {
            break;
        }
        got += n;
        req[got] = '\0';
        if (strstr(req, "\r\n\r\n") != NULL) {
            break;
        }
    }
    if (!strncmp(req, "POST /send", 10) || !strncmp(req, "DELETE /send", 12)) {
        if (req[0] == 'P') {
            body = strstr(req, "\r\n\r\n");
            assert(body && strstr(req, "Content-Type: application/octet-stream\r\n"));
            assert(strstr(
                req, "Content-Disposition: attachment; filename=\"test.bin\"\r\n"));
            body += 4;
            if (strstr(req, "POST /send/raw ")) {
                while (req + got - body < 4) {
                    n = recv(client, req + got, sizeof(req) - got, 0);
                    assert(n > 0);
                    got += n;
                }
                assert(!memcmp(body, "a\0b\n", 4));
            } else {
                assert(strstr(req, "Content-Length: 0\r\n"));
            }
        }
        extra = strstr(req, "/send/405 ")
                    ? "HTTP/1.1 405 Method Not Allowed\r\nContent-Length: 0\r\n\r\n"
                : strstr(req, "/send/413 ")
                    ? "HTTP/1.1 413 Too Large\r\nContent-Length: 0\r\n\r\n"
                    : "HTTP/1.1 204 No Content\r\nConnection: close\r\n\r\n";
        send(client, extra, strlen(extra), MSG_NOSIGNAL);
        close(client);
        return;
    }
    path = req;
    if (strncmp(req, "GET ", 4) == 0) {
        path = req + 4;
    }
    end = strchr(path, ' ');
    if (end == NULL) {
        end = path + strlen(path);
    }
    n = (int)(end - path);
    if (n > (int)sizeof(line) - 1) {
        n = (int)sizeof(line) - 1;
    }
    memcpy(line, path, (size_t)n);
    line[n] = '\0';
    if (g_reqlog != NULL) {
        fprintf(g_reqlog, "%s\n", line);
        fflush(g_reqlog);
    }
    if (!strcmp(line, "/large") || !strcmp(line, "/cancel")) {
        char block[8192] = {0};
        int i;

        extra =
            "HTTP/1.1 200 OK\r\nContent-Length: 5242880\r\nConnection: close\r\n\r\n";
        send(client, extra, strlen(extra), MSG_NOSIGNAL);
        for (i = 0; i < 640; i++) {
            if (send(client, block, sizeof(block), MSG_NOSIGNAL)
                != (ssize_t)sizeof(block)) {
                break;
            }
            if (!i) {
                usleep(30000);
            }
        }
    } else if (strstr(line, "/dl/") != NULL) {
        body = "hello-dl";
        extra = "HTTP/1.1 200 OK\r\n"
                "Content-Type: application/octet-stream\r\n"
                "Content-Disposition: attachment; filename=\"Report.TXT\"\r\n"
                "Content-Length: 8\r\nConnection: close\r\n\r\n";
        send(client, extra, strlen(extra), 0);
        send(client, body, 8, 0);
    } else {
        extra = "HTTP/1.1 302 Found\r\nLocation: /dl/abc\r\n"
                "Content-Length: 0\r\nConnection: close\r\n\r\n";
        send(client, extra, strlen(extra), 0);
    }
    close(client);
}

static int
serve(int port_fd)
{
    struct sockaddr_in addr;
    socklen_t len;
    int listener, client, port, i;

    listener = socket(AF_INET, SOCK_STREAM, 0);
    if (listener < 0) {
        return 1;
    }
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(0x7f000001);
    addr.sin_port = 0;
    if (bind(listener, (struct sockaddr *)&addr, sizeof(addr)) != 0
        || listen(listener, 4) != 0) {
        return 1;
    }
    len = sizeof(addr);
    if (getsockname(listener, (struct sockaddr *)&addr, &len) != 0) {
        return 1;
    }
    port = ntohs(addr.sin_port);
    if (write(port_fd, &port, sizeof(port)) != (ssize_t)sizeof(port)) {
        return 1;
    }
    close(port_fd);
    for (i = 0; i < 13; i++) {
        client = accept(listener, NULL, NULL);
        if (client < 0) {
            return 1;
        }
        serve_one(client);
    }
    close(listener);
    return 0;
}

static void
read_host(const char *logical, char *buf, int n)
{
    char host[4096];
    FILE *fp;
    size_t got;

    assert(plat_host_path(logical, host, (int)sizeof(host)) == 0);
    fp = fopen(host, "rb");
    assert(fp != NULL);
    got = fread(buf, 1, (size_t)n - 1, fp);
    fclose(fp);
    buf[got] = '\0';
}

static CURLMcode
waiting_for_file(CURLM *multi, int *running)
{
    (void)multi;
    *running = 1;
    return CURLM_OK;
}

static void
test_grant_timeout(CurlApi *api)
{
    CurlWsApi ws = FINDER_CURL_WS_INIT;
    PrpDownload d = {0};
    char temp[FS_PATH_N];

    ws.multi_perform = waiting_for_file;
    clock_ms = UINT32_MAX - 1000;
    assert(!prp_download_offer(&d, "local:80", 0, "/slow", "SLOW.BIN", 0));
    assert(!prp_download_start(&d, "C:/FILES", api, &ws, NULL));
    strcpy(temp, d.temp);
    clock_ms += 59999;
    assert(prp_download_step(&d) == 1 && fs_exists(temp));
    clock_ms++;
    assert(prp_download_step(&d) == -3 && !fs_exists(temp) && !d.attached);

    assert(!prp_download_offer(&d, "local:80", 0, "/stall", "STALL.BIN", 0));
    assert(!prp_download_start(&d, "C:/FILES", api, &ws, NULL));
    strcpy(temp, d.temp);
    d.received = 1;
    clock_ms += 29999;
    assert(prp_download_step(&d) == 1);
    clock_ms++;
    assert(prp_download_step(&d) == -3 && !fs_exists(temp) && !d.attached);
    clock_ms = 0;
}

static void
test_grants(CurlApi *api, int port)
{
    static const CurlWsApi ws = FINDER_CURL_WS_INIT;
    static const char *const paths[] = {"/large", "/cancel", "/dl/short", "/redirect",
                                        "dl/unknown"};
    static const char *const names[] = {"BIG.BIN", "STOP.BIN", "SHORT.BIN", "REDIR.BIN",
                                        "OK.BIN"};
    static const int sizes[] = {5242880, 0, 9, 0, 0};
    PrpDownload d = {0};
    char server[64], path[FS_PATH_N], temp[FS_PATH_N], host[4096], body[16];
    struct stat st;
    int i, rc, steps;

    assert(!prp_download_offer(&d, "Local:443", 1, "https://LOCAL/file", "x", 0));
    assert(!strcmp(d.url, "https://Local:443/file"));
    assert(prp_download_offer(&d, "Local:443", 1, "/another", "x", 0));
    assert(!prp_download_cancel(&d));
    assert(prp_download_offer(&d, "local:443", 1, "http://local/file", "x", 0));
    assert(prp_download_offer(&d, "local:443", 1, "https://other/file", "x", 0));
    assert(prp_download_offer(&d, "local:443", 1, "https://user@local/file", "x", 0));
    assert(prp_download_offer(&d, "local:443", 1, "//other/file", "x", 0));
    assert(prp_download_offer(&d, "local:443", 1, "/file#fragment", "x", 0));
    test_grant_timeout(api);
    snprintf(server, sizeof(server), "127.0.0.1:%d", port);
    for (i = 0; i < 5; i++) {
        assert(!prp_download_offer(&d, server, 0, paths[i], names[i], sizes[i]));
        assert(!prp_download_start(&d, "C:/FILES", api, &ws, NULL));
        strcpy(temp, d.temp);
        assert(!fs_join(path, sizeof(path), "C:/FILES", names[i]));
        steps = 0;
        while ((rc = prp_download_step(&d)) == 1) {
            assert(!fs_exists(path) && ++steps < 10000);
            if (i == 1 && d.received) {
                assert(!prp_download_cancel(&d));
                break;
            }
            usleep(1000);
        }
        assert(!fs_exists(temp) && !d.easy && !d.multi && !d.file && !*d.url);
        if (!i) {
            assert(!rc && !plat_host_path(path, host, sizeof(host)));
            assert(!stat(host, &st) && st.st_size == 5242880);
        } else if (i == 4) {
            assert(!rc);
            read_host(path, body, sizeof(body));
            assert(!strcmp(body, "hello-dl"));
        } else {
            assert(rc && !fs_exists(path));
        }
    }
}

static void
test_uploads(CurlApi *api, int port)
{
    static const CurlWsApi ws = FINDER_CURL_WS_INIT;
    static const char *const urls[] = {"/send/raw", "/send/empty",   "/send/405",
                                       "/send/413", "/send/missing", "/send/large"};
    const char *path = "C:/FILES/t e!st.bin", *problem;
    char host[4096], server[64];
    PrpTransfer d = {0};
    FILE *f;
    int i, rc;

    snprintf(server, sizeof(server), "127.0.0.1:%d", port);
    assert(prp_upload_offer(&d, server, 0, "https://other.invalid/file"));
    assert(!plat_host_path(path, host, sizeof(host)));
    f = fopen(host, "wb");
    assert(f && fwrite("a\0b\n", 1, 4, f) == 4 && !fclose(f));
    for (i = 0; i < 6; i++) {
        if (i == 1) assert(!truncate(host, 0));
        if (i == 5) {
            assert(!truncate(host, 32 * 1024 * 1024));
            assert(!prp_upload_offer(&d, server, 0, "/send/limit"));
            assert(!prp_upload_start(&d, path, api, &ws, NULL, &problem) && !problem);
            assert(d.file && d.expected == 32 * 1024 * 1024);
            assert(!prp_transfer_cancel(&d) && !d.attached && !d.file);
            assert(!truncate(host, 32 * 1024 * 1024 + 1));
        }
        assert(!prp_upload_offer(&d, server, 0, urls[i]));
        assert(!prp_upload_start(&d, i == 4 ? "C:/FILES/missing" : path, api, &ws, NULL,
                                 &problem));
        assert(!!problem == (i >= 4) && !!d.file == (i < 4));
        while ((rc = prp_transfer_step(&d)) == 1) {
            usleep(1000);
        }
        assert(rc == (i == 2 ? -405 : i == 3 ? -413 : 0));
        assert(!d.file && !d.easy && !d.headers && !d.multi && !d.attached && !*d.url);
    }
    assert(!unlink(host));
}

static void
test_http_and_download(void)
{
    CurlApi api;
    WrpHttpResult result;
    char log_path[600], query[1600], url[2048], line[512], written[FS_PATH_N];
    char body[32], saved_name[FS_NAME_N];
    int fds[2], port, status;
    pid_t pid;
    FILE *log;

    assert(pipe(fds) == 0);
    snprintf(log_path, sizeof(log_path), "%s/req.log", g_root);
    g_reqlog = fopen(log_path, "w");
    assert(g_reqlog != NULL);
    pid = fork();
    assert(pid >= 0);
    if (pid == 0) {
        close(fds[0]);
        fclose(g_reqlog);
        g_reqlog = fopen(log_path, "a");
        status = serve(fds[1]);
        if (g_reqlog != NULL) {
            fclose(g_reqlog);
        }
        _exit(status);
    }
    close(fds[1]);
    assert(read(fds[0], &port, sizeof(port)) == (ssize_t)sizeof(port));
    close(fds[0]);
    fill_curl(&api);
    assert(api.global_init(CURL_GLOBAL_DEFAULT) == 0);
    assert(fs_mkdir("C:", "DESKTOP") == 0);
    assert(!fs_is_dir("C:/DESKTOP/DOWNLOAD"));
    assert(wrp_page_query(query, (int)sizeof(query), "notes", NULL, 40, 20, "16n",
                          "ab8", "1.0", 75, 0)
           == 0);
    snprintf(url, sizeof(url), "http://127.0.0.1:%d/?%s", port, query);
    memset(&result, 0, sizeof(result));
    assert(wrp_http_exchange(&api, url, NULL, "image/x-ab8", test_pump, NULL, test_ca,
                             &result)
           == 0);
    assert(result.code == 302);
    assert(strstr(result.location, "/dl/abc") != NULL);
    wrp_http_result_free(&result);
    assert(!fs_exists("C:/DESKTOP/DOWNLOAD"));
    snprintf(url, sizeof(url), "http://127.0.0.1:%d/dl/abc", port);
    memset(&result, 0, sizeof(result));
    assert(wrp_http_exchange(&api, url, NULL, NULL, test_pump, NULL, test_ca, &result)
           == 0);
    assert(result.code == 200 && result.body_n == 8);
    wrp_disposition_name(result.disposition, saved_name, (int)sizeof(saved_name));
    assert(kyu_save_download((const unsigned char *)result.body, result.body_n, "",
                             saved_name, written, (int)sizeof(written))
           == 0);
    wrp_http_result_free(&result);
    assert(fs_is_dir("C:/DESKTOP/DOWNLOAD"));
    read_host(written, body, (int)sizeof(body));
    assert(strcmp(body, "hello-dl") == 0);
    assert(strstr(written, "Report.TXT") != NULL);
    assert(kyu_save_download((const unsigned char *)"hello-dl", 8, "", "Report.TXT",
                             written, (int)sizeof(written))
           == 0);
    assert(strstr(written, "Report (1).TXT") != NULL);
    read_host(written, body, (int)sizeof(body));
    assert(strcmp(body, "hello-dl") == 0);
    assert(kyu_save_download((const unsigned char *)"x", 1, "C:/MISSING/OUT", "A.BIN",
                             written, (int)sizeof(written))
           != 0);
    assert(!fs_exists("C:/MISSING"));
    test_grants(&api, port);
    test_uploads(&api, port);
    api.global_cleanup();
    assert(waitpid(pid, &status, 0) == pid);
    assert(status == 0);
    log = fopen(log_path, "r");
    assert(log != NULL);
    assert(fgets(line, (int)sizeof(line), log) != NULL);
    assert(strstr(line, "sl=1") != NULL);
    assert(strstr(line, "/dl/") == NULL);
    assert(fgets(line, (int)sizeof(line), log) != NULL);
    assert(strstr(line, "/dl/abc") != NULL);
    fclose(log);
}

static void
test_bookmarks(void)
{
    KyuBookmarks list = {0};
    KyuBookmark entry = {"First", "https://example.org/a?b=c&d=e#f"};
    char path[PLAT_PATH_N], backup[PLAT_PATH_N];
    int i;
    FILE *fp;

    assert(!kyu_bookmarks_load(&list) && list.count == 3);
    assert(fs_exists("C:/APPDATA/KYUSHIKI.APP/BOOKMARK.INI"));
    assert(!kyu_bookmarks_load(&list) && list.count == 3);
    assert(!strcmp(list.rows[0].name, "GitHub - dutchtux3000/dos-finder"));
    assert(!strcmp(list.rows[0].url, "https://github.com/dutchtux3000/dos-finder"));
    assert(!strcmp(list.rows[1].name, "Github - Page Render Protocol"));
    assert(!strcmp(list.rows[1].url, "https://github.com/dutchtux3000/prp"));
    assert(!strcmp(list.rows[2].name, "Github - Web Rendering Proxy"));
    assert(!strcmp(list.rows[2].url, "https://github.com/tenox7/wrp"));
    for (i = 2; i >= 0; i--) {
        assert(!kyu_bookmarks_change(&list, 0, NULL, 0));
        assert(!kyu_bookmarks_load(&list) && list.count == i);
    }
    {
        WrpPage page;
        char html[600];

        snprintf(html, sizeof(html),
                 "<input name=url value='https://example.org/%0480d'>", 1);
        wrp_parse_page(html, (long)strlen(html), &page);
        assert(page.url_clipped);
    }
    assert(!kyu_bookmark_url("https://"));
    assert(!kyu_bookmark_url("http://host:65536"));
    assert(!kyu_bookmark_url("http://host:abc"));
    assert(kyu_bookmark_url("http://[::1]:8080/"));
    assert(!kyu_bookmark_url("http://user:pass@host/"));
    assert(!kyu_bookmark_url("file:///example"));
    assert(!kyu_bookmark_name("  "));
    assert(!kyu_bookmarks_change(&list, 0, &entry, 0));
    for (i = 1; i < 13; i++) {
        snprintf(entry.name, sizeof(entry.name), "Row %d", i);
        assert(!kyu_bookmarks_change(&list, i, &entry, 0));
    }
    assert(kyu_bookmarks_change(&list, 0, NULL, -1));
    assert(kyu_bookmarks_change(&list, 12, NULL, 1));
    assert(!kyu_bookmarks_change(&list, 5, NULL, -1));
    assert(!kyu_bookmarks_load(&list) && list.count == 13);
    assert(!strcmp(list.rows[4].name, "Row 5"));
    assert(!strcmp(list.rows[0].url, entry.url));
    assert(!kyu_bookmarks_change(&list, 4, NULL, 1));
    memset(entry.url + 20, 'a', KYU_URL_N - 21);
    entry.url[KYU_URL_N - 1] = 0;
    assert(!kyu_bookmarks_change(&list, 4, &entry, 0));
    assert(!kyu_bookmarks_load(&list) && !strcmp(list.rows[4].url, entry.url));
    assert(!plat_host_path("C:/APPDATA/KYUSHIKI.APP/BOOKMARK.INI", path, sizeof(path)));
    assert(!plat_host_path("C:/APPDATA/KYUSHIKI.APP/BOOKMARK.BAK", backup,
                           sizeof(backup)));
    assert(!rename(path, backup));
    assert(!kyu_bookmarks_load(&list) && list.count == 13);
    assert(!mkdir(path, 0700));
    assert(kyu_bookmarks_change(&list, 0, NULL, 0) && list.count == 13);
    assert(!rmdir(path));
    assert(!kyu_bookmarks_change(&list, 0, NULL, 0) && list.count == 12);
    fp = fopen(path, "w");
    assert(fp);
    fputs("[Bookmark1]\nName=Bad\nName=Duplicate\nURL=https://example.org/\n", fp);
    assert(!fclose(fp));
    assert(kyu_bookmarks_load(&list) && list.count == 12);
    assert(!unlink(path));
    free(list.rows);
}

int
main(void)
{
    char *made;

    snprintf(g_root, sizeof(g_root), "/tmp/kyu-test-XXXXXX");
    made = mkdtemp(g_root);
    assert(made != NULL);
    test_view_settle();
    test_download_meter();
    test_status_line();
    test_query();
    test_names();
    test_pictures();
    test_settings_and_stats();
    test_picture_state();
    test_profiles();
    test_bookmarks();
    test_swap();
    test_keys_body();
    test_keys_echo();
    test_keys_push();
    test_http_and_download();
#ifdef PRP_REFERENCE
    {
        CurlApi api;

        live_clock = 1;
        fill_curl(&api);
        assert(!api.global_init(CURL_GLOBAL_DEFAULT));
        test_prp_reference(&api);
        api.global_cleanup();
    }
#endif
    puts("kyushiki tests passed");
    return 0;
}
