#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <sys/fsext.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>
#include <mgrxkeys.h>
#include "apps/picture/piccodec.h"
#include "net/curl_use.h"
#include "websocket_test.h"
#include "net/ftp.h"
#include "platform/ftp_net.h"
#include "platform/plat.h"
#include "platform/plat_memory.h"
#include "ui/finderui.h"
#include "shell/app.h"
#include "shell/connections.h"
#include "shell/menus.h"
#include "shell/prefs.h"
#include "shell/types.h"
#include "shell/window.h"

/* Emulate both a legacy module and a short extension while FTP owns curl. */
static int ws_export_mode;
void *__real_dxe_sym_sized(void *, const char *, unsigned long);
void *__wrap_dxe_sym_sized(void *, const char *, unsigned long);

void *
__wrap_dxe_sym_sized(void *image, const char *name, unsigned long bytes)
{
    static CurlWsApi short_table;

    if (strcmp(name, "_finder_curl_ws_api") == 0) {
        if (ws_export_mode == 1) return NULL;
        if (ws_export_mode == 2) return &short_table;
    }
    return __real_dxe_sym_sized(image, name, bytes);
}

static UiBox connection_button;
static const char *connection_label;
static const char *expect_login;
static int retry_prompts, retry_key, anonymous;
static int disconnect_key, disconnect_prompts;
static struct tm test_clock;

int __real_plat_local_now(int *, int *, int *, int *, int *, int *, int *);
int __wrap_plat_local_now(int *, int *, int *, int *, int *, int *, int *);
int __real_ui_confirm(const char *, const char *, const char *);
int __wrap_ui_confirm(const char *, const char *, const char *);
void __real_ui_draw_button(int, int, int, int, const char *, int, int);
void __wrap_ui_draw_button(int, int, int, int, const char *, int, int);

int
__wrap_plat_local_now(int *year, int *month, int *day, int *hour, int *min, int *sec,
                      int *hund)
{
    if (test_clock.tm_year == 0) {
        return __real_plat_local_now(year, month, day, hour, min, sec, hund);
    }
    if (year) *year = test_clock.tm_year + 1900;
    if (month) *month = test_clock.tm_mon + 1;
    if (day) *day = test_clock.tm_mday;
    if (hour) *hour = test_clock.tm_hour;
    if (min) *min = test_clock.tm_min;
    if (sec) *sec = test_clock.tm_sec;
    if (hund) *hund = 0;
    return 0;
}

static void
queue_login(const char *username, const char *input)
{
    expect_login = username;
    while (*input) {
        GrEventParEnqueue(GREV_KEY, *input++, GRKEY_KEYCODE, 0, 0);
    }
    GrEventParEnqueue(GREV_KEY, GrKey_Return, GRKEY_KEYCODE, 0, 0);
}

int
__wrap_ui_confirm(const char *msg, const char *cancel, const char *accept)
{
    if (!strcmp(accept, "Retry")) {
        int result;

        assert(!strcmp(msg, ftp_error(FTP_ERR_LOGIN)) && !strcmp(cancel, "Cancel"));
        assert(!expect_login && !app_connections_active_count());
        retry_prompts++;
        GrEventParEnqueue(GREV_KEY, retry_key, GRKEY_KEYCODE, 0, 0);
        retry_key = GrKey_Escape;
        result = __real_ui_confirm(msg, cancel, accept);
        if (result == 2 && !anonymous) {
            queue_login("finder", "fixture");
        }
        return result;
    }
    assert(strcmp(msg, "Disconnect from Local test?") == 0);
    assert(strcmp(cancel, "Cancel") == 0 && strcmp(accept, "Disconnect") == 0);
    disconnect_prompts++;
    GrEventParEnqueue(GREV_KEY, disconnect_key, GRKEY_KEYCODE, 0, 0);
    return __real_ui_confirm(msg, cancel, accept);
}

