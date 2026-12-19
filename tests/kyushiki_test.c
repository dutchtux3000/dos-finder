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
#include <unistd.h>
#include <curl/curl.h>

#include "apps/kyushiki/kyu_http.h"
#include "apps/kyushiki/kyu_pic.h"
#include "apps/kyushiki/kyu_proto.h"
#include "fs/fs.h"
#include "host/app_storage.h"
#include "platform/curl_dxe.h"
#include "platform/plat.h"
#include "fixtures/kyushiki/pics.h"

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

int
plat_mkdir(const char *host)
{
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

unsigned long
plat_msec(void)
{
    return 0;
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
    assert(kyu_plan_view(1, 0, 1, 0) == KYU_VIEW_PARK);
    assert(kyu_plan_view(1, 0, 0, 1) == KYU_VIEW_PARK);
    assert(kyu_plan_view(1, 0, 1, 1) == KYU_VIEW_PARK);
    assert(kyu_plan_view(0, 0, 1, 1) == KYU_VIEW_RECAPTURE);
    assert(kyu_plan_view(0, 0, 0, 1) == KYU_VIEW_SLICE);
    assert(kyu_plan_view(0, 1, 1, 1) == KYU_VIEW_IDLE);
    assert(kyu_plan_view(1, 1, 1, 0) == KYU_VIEW_IDLE);
    assert(kyu_plan_view(0, 0, 0, 0) == KYU_VIEW_IDLE);
    assert(kyu_view_delay(KYU_VIEW_PARK) == 100u);
    assert(kyu_view_delay(KYU_VIEW_SLICE) >= 400u);
    assert(kyu_view_delay(KYU_VIEW_RECAPTURE) > kyu_view_delay(KYU_VIEW_PARK));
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
    KyuPage page;

    assert(kyu_origin("", url, (int)sizeof(url)) != 0);
    assert(kyu_origin("http://", url, (int)sizeof(url)) != 0);
    assert(kyu_origin("wrp.example/app/", url, (int)sizeof(url)) == 0);
    assert(strcmp(url, "http://wrp.example/app") == 0);
    assert(kyu_origin("https://WRP.Example/", url, (int)sizeof(url)) == 0);
    assert(strcmp(url, "https://WRP.Example") == 0);
    assert(kyu_page_query(query, (int)sizeof(query), "hello world", NULL, 0, 0, "16n",
                          "abm", "1.0", 75, 0)
           == 0);
    assert(strstr(query, "sl=1") != NULL);
    assert(strstr(query, "m=ismap") != NULL);
    assert(strstr(query, "url=hello%20world") != NULL);
    assert(strstr(query, "c=16n") != NULL);
    assert(strstr(query, "&q=") == NULL);
    assert(strcmp(kyu_capture_type(KYU_TYPE_AB8), "gif") == 0);
    assert(strcmp(kyu_capture_type(KYU_TYPE_ABM), "gif") == 0);
    assert(strcmp(kyu_capture_type(KYU_TYPE_ABM3), "gif") == 0);
    assert(strcmp(kyu_capture_type(KYU_TYPE_GIF), "gif") == 0);
    assert(strcmp(kyu_capture_type(KYU_TYPE_PNG), "png") == 0);
    assert(strcmp(kyu_capture_type(KYU_TYPE_JPEG), "jpg") == 0);
    assert(kyu_capture_colors(KYU_TYPE_ABM, KYU_COLOR_216N) == KYU_COLOR_2P);
    assert(kyu_capture_colors(KYU_TYPE_ABM3, KYU_COLOR_16N) == KYU_COLOR_2P);
    assert(kyu_capture_colors(KYU_TYPE_AB8, KYU_COLOR_216N) == KYU_COLOR_216N);
    assert(kyu_capture_colors(KYU_TYPE_GIF, KYU_COLOR_2D) == KYU_COLOR_2D);
    assert(kyu_request_url("wrp.example/app/", query, url, (int)sizeof(url)) == 0);
    assert(strncmp(url, "http://wrp.example/app/?", 23) == 0);
    assert(kyu_page_query(query, (int)sizeof(query), NULL, "Bk", 12, 8, "216n", "jpg",
                          "1.0", 80, 1)
           == 0);
    assert(strstr(query, "Fn=Bk") != NULL && strstr(query, "q=80") != NULL);
    assert(kyu_click_url("wrp.example", "/map/a", 3, 10, click, (int)sizeof(click))
           == 0);
    assert(strcmp(click, "http://wrp.example/map/a?3,10") == 0);
    assert(kyu_slice_url("wrp.example", "/img/p", 20, 100, slice, (int)sizeof(slice))
           == 0);
    assert(strcmp(slice, "http://wrp.example/img/p?y=20&h=100") == 0);
    {
        const char *html;

        html = "<html><a href=\"/map/abc?z=1\">x</a>"
               "<img ismap src=\"/img/p&amp;q\" height=\"400\">"
               "<input type=\"hidden\" name=\"kb\" value=\"text\">"
               "<input type=\"hidden\" name=\"url\" value=\"http://landed/page\">"
               "</html>";
        kyu_parse_page(html, (long)strlen(html), &page);
    }
    assert(page.ok == 1);
    assert(strcmp(page.map, "/map/abc?z=1") == 0);
    assert(strcmp(page.img, "/img/p&q") == 0);
    assert(page.total_h == 400);
    assert(page.kb == KYU_KB_TEXT);
    assert(strcmp(page.landed, "http://landed/page") == 0);
    memset(&page, 0, sizeof(page));
    {
        const char *html;

        html = "<a href=\"/map/only\"></a><img ismap src=\"/img/only\">";
        kyu_parse_page(html, (long)strlen(html), &page);
    }
    assert(page.ok == 1 && page.total_h == 0 && page.kb == KYU_KB_NONE);
    memset(&page, 0, sizeof(page));
    {
        const char *html;

        html = "<html>empty</html>";
        kyu_parse_page(html, (long)strlen(html), &page);
    }
    assert(page.ok == 0 && page.kb == KYU_KB_NONE);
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
        kyu_parse_page(html, (long)strlen(html), &page);
    }
    assert(page.ok == 1);
    assert(strcmp(page.landed, "https://example.com/?a=1&b=2") == 0);
    assert(page.kb == KYU_KB_NONE);
    assert(page.total_h == 720);
    memset(&page, 0, sizeof(page));
    {
        const char *html;

        html = "<a href=\"/map/x\"><img ismap src=\"/img/x\" height=\"10\" "
               "alt=\"Url: http://from-alt.example/a,b, Size: 1 KB\"></a>";
        kyu_parse_page(html, (long)strlen(html), &page);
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
        kyu_parse_page(html, (long)strlen(html), &page);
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
    kyu_disposition_name("attachment; filename=\"a/b/Report.TXT\"", name,
                         (int)sizeof(name));
    assert(strcmp(name, "Report.TXT") == 0);
    kyu_disposition_name("attachment; filename*=UTF-8''Hello%20There.TXT", name,
                         (int)sizeof(name));
    assert(strcmp(name, "Hello There.TXT") == 0);
    kyu_disposition_name("attachment", name, (int)sizeof(name));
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
    KyuPic pic;

    assert(kyu_decode_picture(kyu_fix_ab8, kyu_fix_ab8_N, &pic) == 0);
    assert(pic.kind == KYU_PIC_INDEX && pic.w == KYU_FIX_AB8_W
           && pic.h == KYU_FIX_AB8_H);
    assert(pic.colors == KYU_FIX_AB8_C);
    expect_mem(pic.pix, kyu_fix_ab8_pix, kyu_fix_ab8_pix_N, "ab8 pixels");
    kyu_pic_free(&pic);
    assert(kyu_decode_picture(kyu_fix_abm, kyu_fix_abm_N, &pic) == 0);
    assert(pic.kind == KYU_PIC_BITS && pic.w == KYU_FIX_ABM_W
           && pic.h == KYU_FIX_ABM_H);
    expect_mem(pic.pix, kyu_fix_abm_bits, kyu_fix_abm_bits_N, "abm bits");
    kyu_pic_free(&pic);
    assert(kyu_decode_picture(kyu_fix_abm3, kyu_fix_abm3_N, &pic) == 0);
    assert(pic.w == KYU_FIX_ABM3_W && pic.h == KYU_FIX_ABM3_H);
    expect_mem(pic.pix, kyu_fix_abm3_bits, kyu_fix_abm3_bits_N, "abm3 bits");
    kyu_pic_free(&pic);
    assert(kyu_decode_picture(kyu_fix_short, kyu_fix_short_N, &pic) == 0);
    assert(pic.w == KYU_FIX_SHORT_W && pic.h == KYU_FIX_SHORT_H);
    expect_mem(pic.pix, kyu_fix_short_bits, kyu_fix_short_bits_N, "short abm");
    kyu_pic_free(&pic);
    assert(kyu_decode_picture((const unsigned char *)"XXXX", 4, &pic) != 0);
    assert(pic.pix == NULL && pic.w == 0);
    assert(kyu_decode_picture(kyu_fix_abm, 10, &pic) != 0);
}

static void
test_settings_and_stats(void)
{
    KyuSettings set, loaded;
    AppStorage store;
    KyuStats stats;
    KyuPage page;
    char buf[KYU_HOST_N], text[80];
    const char *keys[] = {"host", "download", "type",   "colors",
                          "zoom", "quality",  "refresh"};
    int i;

    kyu_settings_defaults(&set, 16);
    assert(set.type == KYU_TYPE_AB8 && set.colors == KYU_COLOR_16N && set.refresh == 3);
    kyu_settings_defaults(&set, 256);
    assert(set.type == KYU_TYPE_AB8 && set.colors == KYU_COLOR_216N);
    kyu_settings_defaults(&set, 2);
    assert(set.type == KYU_TYPE_ABM);
    assert(kyu_settings_apply_line(&set, "refresh", "61") != 0);
    assert(set.refresh == 3);
    assert(kyu_settings_apply_line(&set, "refresh", "0") == 0 && set.refresh == 0);
    assert(kyu_settings_apply_line(&set, "host", "wrp.example:8080") == 0);
    assert(kyu_settings_apply_line(&set, "download", "") == 0);
    assert(kyu_settings_apply_line(&set, "type", "png") == 0);
    assert(kyu_settings_apply_line(&set, "quality", "40") == 0);
    memset(&store, 0, sizeof(store));
    for (i = 0; i < 7; i++) {
        assert(kyu_setting_format(&set, keys[i], buf, (int)sizeof(buf)) == 0);
        assert(app_storage_set(&store, "KYUSHIKI.APP", keys[i], buf) == 0);
    }
    assert(app_storage_commit(&store, "KYUSHIKI.APP") == 0);
    app_storage_dispose(&store);
    memset(&store, 0, sizeof(store));
    memset(&loaded, 0, sizeof(loaded));
    kyu_settings_defaults(&loaded, 16);
    for (i = 0; i < 7; i++) {
        assert(app_storage_get(&store, "KYUSHIKI.APP", keys[i], buf, sizeof(buf)) == 1);
        assert(kyu_settings_apply_line(&loaded, keys[i], buf) == 0);
    }
    app_storage_dispose(&store);
    assert(strcmp(loaded.host, "wrp.example:8080") == 0);
    assert(loaded.download[0] == '\0');
    assert(loaded.type == KYU_TYPE_PNG && loaded.quality == 40 && loaded.refresh == 0);

    kyu_stats_clear(&stats);
    assert(!kyu_stats_ready(&stats));
    kyu_stats_text(&stats, "Action", text, (int)sizeof(text));
    assert(strcmp(text, "-") == 0);
    kyu_stats_begin(&stats, "wrp.example", KYU_ACT_GO, "notes", &loaded, 320, 200);
    assert(!kyu_stats_ready(&stats));
    memset(&page, 0, sizeof(page));
    page.ok = 1;
    page.total_h = 900;
    page.kb = KYU_KB_PASSWORD;
    memcpy(page.landed, "http://landed", 14);
    memcpy(page.img, "/img/p", 7);
    kyu_stats_finish(&stats, "200", 1500, &page, "image/png", 40);
    assert(kyu_stats_ready(&stats));
    kyu_stats_text(&stats, "Action", text, (int)sizeof(text));
    assert(strcmp(text, "Go") == 0);
    kyu_stats_text(&stats, "Time", text, (int)sizeof(text));
    assert(strcmp(text, "1.5 s") == 0);
    kyu_stats_text(&stats, "Mode", text, (int)sizeof(text));
    assert(strcmp(text, "ISMAP") == 0);
    kyu_stats_text(&stats, "Slices", text, (int)sizeof(text));
    assert(strcmp(text, "Yes") == 0);
    kyu_stats_text(&stats, "Typing refresh", text, (int)sizeof(text));
    assert(strcmp(text, "Off") == 0);
    kyu_stats_text(&stats, "Focus", text, (int)sizeof(text));
    assert(strcmp(text, "Password") == 0);
    kyu_stats_text(&stats, "Page URL", text, (int)sizeof(text));
    assert(strcmp(text, "http://landed") == 0);
    kyu_stats_text(&stats, "Image size", text, (int)sizeof(text));
    assert(strcmp(text, "40B") == 0);
    kyu_stats_finish(&stats, "200", 1500, &page, "image/png", 65539);
    kyu_stats_text(&stats, "Image size", text, (int)sizeof(text));
    assert(strcmp(text, "64.00KB") == 0);
}

static void
test_keys_body(void)
{
    char body[KYU_KEYS_BODY_N];

    assert(!kyu_keys_allowed(KYU_KB_NONE));
    assert(kyu_keys_allowed(KYU_KB_TEXT));
    assert(kyu_keys_allowed(KYU_KB_PASSWORD));
    assert(kyu_keys_body(NULL, body, (int)sizeof(body)) != 0);
    assert(kyu_keys_body("", body, (int)sizeof(body)) != 0);
    assert(kyu_keys_body("a", body, (int)sizeof(body)) == 0);
    assert(strcmp(body, "k=a") == 0);
    assert(kyu_keys_body("hello world", body, (int)sizeof(body)) == 0);
    assert(strcmp(body, "k=hello%20world") == 0);
    assert(kyu_keys_body("a+b&c", body, (int)sizeof(body)) == 0);
    assert(strcmp(body, "k=a%2Bb%26c") == 0);
    assert(kyu_keys_body("\x08", body, (int)sizeof(body)) == 0);
    assert(strcmp(body, "k=%08") == 0);
    assert(kyu_keys_body("ab", body, 4) != 0);
}

static void
test_keys_echo(void)
{
    char line[16];
    char shown[80];

    line[0] = '\0';
    kyu_keys_echo(line, (int)sizeof(line), "ab", 0);
    assert(strcmp(line, "ab") == 0);
    kyu_keys_echo(line, (int)sizeof(line), "c", 0);
    assert(strcmp(line, "abc") == 0);
    kyu_keys_echo(line, (int)sizeof(line), "\x08", 0);
    assert(strcmp(line, "ab") == 0);
    kyu_keys_echo(line, (int)sizeof(line), "\x08\x08\x08", 0);
    assert(line[0] == '\0');
    kyu_keys_echo(line, (int)sizeof(line), "a\nb", 0);
    assert(strcmp(line, "ab") == 0);
    line[0] = '\0';
    kyu_keys_echo(line, (int)sizeof(line),
                  "a\x08"
                  "c",
                  0);
    assert(strcmp(line, "c") == 0);
    kyu_keys_echo(NULL, 8, "a", 0);
    kyu_keys_echo(line, 1, "z", 0);
    assert(strcmp(line, "c") == 0);
    line[0] = '\0';
    kyu_keys_echo(line, (int)sizeof(line), "secret", 1);
    assert(strcmp(line, "******") == 0);
    kyu_keys_echo(line, (int)sizeof(line), "\x08x", 1);
    assert(strcmp(line, "******") == 0);
    line[0] = '\0';
    kyu_keys_echo(line, 4, "abcd", 0);
    assert(strcmp(line, "bcd") == 0);

    kyu_keys_status("", 40, shown, (int)sizeof(shown));
    assert(shown[0] == '\0');
    kyu_keys_status(NULL, 40, shown, (int)sizeof(shown));
    assert(shown[0] == '\0');
    kyu_keys_status("hi", 40, shown, (int)sizeof(shown));
    assert(strcmp(shown, "Keyboard: hi") == 0);
    kyu_keys_status("hi", 10, shown, (int)sizeof(shown));
    assert(shown[0] == '\0');
    kyu_keys_status("hello", 14, shown, (int)sizeof(shown));
    assert(strcmp(shown, "Keyboard: ...o") == 0);
    kyu_keys_status("hello", 16, shown, (int)sizeof(shown));
    assert(strcmp(shown, "Keyboard: hello") == 0);
}

static void
test_keys_push(void)
{
    char line[8];

    line[0] = '\0';
    kyu_keys_push(line, (int)sizeof(line), "ab");
    assert(strcmp(line, "ab") == 0);
    kyu_keys_push(line, (int)sizeof(line), "\x08");
    assert(strcmp(line, "a") == 0);
    kyu_keys_push(line, (int)sizeof(line), "\x08\x08");
    assert(strcmp(line, "\x08") == 0);
    kyu_keys_push(line, (int)sizeof(line), "c");
    assert(strcmp(line, "\x08"
                        "c")
           == 0);
    line[0] = '\0';
    kyu_keys_push(line, 4, "abcd");
    assert(strcmp(line, "bcd") == 0);
    kyu_keys_push(NULL, 4, "a");
    kyu_keys_push(line, 4, NULL);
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
    if (strstr(line, "/dl/") != NULL) {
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
    for (i = 0; i < 2; i++) {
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

static void
test_http_and_download(void)
{
    CurlApi api;
    KyuHttpResult result;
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
    assert(kyu_page_query(query, (int)sizeof(query), "notes", NULL, 40, 20, "16n",
                          "ab8", "1.0", 75, 0)
           == 0);
    snprintf(url, sizeof(url), "http://127.0.0.1:%d/?%s", port, query);
    memset(&result, 0, sizeof(result));
    assert(kyu_http_exchange(&api, url, NULL, "image/x-ab8", test_pump, NULL, test_ca,
                             &result)
           == 0);
    assert(result.code == 302);
    assert(strstr(result.location, "/dl/abc") != NULL);
    kyu_http_result_free(&result);
    assert(!fs_exists("C:/DESKTOP/DOWNLOAD"));
    snprintf(url, sizeof(url), "http://127.0.0.1:%d/dl/abc", port);
    memset(&result, 0, sizeof(result));
    assert(kyu_http_exchange(&api, url, NULL, NULL, test_pump, NULL, test_ca, &result)
           == 0);
    assert(result.code == 200 && result.body_n == 8);
    kyu_disposition_name(result.disposition, saved_name, (int)sizeof(saved_name));
    assert(kyu_save_download((const unsigned char *)result.body, result.body_n, "",
                             saved_name, written, (int)sizeof(written))
           == 0);
    kyu_http_result_free(&result);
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
    test_keys_body();
    test_keys_echo();
    test_keys_push();
    test_http_and_download();
    puts("kyushiki tests passed");
    return 0;
}
