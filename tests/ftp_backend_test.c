#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <sys/time.h>
#include <time.h>
#include "net/ftp.h"
#include "platform/ftp_net.h"
#include "platform/plat.h"

static const FolderRecord *
find_entry(const FolderListing *listing, const char *name)
{
    int i;

    for (i = 0; i < listing->n; i++)
        if (strcmp(listing->ents[i].label, name) == 0)
            return &listing->ents[i];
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
    assert(strlen(verb) <= 4 && strspn(verb, "ABCDEFGHIJKLMNOPQRSTUVWXYZ") == strlen(verb));
    if (strcmp(verb, "AUTH") == 0) *seen |= 1;
    if (strcmp(verb, "USER") == 0) *seen |= 2;
    if (strcmp(verb, "PASS") == 0) *seen |= 4;
    if (strcmp(verb, "LIST") == 0) *seen |= 8;
}

int
main(int argc, char **argv)
{
    ConnectionProfile p;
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
    const char *type, *network_status;
    int plain, refused, err;
    NetworkInfo info;

    plat_set_exe(argv[0]);
    assert(plat_init() == 0);
    if (argc == 2 && strcmp(argv[1], "offline") == 0) {
        network_status = network_info_read(&info);
        assert(network_status && strcmp(network_status, "No DOS packet driver found.") == 0);
        assert(!info.mac[0] && !info.address[0] && info.dns_count == 0);
        assert(ftp_network_probe() == FTP_ERR_NETWORK);
        assert(connection_profiles_load() == 0);
        assert(connection_profile_count() == 1);
        memset(&p, 0, sizeof(p));
        p = *connection_profile_at(0);
        strcpy(p.name, "Edited offline");
        assert(connection_profile_save(&p) == 0);
        assert(ftp_open(&p, "fixture", &session) == FTP_ERR_NETWORK);
        puts("OFFLINE OK");
        return 0;
    }
    if (argc == 2 && strcmp(argv[1], "network") == 0) {
        plat_log_open("NETINFO.LOG");
        assert(network_info_read(&info) == NULL);
        assert(strlen(info.mac) == 17 && info.address[0] && info.mask[0]);
        assert(info.gateway[0] && info.dns_count > 0 && info.dns[0][0]);
        assert(network_info_read(&info) == NULL);
        plat_log_close();
        puts("NETWORK DHCP OK");
        return 0;
    }
    if (argc == 2 && strcmp(argv[1], "netstatic") == 0) {
        assert(network_info_read(&info) == NULL);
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
    plain = argc == 2 && strcmp(argv[1], "plain") == 0;
    refused = argc == 2 && strcmp(argv[1], "refused") == 0;
    type = plain ? CONNECTION_TYPE_FTP : CONNECTION_TYPE_FTPS;
    strcpy(p.type, type);
    strcpy(p.name, "Local test");
    strcpy(p.host, plain ? "ftp-test.invalid" : "10.0.2.2");
    strcpy(p.folder, "/Sub dir");
    strcpy(p.user, "finder");
    p.port = plain || refused ? 21211 : 21210;
    assert(connection_profiles_load() == 0);
    if (connection_profile_count() != 0)
        p.id = connection_profile_at(0)->id;
    assert(connection_profile_save(&p) == 0);
    assert(connection_profiles_load() == 0);
    id = connection_profile_at(0)->id;
    assert(p.id == 0 || p.id == id);
    p = *connection_profile_find(id);
    assert(strcmp(p.type, type) == 0);

    if (argc == 2 && strcmp(argv[1], "online") == 0)
        assert(network_info_read(&info) == NULL);
    check(ftp_network_probe());
    check(ftp_open(&p, "fixture", &session));
    if (refused) {
        err = ftp_list(session, p.folder, &listing, NULL, NULL);
        assert(err && strstr(ftp_error(err), "Requested SSL level failed"));
        ftp_close(session);
        puts("TLS REFUSAL OK");
        return 0;
    }
    if (argc == 2 && strcmp(argv[1], "noentropy") == 0) {
        err = ftp_list(session, p.folder, &listing, NULL, NULL);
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
    commands = 0;
    hooks.ctx = &commands;
    check_no_alarm();
    check(ftp_list(session, "/", &listing, &hooks, record_command));
    check_no_alarm();
    assert(commands == (plain ? 14u : 15u));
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
    check(ftp_transfer(session, "/Sub dir/probe #.bin", file, 0, size, "DOWN.BIN", NULL));
    assert(fclose(file) == 0);
    file = fopen("DOWN.BIN", "rb");
    assert(file != NULL);
    check(ftp_transfer(session, "/Sub dir/upload.bin", file, 1, size, "DOWN.BIN", NULL));
    assert(fclose(file) == 0);
    check(ftp_rename(session, "/Sub dir/upload.bin", "/Sub dir/renamed.bin"));
    check(ftp_list(session, p.folder, &listing, NULL, NULL));
    assert(find_entry(&listing, "renamed.bin") != NULL);
    check(ftp_delete(session, "/Sub dir/empty", 1));
    check(ftp_delete(session, "/Sub dir/remove.bin", 0));
    hooks.pump = cancel;
    assert(ftp_list(session, p.folder, &listing, &hooks, record_command) == FS_ERR_CANCEL);
    check_no_alarm();
    fs_listing_clear(&listing);
    ftp_close(session);
    puts(plain ? "PLAIN FTP OK" : "FTPS OK");
    return 0;
}