void
__wrap_ui_draw_button(int x, int y, int w, int h, const char *label, int pressed,
                      int is_default)
{
    if (expect_login && strcmp(label, "Login") == 0) {
        UiDialog *d = &ui_get()->dialog;

        assert(d->has_field == 2 && !d->edit.focused && !d->edit.masked);
        assert(strcmp(d->field, expect_login) == 0);
        assert(d->edit.sel_a == 0 && d->edit.sel_b == (int)strlen(expect_login));
        expect_login = NULL;
    }
    if (strcmp(label, "Connect") == 0 || strcmp(label, "Disconnect") == 0) {
        connection_label = label;
        connection_button = (UiBox){.x = x, .y = y, .w = w, .h = h};
    }
    __real_ui_draw_button(x, y, w, h, label, pressed, is_default);
}

static void
manager_key(int key)
{
    GrEvent ev = {.type = GREV_KEY, .p1 = key, .p2 = GRKEY_KEYCODE};

    ui_dispatch(&ev);
}

static void
check_manager_button(UiWindow *manager, const char *label)
{
    connection_label = NULL;
    manager->draw_content(manager);
    if (!connection_label || strcmp(connection_label, label) != 0) {
        printf("Expected %s, saw %s\n", label,
               connection_label ? connection_label : "no connection button");
        fflush(stdout);
    }
    assert(connection_label && strcmp(connection_label, label) == 0);
}

static void
test_connection_manager(unsigned long id)
{
    GrEvent click = {.type = GREV_MOUSE, .p1 = GRMOUSE_LB_PRESSED};
    UiState *ui;
    UiWindow *manager;
    ConnectionProfile profile;
    int special, manager_idx, folder_idx;

    assert(finder_set_mode(640, 480));
    prefs_load();
    finder_init_input();
    finder_restore_gfx();
    assert(ui_init());
    app_init();
    assert(connection_profile_count() > 1);
    profile = *connection_profile_find(id);
    strcpy(profile.user, "saved");
    assert(connection_profile_save(&profile) == 0);
    menus_init();
    ui = ui_get();
    for (special = 0; special < ui->nmenus; special++) {
        if (strcmp(ui->menus[special].title, "Special") == 0) break;
    }
    assert(special < ui->nmenus && ui->menus[special].nitems > 0);
    assert(ui->menus[special].items[0].command == CMD_MANAGE_CONNECTIONS);
    ui_menu_open(special);
    manager_key(GrKey_Home);
    manager_key(GrKey_Return);
    manager_idx = ui_window_front();
    assert(manager_idx >= 0);
    manager = &ui->windows[manager_idx];
    assert(strcmp(manager->title, "Manage Connections") == 0);
    check_manager_button(manager, "Connect");
    expect_login = "saved";
    GrEventParEnqueue(GREV_KEY, GrKey_Escape, GRKEY_KEYCODE, 0, 0);
    manager_key(GrKey_Return);
    assert(!expect_login && !app_connection_session(id)
           && ui_window_front() == manager_idx);
    check_manager_button(manager, "Connect");

    retry_key = GrKey_Escape;
    queue_login("saved", "wrong");
    manager_key(GrKey_Return);
    assert(retry_prompts == 1 && !app_connection_session(id));
    check_manager_button(manager, "Connect");

    GrEventParEnqueue(GREV_KEY, GrKey_BackTab, GRKEY_KEYCODE, 0, 0);
    retry_key = GrKey_Return;
    queue_login("saved", "finder\twrong");
    manager_key(GrKey_Return);
    assert(retry_prompts == 2);
    assert(!expect_login && !strcmp(connection_profile_find(id)->user, "saved"));
    folder_idx = ui_window_front();
    assert(folder_idx >= 0 && ui_get()->windows[folder_idx].kind == UI_WK_FOLDER);
    assert(app_connection_session(id) && disconnect_prompts == 0);

    ui_window_raise(manager_idx);
    check_manager_button(manager, "Disconnect");
    manager_key(GrKey_Down);
    check_manager_button(manager, "Connect");
    manager_key(GrKey_Up);
    check_manager_button(manager, "Disconnect");
    disconnect_key = GrKey_Escape;
    manager_key(GrKey_Return);
    assert(disconnect_prompts == 1 && app_connection_session(id));
    assert(ui_get()->windows[folder_idx].in_use && ui_window_front() == manager_idx);
    check_manager_button(manager, "Disconnect");

    disconnect_key = GrKey_Return;
    click.p2 = connection_button.x + connection_button.w / 2;
    click.p3 = connection_button.y + connection_button.h / 2;
    ui_dispatch(&click);
    assert(disconnect_prompts == 1);
    click.p1 = GRMOUSE_LB_RELEASED;
    ui_dispatch(&click);
    assert(disconnect_prompts == 2 && !app_connection_session(id));
    assert(!ui_get()->windows[folder_idx].in_use && ui_window_front() == manager_idx);
    assert(connection_profile_find(id));
    check_manager_button(manager, "Connect");

    /* The fixture rejects anonymous access. Retry once without credentials. */
    profile.user[0] = 0;
    assert(connection_profile_save(&profile) == 0);
    anonymous = FINDER_TRUE;
    retry_key = GrKey_Return;
    manager_key(GrKey_Return);
    assert(retry_prompts == 4 && !app_connection_session(id));
    check_manager_button(manager, "Connect");

    ui_shutdown();
    GrEventUnInit();
    GrSetMode(GR_default_text);
    puts("FTP MANAGER OK");
}

static const FolderRecord *
find_entry(const FolderListing *listing, const char *name)
{
    int i;

    for (i = 0; i < listing->n; i++) {
        if (strcmp(listing->ents[i].label, name) == 0) return &listing->ents[i];
    }
    return NULL;
}

static void
check(int err)
{
    if (err) {
        fprintf(stdout, "FTP error %d: %s\n", err, ftp_error(err));
        fflush(stdout);
        assert(err == 0);
    }
}

static int
cancel(void *context)
{
    (void)context;
    return 1;
}

static void
check_no_alarm(void)
{
    struct itimerval timer;

    assert(setitimer(ITIMER_REAL, NULL, &timer) == 0);
    if (timer.it_value.tv_sec || timer.it_value.tv_usec) {
        printf("FTP left a DOS alarm armed: %ld seconds, %ld usec\n",
               (long)timer.it_value.tv_sec, (long)timer.it_value.tv_usec);
        fflush(stdout);
    }
    assert(timer.it_value.tv_sec == 0 && timer.it_value.tv_usec == 0);
}

static void
record_command(void *ctx, const char *verb)
{
    unsigned *seen;

    seen = ctx;
    assert(strlen(verb) <= 4
           && strspn(verb, "ABCDEFGHIJKLMNOPQRSTUVWXYZ") == strlen(verb));
    if (strcmp(verb, "AUTH") == 0) {
        *seen |= 1;
    }
    if (strcmp(verb, "USER") == 0) {
        *seen |= 2;
    }
    if (strcmp(verb, "PASS") == 0) {
        *seen |= 4;
    }
    if (strcmp(verb, "LIST") == 0) {
        *seen |= 8;
    }
}

/* Count DOS descriptor callbacks, including sockets pending Watt-32's
 * delayed close. They must be gone before its module is unloaded. */
static int
descriptor_hooks(void)
{
    int fd, count, limit;

    count = 0;
    limit = getdtablesize();
    for (fd = 0; fd < limit; fd++) {
        if (__FSEXT_get_function(fd) != NULL) {
            count++;
        }
    }
    return count;
}

/* Keep the codec reference and decoded image alive until shutdown,
 * as a Finder picture window does after opening an FTP download. */
static unsigned char *
open_ftp_picture(FtpSession *session)
{
    const PicCodec *codec;
    unsigned char bmp[58], *rgba;
    FILE *file;
    int w, h;

    file = fopen("FTPIMG.BMP", "w+b");
    assert(file != NULL);
    check(ftp_transfer(session, "/fixture.bmp", file, 0, sizeof(bmp), "C:/FTPIMG.BMP",
                       NULL));
    rewind(file);
    assert(fread(bmp, 1, sizeof(bmp), file) == sizeof(bmp));
    assert(fclose(file) == 0);

    assert(pic_codec_acquire(PIC_FMT_BMP, &codec) == 0);
    assert(codec->decode(bmp, sizeof(bmp), PIC_FMT_BMP, &w, &h, &rgba, NULL) == 0);
    assert(w == 1 && h == 1 && rgba[0] == 255 && rgba[3] == 255);
    return rgba;
}

static void
test_module_lifetime(void)
{
    ConnectionProfile profile;
    FolderListing listing;
    NetworkInfo info;
    FtpSession *first, *second;
    unsigned long baseline, network, both;
    unsigned char *rgba;
    int held, err, hooks_before;

    memset(&profile, 0, sizeof(profile));
    memset(&listing, 0, sizeof(listing));
    strcpy(profile.type, CONNECTION_TYPE_FTP);
    strcpy(profile.host, "ftp-test.invalid");
    strcpy(profile.user, "finder");
    profile.port = 21211;
    baseline = plat_block_direct_bytes();
    hooks_before = descriptor_hooks();
    held = 0;
    plat_log_open("NETDXE.LOG");

    assert(rename("C:/MODULES/CURL.DXE", "C:/MODULES/CURL.BAK") == 0);
    assert(network_info_read(&info, &held) == NULL && held);
    network = plat_block_direct_bytes();
    assert(network > baseline);
    err = ftp_open(&profile, "fixture", &first);
    assert(err == FTP_ERR_CURL_MODULE && first == NULL);
    assert(strstr(ftp_error(err), "CURL.DXE") != NULL);
    assert(plat_block_direct_bytes() == network);
    assert(rename("C:/MODULES/CURL.BAK", "C:/MODULES/CURL.DXE") == 0);

    check(ftp_open(&profile, "fixture", &first));
    both = plat_block_direct_bytes();
    assert(both > network);
    check(ftp_open(&profile, "fixture", &second));
    assert(plat_block_direct_bytes() == both);
    ftp_close(first);
    assert(plat_block_direct_bytes() == both);
    check(ftp_list(second, "/", &listing, NULL, NULL));
    ftp_close(second);
    assert(plat_block_direct_bytes() == network);

    ftp_network_release();
    held = 0;
    assert(plat_block_direct_bytes() == baseline);
    assert(rename("C:/MODULES/NETWORK.DXE", "C:/MODULES/NET.BAK") == 0);
    assert(network_info_read(&info, &held) != NULL && !held);
    err = ftp_open(&profile, "fixture", &first);
    assert(err == FTP_ERR_NETWORK_MODULE && first == NULL);
    assert(strstr(ftp_error(err), "NETWORK.DXE") != NULL);
    assert(plat_block_direct_bytes() == baseline);
    assert(rename("C:/MODULES/NET.BAK", "C:/MODULES/NETWORK.DXE") == 0);

    check(ftp_open(&profile, "fixture", &first));
    assert(plat_block_direct_bytes() == both);
    assert(network_info_read(&info, &held) == NULL && held);
    ftp_network_release();
    assert(plat_block_direct_bytes() == both);
    check(ftp_list(first, "/", &listing, NULL, NULL));
    rgba = open_ftp_picture(first);
    assert(plat_block_direct_bytes() > both);
    pic_rgba_free(rgba);
    pic_codec_release(PIC_FMT_BMP);
    assert(unlink("FTPIMG.BMP") == 0);
    fs_listing_clear(&listing);
    ftp_close(first);
    assert(plat_block_direct_bytes() == baseline);
    if (descriptor_hooks() != hooks_before) {
        printf("DOS descriptor callbacks still registered after NETWORK.DXE unload\n");
        fflush(stdout);
        assert(descriptor_hooks() == hooks_before);
    }
    plat_log_close();
}

static void
check_timezone_https(const CurlApi *curl, CURLcode expected)
{
    CURL *easy;
    CURLcode result;

    easy = curl->easy_init();
    assert(easy != NULL);
    assert(curl->easy_setopt(easy, CURLOPT_URL, "https://10.0.2.2:21212/") == CURLE_OK);
    assert(curl->easy_setopt(easy, CURLOPT_NOBODY, 1L) == CURLE_OK);
    assert(curl->easy_setopt(easy, CURLOPT_TIMEOUT, 10L) == CURLE_OK);
    assert(curl->easy_setopt(easy, CURLOPT_SSL_VERIFYPEER, 1L) == CURLE_OK);
    assert(curl->easy_setopt(easy, CURLOPT_SSL_VERIFYHOST, 2L) == CURLE_OK);
    assert(curl->easy_setopt(easy, CURLOPT_CAINFO, "C:/TZCERT.PEM") == CURLE_OK);
    result = curl->easy_perform(easy);
    curl->easy_cleanup(easy);
    if (result != expected) {
        printf("HTTPS with test clock: expected %d, got %d (%s)\n", expected, result,
               curl->easy_strerror(result));
        fflush(stdout);
        assert(result == expected);
    }
}

static void
test_timezone_https(void)
{
    const CurlApi *curl;
    FinderPrefs p;
    time_t stamp;
    struct tm utc;
    PlatTimeZone zone;

    zone = plat_timezone_find("+02:00");
    prefs_load();
    assert(prefs_get_timezone() == zone);

    test_clock = (struct tm){.tm_year = 126, .tm_mon = 0, .tm_mday = 14, .tm_hour = 14};
    assert(plat_utc_now(zone, &stamp) == 0);
    assert(gmtime_r(&stamp, &utc) != NULL && utc.tm_hour == 12);

    /* The fixture is valid only from 12:00 to 12:30 UTC on this July date. */
    test_clock.tm_mon = 6;
    test_clock.tm_min = 15;
    assert(plat_utc_now(zone, &stamp) == 0);
    assert(gmtime_r(&stamp, &utc) != NULL && utc.tm_hour == 12 && utc.tm_min == 15);
    check(finder_curl_acquire(&curl));
    check_timezone_https(curl, CURLE_OK);
    prefs_get(&p);
    p.timezone = plat_timezone_find("+01:00");
    prefs_set(&p);
    check_timezone_https(curl, CURLE_PEER_FAILED_VERIFICATION);
    p.timezone = zone;
    prefs_set(&p);
    test_clock.tm_hour = 13;
    check_timezone_https(curl, CURLE_PEER_FAILED_VERIFICATION);
    test_clock.tm_hour = 14;
    check_timezone_https(curl, CURLE_OK);
    finder_curl_release();
    test_clock.tm_year = 0;
}

int
main(int argc, char **argv)
{
    ConnectionProfile p, other;
    FolderListing listing;
    FtpSession *session;
    const FolderRecord *entry;
    FsHooks hooks;
    char long_name[FS_NAME_N], remote[FTP_FILE_PATH_N];
    char contents[21];
    FILE *file;
    unsigned long id, size;
    time_t modified;
    const struct tm *date;
    unsigned commands;
    const char *type, *network_status, *mode, *certificate;
    int plain, refused, skip, err, network_held;
    NetworkInfo info;

    network_held = 0;
    plat_set_exe(argv[0]);
    assert(plat_init() == 0);
    if (argc == 2 && strcmp(argv[1], "websocket") == 0) {
        unsigned long baseline = plat_block_direct_bytes(), held;

        memset(&p, 0, sizeof(p));
        strcpy(p.type, CONNECTION_TYPE_FTP);
        strcpy(p.host, "ftp-test.invalid");
        strcpy(p.user, "finder");
        p.port = 21211;
        check(ftp_open(&p, "fixture", &session));
        held = plat_block_direct_bytes();
        ws_export_mode = 1;
        assert(!finder_curl_websocket());
        ws_export_mode = 2;
        assert(!finder_curl_websocket());
        ws_export_mode = 0;
        test_websocket("10.0.2.2", "ftp-test.invalid", 21213, 21214, "C:/CACERT.PEM");
        assert(plat_block_direct_bytes() == held);
        printf("Shared module pages: %lu bytes\n", held - baseline);
        ftp_close(session);
        assert(plat_block_direct_bytes() == baseline && !finder_curl_websocket());
        puts("WEBSOCKET OK");
        return 0;
    }
    if (argc == 2 && strcmp(argv[1], "timezone") == 0) {
        test_timezone_https();
        puts("TIMEZONE HTTPS OK");
        return 0;
    }
    if (argc == 2 && strcmp(argv[1], "modules") == 0) {
        test_module_lifetime();
        puts("NETWORK MODULES OK");
        return 0;
    }
    if (argc == 2 && strcmp(argv[1], "offline") == 0) {
        network_status = network_info_read(&info, &network_held);
        assert(network_status
               && strcmp(network_status, "No DOS packet driver found.") == 0);
        assert(!info.mac[0] && !info.address[0] && info.dns_count == 0);
        assert(ftp_network_probe() == FTP_ERR_NETWORK);
        assert(connection_profiles_load() == 0);
        assert(connection_profile_count() == 1);
        memset(&p, 0, sizeof(p));
        p = *connection_profile_at(0);
        strcpy(p.name, "Edited offline");
        assert(connection_profile_save(&p) == 0);
        assert(!p.skip_certificate);
        assert(!p.certificate[0]);
        assert(ftp_open(&p, "fixture", &session) == FTP_ERR_NETWORK);
        puts("OFFLINE OK");
        return 0;
    }
    if (argc == 2 && strcmp(argv[1], "network") == 0) {
        plat_log_open("NETINFO.LOG");
        assert(network_info_read(&info, &network_held) == NULL);
        assert(strlen(info.mac) == 17 && info.address[0] && info.mask[0]);
        assert(info.gateway[0] && info.dns_count > 0 && info.dns[0][0]);
        assert(network_info_read(&info, &network_held) == NULL);
        plat_log_close();
        puts("NETWORK DHCP OK");
        return 0;
    }
    if (argc == 2 && strcmp(argv[1], "netstatic") == 0) {
        assert(network_info_read(&info, &network_held) == NULL);
        assert(strlen(info.mac) == 17);
        assert(strcmp(info.address, "10.0.2.50") == 0);
        assert(strcmp(info.mask, "255.255.255.0") == 0);
        assert(strcmp(info.gateway, "10.0.2.2") == 0);
        assert(info.dns_count == 2);
        assert(strcmp(info.dns[0], "10.0.2.3") == 0);
        assert(strcmp(info.dns[1], "10.0.2.4") == 0);
        puts("NETWORK STATIC OK");
        return 0;
    }
    memset(&p, 0, sizeof(p));
    memset(&listing, 0, sizeof(listing));
    memset(&hooks, 0, sizeof(hooks));
    mode = argc == 2 ? argv[1] : "";
    plain = strcmp(mode, "plain") == 0;
    refused = strcmp(mode, "refused") == 0 || strcmp(mode, "skiprefused") == 0;
    skip = strcmp(mode, "skipcert") == 0 || strcmp(mode, "skiprefused") == 0;
    certificate = "";
    if (strcmp(mode, "customcert") == 0 || strcmp(mode, "wronghost") == 0) {
        certificate = "C:/CUSTOM.PEM";
    }
    if (skip || strcmp(mode, "missingcert") == 0) {
        certificate = "C:/MISSING.PEM";
    }
    type = plain ? CONNECTION_TYPE_FTP : CONNECTION_TYPE_FTPS;
    strcpy(p.type, type);
    strcpy(p.name, "Local test");
    strcpy(p.host, plain || skip || strcmp(mode, "wronghost") == 0 ? "ftp-test.invalid"
                                                                   : "10.0.2.2");
    strcpy(p.folder, "/Sub dir");
    strcpy(p.user, "finder");
    strcpy(p.certificate, certificate);
    p.port = plain || refused ? 21211 : 21210;
    p.skip_certificate = skip;
    assert(connection_profiles_load() == 0);
    if (connection_profile_count() != 0) {
        p.id = connection_profile_at(0)->id;
    }
    assert(connection_profile_save(&p) == 0);
    assert(connection_profiles_load() == 0);
    id = connection_profile_at(0)->id;
    assert(p.id == 0 || p.id == id);
    p = *connection_profile_find(id);
    assert(strcmp(p.type, type) == 0);
    assert(p.skip_certificate == skip);
    assert(strcmp(p.certificate, certificate) == 0);
    if (strcmp(mode, "customcert") == 0) {
        other = p;
        other.id = 0;
        strcpy(other.name, "Other server");
        strcpy(other.certificate, "C:/Certificate Files/Other CA.pem");
        assert(connection_profile_save(&other) == 0);
        assert(connection_profiles_load() == 0);
        assert(connection_profile_count() == 2);
        assert(strcmp(connection_profile_find(id)->certificate, certificate) == 0);
        assert(strcmp(connection_profile_at(1)->certificate, other.certificate) == 0);
    }

    if (argc == 2 && strcmp(argv[1], "online") == 0) {
        assert(network_info_read(&info, &network_held) == NULL);
        ftp_network_release();
    }
    check(ftp_network_probe());
    if (strcmp(mode, "customcert") == 0 || strcmp(mode, "missingcert") == 0) {
        plat_log_open("FTPSCERT.LOG");
    }
    err = ftp_open(&p, "fixture", &session);
    plat_log_close();
    if (strcmp(mode, "missingcert") == 0) {
        assert(err == FTP_ERR_CUSTOM_CA && session == NULL);
        puts("MISSING CERT OK");
        return 0;
    }
    check(err);
    if (refused) {
        err = ftp_list(session, p.folder, &listing, NULL, NULL);
        assert(err && strstr(ftp_error(err), "Requested SSL level failed"));
        ftp_close(session);
        assert(strstr(ftp_error(err), "Requested SSL level failed"));
        puts("TLS REFUSAL OK");
        return 0;
    }
    if (argc == 2 && strcmp(argv[1], "noentropy") == 0) {
        plat_log_open("FTPSRAND.LOG");
        err = ftp_list(session, p.folder, &listing, NULL, NULL);
        plat_log_close();
        assert(err && strcmp(ftp_error(err), "SSL connect error") == 0);
        ftp_close(session);
        puts("NO TLS ENTROPY OK");
        return 0;
    }
    if (argc == 2 && strcmp(argv[1], "wrongca") == 0) {
        err = ftp_list(session, p.folder, &listing, NULL, NULL);
        assert(err != 0 && strstr(ftp_error(err), "certificate"));
        ftp_close(session);
        puts("WRONG CA OK");
        return 0;
    }
    if (strcmp(mode, "wronghost") == 0) {
        err = ftp_list(session, p.folder, &listing, NULL, NULL);
        assert(err && strstr(ftp_error(err), "certificate"));
        ftp_close(session);
        puts("WRONG HOST OK");
        return 0;
    }
    commands = 0;
    hooks.ctx = &commands;
    check_no_alarm();
    check(ftp_list(session, "/", &listing, &hooks, record_command));
    check_no_alarm();
    assert(commands == (plain ? 14u : 15u));
    if (skip || certificate[0]) {
        fs_listing_clear(&listing);
        ftp_close(session);
        puts(skip ? "SKIP CERT OK" : "CUSTOM CERT OK");
        return 0;
    }
    entry = find_entry(&listing, "Sub dir");
    assert(entry && (entry->attr & FS_ATTR_DIR));
    check(ftp_list(session, p.folder, &listing, NULL, NULL));
    memset(long_name, 'F', 251);
    strcpy(long_name + 251, ".bin");
    entry = find_entry(&listing, long_name);
    assert(entry && entry->size == 21);
    assert(entry->mtime && (entry->attr & FS_ATTR_DATE_ONLY));
    modified = (time_t)entry->mtime;
    date = localtime(&modified);
    assert(date && date->tm_year == 120 && date->tm_mon == 1 && date->tm_mday == 12);
    check(ftp_child_path(remote, sizeof(remote), p.folder, entry->label));
    file = fopen("LONG.BIN", "w+b");
    assert(file != NULL);
    check(ftp_transfer(session, remote, file, 0, entry->size, "LONG.BIN", NULL));
    rewind(file);
    assert(fread(contents, 1, sizeof(contents), file) == sizeof(contents));
    assert(memcmp(contents, "Long remote filename\n", sizeof(contents)) == 0);
    assert(fclose(file) == 0);
    entry = find_entry(&listing, "probe #.bin");
    assert(entry && !(entry->attr & FS_ATTR_DIR));
    assert(entry->mtime && !(entry->attr & FS_ATTR_DATE_ONLY));
    size = entry->size;

    file = fopen("DOWN.BIN", "wb");
    assert(file != NULL);
    check(
        ftp_transfer(session, "/Sub dir/probe #.bin", file, 0, size, "DOWN.BIN", NULL));
    assert(fclose(file) == 0);
    file = fopen("DOWN.BIN", "rb");
    assert(file != NULL);
    check(
        ftp_transfer(session, "/Sub dir/upload.bin", file, 1, size, "DOWN.BIN", NULL));
    assert(fclose(file) == 0);
    check(ftp_rename(session, "/Sub dir/upload.bin", "/Sub dir/renamed.bin"));
    check(ftp_list(session, p.folder, &listing, NULL, NULL));
    assert(find_entry(&listing, "renamed.bin") != NULL);
    check(ftp_child_path(remote, sizeof(remote), "/", long_name));
    file = fopen("DOWN.BIN", "rb");
    assert(file != NULL);
    check(ftp_transfer(session, "/UPTEMP.TMP", file, 1, size, "DOWN.BIN", NULL));
    assert(fclose(file) == 0);
    check(ftp_rename(session, "/UPTEMP.TMP", remote));
    check(ftp_list(session, "/", &listing, NULL, NULL));
    entry = find_entry(&listing, long_name);
    assert(entry && entry->size == size);
    check(ftp_delete(session, remote, 0));
    check(ftp_mkdir(session, "/Sub dir/clipboard empty"));
    check(ftp_list(session, p.folder, &listing, NULL, NULL));
    entry = find_entry(&listing, "clipboard empty");
    assert(entry && (entry->attr & FS_ATTR_DIR));
    check(ftp_delete(session, "/Sub dir/clipboard empty", 1));
    check(ftp_delete(session, "/Sub dir/empty", 1));
    check(ftp_delete(session, "/Sub dir/remove.bin", 0));
    hooks.pump = cancel;
    assert(ftp_list(session, p.folder, &listing, &hooks, record_command)
           == FS_ERR_CANCEL);
    check_no_alarm();
    fs_listing_clear(&listing);
    ftp_close(session);
    if (plain) test_connection_manager(id);
    puts(plain ? "PLAIN FTP OK" : "FTPS OK");
    return 0;
}
