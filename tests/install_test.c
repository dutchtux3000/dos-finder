#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "fs/fs.h"
#include "install/install.h"
#include "platform/plat.h"

#ifndef O_BINARY
#define O_BINARY 0
#endif

static int g_fail;
static char g_root[256];

static void
expect(int cond, const char *msg)
{
    if (!cond) {
        fprintf(stderr, "FAIL %s\n", msg);
        g_fail++;
    }
}

static void
mkdir_p(const char *path)
{
    char tmp[512];
    int i, len;

    strncpy(tmp, path, sizeof(tmp) - 1);
    tmp[sizeof(tmp) - 1] = '\0';
    len = (int)strlen(tmp);
    for (i = 1; i < len; i++) {
        if (tmp[i] == '/') {
            tmp[i] = '\0';
            mkdir(tmp, 0755);
            tmp[i] = '/';
        }
    }
    mkdir(tmp, 0755);
}

static int
write_logical(const char *logical, const char *bytes, int n)
{
    char host[PLAT_PATH_N];
    int fd, off, w;

    if (plat_host_path(logical, host, (int)sizeof(host)) != 0) {
        return -1;
    }
    fd = open(host, O_WRONLY | O_CREAT | O_TRUNC | O_BINARY, 0644);
    if (fd < 0) {
        return -1;
    }
    off = 0;
    while (off < n) {
        w = (int)write(fd, bytes + off, (size_t)(n - off));
        if (w <= 0) {
            close(fd);
            return -1;
        }
        off += w;
    }
    close(fd);
    return 0;
}

static int
read_logical(const char *logical, char *buf, int n, int *got)
{
    char host[PLAT_PATH_N];
    int fd, r;

    if (plat_host_path(logical, host, (int)sizeof(host)) != 0) {
        return -1;
    }
    fd = open(host, O_RDONLY | O_BINARY);
    if (fd < 0) {
        return -1;
    }
    r = (int)read(fd, buf, (size_t)n);
    close(fd);
    if (r < 0) {
        return -1;
    }
    *got = r;
    return 0;
}

static void
expect_file(const char *logical, const char *bytes, int n, const char *msg)
{
    char buf[64];
    int got;

    got = -1;
    expect(n < (int)sizeof(buf)
               && read_logical(logical, buf, (int)sizeof(buf), &got) == 0 && got == n
               && memcmp(buf, bytes, (size_t)n) == 0,
           msg);
}

static int
has_name(const char *dir, const char *name)
{
    FolderEntry ents[32];
    int n, i, e;

    n = 0;
    e = fs_list_dir(dir, ents, 32, &n);
    if (e != 0 && e != FS_ERR_TOOMANY) {
        return 0;
    }
    for (i = 0; i < n; i++) {
        if (plat_pathcasecmp(ents[i].label, name) == 0) {
            return 1;
        }
    }
    return 0;
}

static int
cancel_pump(void *ctx)
{
    (void)ctx;
    return 1;
}

static void
cancel_discover(void *ctx, const char *title, const char *path, unsigned long nfiles,
                unsigned long ndirs)
{
    (void)ctx;
    (void)title;
    (void)path;
    (void)nfiles;
    (void)ndirs;
}

struct copy_progress {
    int begins, ends;
    unsigned long done, total, items;
};

static void
record_copy_begin(void *ctx, const char *title, unsigned long total)
{
    struct copy_progress *progress = ctx;

    (void)title;
    progress->begins++;
    progress->total = total;
}

static void
record_copy_update(void *ctx, const char *src, const char *dest, unsigned long done,
                   unsigned long total, unsigned long n_done, unsigned long n_total)
{
    struct copy_progress *progress = ctx;

    (void)src;
    (void)dest;
    expect(total == progress->total && done >= progress->done,
           "copy uses a continuous byte total");
    expect(n_total == 9, "copy counts six files and the three MODULES entries");
    progress->done = done;
    progress->items = n_done;
}

static void
record_copy_end(void *ctx)
{
    struct copy_progress *progress = ctx;

    progress->ends++;
}

static int
decline_existing(const char *dest)
{
    expect(strcmp(dest, "F:/MYFIND/NESTED") == 0,
           "confirmation receives normalized destination");
    return 0;
}

static void
cleanup(void)
{
    char cmd[320];

    if (g_root[0] == '\0') {
        return;
    }
    sprintf(cmd, "rm -rf '%s'", g_root);
    system(cmd);
}

int
main(void)
{
    char paths[INSTALL_MAX_FILES][FS_PATH_N];
    char names[INSTALL_MAX_FILES][INSTALL_NAME_N];
    char missing[FS_PATH_N];
    char letters[FS_MAX_VOLS];
    char marker[300];
    const char *finder = "FINDER\x1a\r\n";
    const char *ui = "FINDUI\x1a\r\n";
    const char *cws = "CWSDPMI\x1a";
    const char *help = "PK\x03\x04";
    const char *readme = "readme\r\n";
    const char *ca = "-----BEGIN CERTIFICATE-----\r\n";
    const char *welcome = "welcome\r\n";
    const char *self = "SELF\x1a";
    const char *newer = "NEW\x1a!!";
    const char *alone = "ALONE\x1a";
    const char *notdir = "notdir";
    const char *wavdxe = "wav-dxe";
    const char *selfdxe = "self-dxe";
    const char *alonedxe = "alone-dxe";
    struct copy_progress progress = {0};
    FsHooks hk;
    int n, e, i, saw_c, saw_a, saw_e;

    sprintf(g_root, "/tmp/dos-finder-install-%d", (int)getpid());
    mkdir_p(g_root);
    {
        char path[300];
        const char *subs[] = {"/C",
                              "/D",
                              "/A",
                              "/E",
                              "/F",
                              "/G",
                              "/H",
                              "/I",
                              "/C/DESKTOP",
                              "/C/NOHELLO",
                              "/C/NOCWS",
                              "/C/NOUI",
                              "/D/FINDER",
                              "/C/MODULES/SND",
                              "/D/FINDER/MODULES/SND",
                              "/C/NOHELLO/MODULES/SND",
                              "/C/NOMOD",
                              "/C/MODFILE",
                              NULL};
        for (i = 0; subs[i] != NULL; i++) {
            sprintf(path, "%s%s", g_root, subs[i]);
            mkdir_p(path);
        }
        sprintf(marker, "%s/E.CD", g_root);
        {
            FILE *fp;
            fp = fopen(marker, "w");
            if (fp != NULL) {
                fputs("cd\n", fp);
                fclose(fp);
            }
        }
    }

    expect(plat_init_ex(g_root) == 0, "plat_init_ex");
    expect(write_logical("C:/FINDER.EXE", finder, (int)strlen(finder)) == 0,
           "write C finder");
    expect(write_logical("C:/FINDUI.EXE", ui, (int)strlen(ui)) == 0, "write C UI");
    expect(write_logical("C:/NOHELLO/FINDUI.EXE", ui, (int)strlen(ui)) == 0,
           "write nohello UI");
    expect(write_logical("C:/NOCWS/FINDUI.EXE", ui, (int)strlen(ui)) == 0,
           "write nocws UI");
    expect(write_logical("D:/FINDER/FINDUI.EXE", ui, (int)strlen(ui)) == 0,
           "write self UI");
    expect(write_logical("C:/NOUI/FINDER.EXE", finder, (int)strlen(finder)) == 0,
           "write noui launcher");
    expect(write_logical("C:/NOUI/CWSDPMI.EXE", cws, (int)strlen(cws)) == 0,
           "write noui cws");
    expect(write_logical("C:/CWSDPMI.EXE", cws, (int)strlen(cws)) == 0,
           "write C cwsdpmi");
    expect(write_logical("C:/HELP.ZIP", help, (int)strlen(help)) == 0,
           "write C help archive");
    expect(write_logical("C:/README.TXT", readme, (int)strlen(readme)) == 0,
           "write C readme");
    expect(write_logical("C:/WELCOME.TXT", welcome, (int)strlen(welcome)) == 0,
           "write old welcome");
    expect(write_logical("C:/FINDER.INI", "width=640\n", 10) == 0, "write ini");
    expect(write_logical("C:/DESKTOP/NOTE.TXT", "secret", 6) == 0, "write desktop");
    expect(write_logical("C:/NOHELLO/FINDER.EXE", alone, (int)strlen(alone)) == 0,
           "write nohello finder");
    expect(write_logical("C:/NOHELLO/CWSDPMI.EXE", cws, (int)strlen(cws)) == 0,
           "write nohello cws");
    expect(write_logical("C:/NOCWS/FINDER.EXE", finder, (int)strlen(finder)) == 0,
           "write nocws finder");
    expect(write_logical("D:/FINDER/FINDER.EXE", self, (int)strlen(self)) == 0,
           "write self finder");
    expect(write_logical("D:/FINDER/CWSDPMI.EXE", self, (int)strlen(self)) == 0,
           "write self cws");
    expect(write_logical("D:/FINDER/HELP.ZIP", help, (int)strlen(help)) == 0,
           "write self help archive");
    expect(write_logical("I:/FINDER", notdir, (int)strlen(notdir)) == 0,
           "write FINDER file");
    expect(write_logical("I:/MYFILE", notdir, (int)strlen(notdir)) == 0,
           "write MYFILE");
    expect(write_logical("C:/MODULES/SND/WAV.DXE", wavdxe, (int)strlen(wavdxe)) == 0,
           "write C sound module");
    expect(write_logical("D:/FINDER/MODULES/SND/WAV.DXE", selfdxe, (int)strlen(selfdxe))
               == 0,
           "write self sound module");
    expect(
        write_logical("C:/NOHELLO/MODULES/SND/WAV.DXE", alonedxe, (int)strlen(alonedxe))
            == 0,
        "write nohello sound module");
    expect(write_logical("C:/NOMOD/FINDER.EXE", finder, (int)strlen(finder)) == 0,
           "write nomod finder");
    expect(write_logical("C:/NOMOD/FINDUI.EXE", ui, (int)strlen(ui)) == 0,
           "write nomod UI");
    expect(write_logical("C:/NOMOD/CWSDPMI.EXE", cws, (int)strlen(cws)) == 0,
           "write nomod cws");
    expect(write_logical("C:/NOMOD/HELP.ZIP", help, (int)strlen(help)) == 0,
           "write nomod help");
    expect(write_logical("C:/MODFILE/FINDER.EXE", finder, (int)strlen(finder)) == 0,
           "write modfile finder");
    expect(write_logical("C:/MODFILE/FINDUI.EXE", ui, (int)strlen(ui)) == 0,
           "write modfile UI");
    expect(write_logical("C:/MODFILE/CWSDPMI.EXE", cws, (int)strlen(cws)) == 0,
           "write modfile cws");
    expect(write_logical("C:/MODFILE/HELP.ZIP", help, (int)strlen(help)) == 0,
           "write modfile help");
    expect(write_logical("C:/MODFILE/MODULES", notdir, (int)strlen(notdir)) == 0,
           "write MODULES file");
    expect(fs_refresh_volumes() >= 6, "volumes");

    n = install_hard_disks(letters, FS_MAX_VOLS);
    saw_c = 0;
    saw_a = 0;
    saw_e = 0;
    for (i = 0; i < n; i++) {
        if (letters[i] == 'C') {
            saw_c = 1;
        }
        if (letters[i] == 'A') {
            saw_a = 1;
        }
        if (letters[i] == 'E') {
            saw_e = 1;
        }
    }
    expect(saw_c && !saw_a && !saw_e, "hard disks omit floppy and cdrom");
    expect(n >= 6, "C D F G H I are hard disks");

    missing[0] = '\0';
    e = install_sources("C:/", paths, names, &n, missing, (int)sizeof(missing));
    expect(e == 0 && n == 5, "five sources when readme is present");
    expect(strcmp(names[0], "FINDER.EXE") == 0 && strcmp(names[1], "FINDUI.EXE") == 0
               && strcmp(names[2], "CWSDPMI.EXE") == 0
               && strcmp(names[3], "HELP.ZIP") == 0
               && strcmp(names[4], "README.TXT") == 0,
           "source names are the finder set");
    e = install_sources("C:/NOHELLO", paths, names, &n, missing, (int)sizeof(missing));
    expect(e == ENOENT && strcmp(missing, "HELP.ZIP") == 0,
           "missing Help book is named");
    e = install_copy("C:/NOHELLO", 'H', "FINDER", NULL, missing, sizeof(missing));
    expect(e == ENOENT && !fs_exists("H:/FINDER"), "missing Help book creates nothing");
    expect(write_logical("C:/NOHELLO/HELP.ZIP", help, (int)strlen(help)) == 0,
           "write help archive without readme");
    e = install_sources("C:/NOHELLO", paths, names, &n, missing, sizeof(missing));
    expect(e == 0 && n == 4 && strcmp(names[3], "HELP.ZIP") == 0, "readme is optional");
    missing[0] = '\0';
    e = install_sources("C:/NOCWS", paths, names, &n, missing, (int)sizeof(missing));
    expect(e == ENOENT && strcmp(missing, "CWSDPMI.EXE") == 0,
           "missing cwsdpmi is named");

    e = install_sources("C:/NOUI", paths, names, &n, missing, (int)sizeof(missing));
    expect(e == ENOENT && strcmp(missing, "FINDUI.EXE") == 0, "missing UI is named");
    e = install_copy("C:/NOUI", 'G', "FINDER", NULL, missing, (int)sizeof(missing));
    expect(e == ENOENT && !fs_exists("G:/FINDER"), "missing UI creates nothing");

    e = install_copy("C:/NOMOD", 'G', "NOMOD", NULL, missing, (int)sizeof(missing));
    expect(e == ENOENT && strcmp(missing, "MODULES") == 0,
           "missing MODULES folder is named");
    expect(!fs_exists("G:/NOMOD"), "missing MODULES creates nothing");
    e = install_copy("C:/MODFILE", 'G', "MODFILE", NULL, missing, (int)sizeof(missing));
    expect(e == ENOENT && strcmp(missing, "MODULES") == 0,
           "a MODULES file is not the folder");
    expect(!fs_exists("G:/MODFILE"), "a MODULES file creates nothing");

    expect(install_same_place("D:/FINDER", 'D', "FINDER") == 1, "same folder");
    expect(install_same_place("D:/FINDER/", 'd', "FINDER") == 1, "same folder slash");
    expect(install_same_place("D:/TOOLS", 'D', "TOOLS") == 1, "custom same folder");
    expect(install_same_place("D:/TOOLS/", 'd', "tools") == 1,
           "custom same folder case");
    expect(install_same_place("D:/FINDER", 'D', "OTHER") == 0,
           "other name is not the same place");
    expect(install_same_place("C:/", 'D', "FINDER") == 0, "root is not the folder");
    expect(install_same_place("D:/FINDER", 'D', NULL) == 0,
           "null name is not the same place");
    expect(install_has_finder('D', "FINDER") == 1, "seeded finder exe");
    expect(install_has_finder('D', NULL) == 0, "null name has no finder");
    expect(install_has_finder('D', "BAD NAME") == 0, "bad name has no finder");

    e = install_copy("D:/FINDER", 'D', "FINDER", NULL, missing, (int)sizeof(missing));
    expect(e == FS_ERR_SELF, "refuse copy onto itself");
    expect_file("D:/FINDER/FINDER.EXE", self, (int)strlen(self),
                "self copy leaves the file");

    e = install_copy("D:/FINDER", 'D', "OTHER", NULL, missing, (int)sizeof(missing));
    expect(e == 0, "install into OTHER");
    expect_file("D:/OTHER/FINDER.EXE", self, (int)strlen(self),
                "other folder gets the source");
    expect_file("D:/OTHER/MODULES/SND/WAV.DXE", selfdxe, (int)strlen(selfdxe),
                "other folder gets the source modules");
    expect_file("D:/FINDER/FINDER.EXE", self, (int)strlen(self), "FINDER folder stays");
    expect(install_has_finder('D', "OTHER") == 1, "finder exe is in OTHER");
    expect(install_has_finder('D', "MISSING") == 0, "absent folder has no finder");

    e = install_copy("C:/", 'F', NULL, NULL, missing, (int)sizeof(missing));
    expect(e == FS_ERR_BADNAME && !fs_exists("F:/FINDER"), "null folder");
    e = install_copy("C:/", 'F', "", NULL, missing, (int)sizeof(missing));
    expect(e == FS_ERR_BADNAME, "empty folder");
    e = install_copy("C:/", 'F', "BAD NAME", NULL, missing, (int)sizeof(missing));
    expect(e == FS_ERR_BADNAME && !fs_exists("F:/BAD NAME"), "space in folder");
    e = install_copy("C:/", 'F', "TOOLONG12", NULL, missing, (int)sizeof(missing));
    expect(e == FS_ERR_BADNAME && !fs_exists("F:/TOOLONG12"), "stem too long");
    e = install_copy("C:/", 'F', "A.", NULL, missing, (int)sizeof(missing));
    expect(e == FS_ERR_BADNAME && !fs_exists("F:/A."), "trailing dot");

    e = install_copy("C:/NOCWS", 'G', "FINDER", NULL, missing, (int)sizeof(missing));
    expect(e == ENOENT && strcmp(missing, "CWSDPMI.EXE") == 0,
           "missing source does not install");
    expect(!fs_exists("G:/FINDER"), "missing source creates nothing");

    e = install_copy("C:/", 'A', "FINDER", NULL, missing, (int)sizeof(missing));
    expect(e == EINVAL && !fs_exists("A:/FINDER"), "floppy is not a destination");
    e = install_copy("C:/", 'A', "BAD NAME", NULL, missing, (int)sizeof(missing));
    expect(e == EINVAL && !fs_exists("A:/FINDER"), "floppy is refused before the name");
    e = install_copy("C:/", 'E', "FINDER", NULL, missing, (int)sizeof(missing));
    expect(e == EINVAL && !fs_exists("E:/FINDER"), "cdrom is not a destination");

    e = install_copy("C:/", 'I', "FINDER", NULL, missing, (int)sizeof(missing));
    expect(e == ENOTDIR, "FINDER file is not a folder");
    expect_file("I:/FINDER", notdir, (int)strlen(notdir), "FINDER file stays");
    e = install_copy("C:/", 'I', "MYFILE", NULL, missing, (int)sizeof(missing));
    expect(e == ENOTDIR, "MYFILE is not a folder");
    expect_file("I:/MYFILE", notdir, (int)strlen(notdir), "MYFILE stays");
    e = install_copy("C:/", 'I', "MYFIND", NULL, missing, (int)sizeof(missing));
    expect(e == 0, "install beside a file named FINDER");
    expect_file("I:/FINDER", notdir, (int)strlen(notdir),
                "FINDER file stays beside MYFIND");
    expect_file("I:/MYFIND/FINDER.EXE", finder, (int)strlen(finder),
                "custom folder on I");

    memset(&hk, 0, sizeof(hk));
    hk.pump = cancel_pump;
    hk.discover = cancel_discover;
    e = install_copy("C:/", 'F', "FINDER", &hk, missing, (int)sizeof(missing));
    expect(e == FS_ERR_CANCEL, "cancel during copy");
    expect(!fs_exists("F:/FINDER"), "cancelled copy leaves no folder");
    e = install_copy("C:/", 'G', "TEMPF", &hk, missing, (int)sizeof(missing));
    expect(e == FS_ERR_CANCEL, "cancel a custom folder");
    expect(!fs_exists("G:/TEMPF") && !fs_exists("G:/FINDER"),
           "cancelled custom folder is removed");

    e = install_copy("C:/", 'D', "FINDER", NULL, missing, (int)sizeof(missing));
    expect(e == 0, "install onto D");
    expect(install_has_finder('D', "FINDER") == 1, "finder exe is on D");
    expect_file("D:/FINDER/FINDER.EXE", finder, (int)strlen(finder), "finder bytes");
    expect_file("D:/FINDER/FINDUI.EXE", ui, (int)strlen(ui), "UI bytes");
    expect_file("D:/FINDER/CWSDPMI.EXE", cws, (int)strlen(cws), "cws bytes");
    expect_file("D:/FINDER/HELP.ZIP", help, (int)strlen(help), "help archive bytes");
    expect_file("D:/FINDER/README.TXT", readme, (int)strlen(readme), "readme bytes");
    expect_file("D:/FINDER/MODULES/SND/WAV.DXE", wavdxe, (int)strlen(wavdxe),
                "sound module bytes");
    expect(!fs_exists("D:/FINDER/CACERT.PEM"), "absent ca bundle is not installed");
    expect(!fs_exists("D:/FINDER/WELCOME.TXT"), "welcome is not installed");
    expect(!has_name("D:/FINDER", "FINDER.INI"), "ini is not copied");
    expect(!has_name("D:/FINDER", "DESKTOP"), "desktop is not copied");
    expect_file("D:/OTHER/FINDER.EXE", self, (int)strlen(self), "OTHER is left alone");
    expect(fs_exists("C:/FINDER.EXE") && fs_exists("C:/FINDER.INI"),
           "source disk stays");

    expect(write_logical("C:/FINDER.EXE", newer, (int)strlen(newer)) == 0,
           "rewrite source finder");
    e = install_copy("C:/", 'D', "FINDER", NULL, missing, (int)sizeof(missing));
    expect(e == 0, "replace existing finder");
    expect_file("D:/FINDER/FINDER.EXE", newer, (int)strlen(newer), "replaced bytes");
    expect_file("D:/FINDER/README.TXT", readme, (int)strlen(readme), "readme stays");
    expect_file("D:/OTHER/FINDER.EXE", self, (int)strlen(self),
                "OTHER stays after replace");
    expect_file("D:/OTHER/MODULES/SND/WAV.DXE", selfdxe, (int)strlen(selfdxe),
                "OTHER modules stay after replace");

    e = install_copy("C:/NOHELLO", 'H', "FINDER", NULL, missing, (int)sizeof(missing));
    expect(e == 0 && fs_exists("H:/FINDER/FINDER.EXE")
               && fs_exists("H:/FINDER/CWSDPMI.EXE")
               && !fs_exists("H:/FINDER/README.TXT")
               && !fs_exists("H:/FINDER/CACERT.PEM"),
           "install without readme");
    expect_file("H:/FINDER/FINDER.EXE", alone, (int)strlen(alone), "nohello bytes");
    expect_file("H:/FINDER/MODULES/SND/WAV.DXE", alonedxe, (int)strlen(alonedxe),
                "nohello sound module");

    e = install_copy("C:/", 'F', "MYFIND", NULL, missing, (int)sizeof(missing));
    expect(e == 0, "install into MYFIND");
    expect(!fs_exists("F:/FINDER"), "default folder was not created");
    expect(install_has_finder('F', "MYFIND") == 1, "finder exe is in MYFIND");
    expect(install_has_finder('F', "FINDER") == 0, "FINDER folder was not used");
    expect_file("F:/MYFIND/FINDER.EXE", newer, (int)strlen(newer),
                "custom folder bytes");
    expect_file("F:/MYFIND/CWSDPMI.EXE", cws, (int)strlen(cws), "custom folder cws");
    expect_file("F:/MYFIND/README.TXT", readme, (int)strlen(readme),
                "custom folder readme");
    expect(!fs_exists("F:/MYFIND/WELCOME.TXT"), "custom folder skips welcome");
    expect(!fs_exists("F:/MYFIND/CACERT.PEM"),
           "custom folder skips an absent ca bundle");
    expect(write_logical("C:/CACERT.PEM", ca, (int)strlen(ca)) == 0, "write ca bundle");
    e = install_sources("C:/", paths, names, &n, missing, (int)sizeof(missing));
    expect(e == 0 && n == 6 && strcmp(names[4], "README.TXT") == 0
               && strcmp(names[5], "CACERT.PEM") == 0,
           "ca bundle joins the copy set when present");
    memset(&hk, 0, sizeof(hk));
    hk.ctx = &progress;
    hk.begin = record_copy_begin;
    hk.update = record_copy_update;
    hk.end = record_copy_end;
    e = install_copy("C:/", 'G', "CAPEM", &hk, missing, (int)sizeof(missing));
    expect(e == 0, "install with ca bundle");
    expect(progress.begins == 1 && progress.ends == 1,
           "program files and modules share one copy progress session");
    expect(progress.items == 9 && progress.done == progress.total,
           "copy progress reaches the combined total");
    expect_file("G:/CAPEM/CACERT.PEM", ca, (int)strlen(ca), "ca bundle bytes");
    expect_file("G:/CAPEM/MODULES/SND/WAV.DXE", wavdxe, (int)strlen(wavdxe),
                "combined copy installs sound module bytes");
    expect_file("G:/CAPEM/README.TXT", readme, (int)strlen(readme),
                "ca install keeps readme");
    expect(write_logical("C:/NOHELLO/CACERT.PEM", ca, (int)strlen(ca)) == 0,
           "write optional ca without readme");
    e = install_sources("C:/NOHELLO", paths, names, &n, missing, (int)sizeof(missing));
    expect(e == 0 && n == 5 && strcmp(names[4], "CACERT.PEM") == 0
               && missing[0] == '\0',
           "ca bundle does not require readme");
    expect(!has_name("F:/MYFIND", "FINDER.INI"), "ini stays out of MYFIND");
    expect(!has_name("F:/MYFIND", "DESKTOP"), "desktop stays out of MYFIND");

    e = install_copy_to("C:/", "f:\\MYFIND\\NESTED", NULL, decline_existing, missing,
                        sizeof(missing));
    expect(e == 0, "direct install creates a nested destination without prompting");
    expect_file("F:/MYFIND/NESTED/FINDER.EXE", newer, (int)strlen(newer),
                "nested destination receives Finder");
    expect(write_logical("F:/MYFIND/NESTED/FINDER.EXE", self, (int)strlen(self)) == 0,
           "seed an existing installation");
    expect(write_logical("F:/MYFIND/NESTED/FINDER.INI", newer, (int)strlen(newer)) == 0,
           "seed destination settings");
    e = install_copy_to("C:/", "f:\\MYFIND\\.\\NESTED\\", NULL, decline_existing,
                        missing, sizeof(missing));
    expect(e == FS_ERR_CANCEL, "declining an existing folder cancels the copy");
    expect_file("F:/MYFIND/NESTED/FINDER.EXE", self, (int)strlen(self),
                "declining replacement preserves Finder");
    e = install_copy_to("C:/", "F:/MYFIND/NESTED", NULL, NULL, missing,
                        sizeof(missing));
    expect(e == 0, "unattended install reuses an existing folder");
    expect_file("F:/MYFIND/NESTED/FINDER.EXE", newer, (int)strlen(newer),
                "unattended install replaces Finder");
    expect_file("F:/MYFIND/NESTED/FINDER.INI", newer, (int)strlen(newer),
                "unattended install preserves destination settings");
    e = install_copy_to("F:/MYFIND", "f:\\MYFIND\\NESTED\\..", NULL, NULL, missing,
                        sizeof(missing));
    expect(e == FS_ERR_SELF, "normalized destination cannot overwrite the source");
    snprintf(marker, sizeof(marker), "%s/F/ALIAS", g_root);
    expect(symlink("MYFIND", marker) == 0, "seed a destination alias");
    e = install_copy_to("F:/MYFIND", "F:/ALIAS", NULL, NULL, missing, sizeof(missing));
    expect(e == FS_ERR_SELF, "destination alias cannot overwrite the source");
    expect_file("F:/MYFIND/FINDER.EXE", newer, (int)strlen(newer),
                "source remains after rejecting its alias");
    e = install_copy_to("C:/", "F:/NO-PARENT/NEW", NULL, NULL, missing,
                        sizeof(missing));
    expect(e == ENOENT && !fs_exists("F:/NO-PARENT"),
           "missing destination parent creates nothing");

    expect(fs_mkdir("C:/", "APPS") == 0, "source apps root");
    expect(fs_mkdir("C:/APPS", "CALC.APP") == 0, "Calculator bundle folder");
    expect(write_logical("C:/APPS/CALC.APP/MANIFEST.INI", "[App]\nName=Calculator\n",
                         (int)strlen("[App]\nName=Calculator\n"))
               == 0,
           "calculator manifest");
    e = install_copy("C:/", 'G', "NOAPP", NULL, missing, sizeof(missing));
    expect(e == ENOENT && !fs_exists("G:/NOAPP"),
           "incomplete app payload fails before install");
    expect(write_logical("C:/APPS/CALC.APP/MAIN.APP", "calc", 4) == 0,
           "calculator image");
    e = install_copy("C:/", 'G', "NOAPP", NULL, missing, sizeof(missing));
    expect(e == ENOENT && strcmp(missing, "APPS/MIXER.APP") == 0
               && !fs_exists("G:/NOAPP"),
           "missing mixer bundle fails before install");
    expect(fs_mkdir("C:/APPS", "MIXER.APP") == 0, "mixer bundle folder");
    expect(write_logical("C:/APPS/MIXER.APP/MANIFEST.INI", "[App]\nName=Sound mixer\n",
                         (int)strlen("[App]\nName=Sound mixer\n"))
               == 0,
           "mixer manifest");
    expect(write_logical("C:/APPS/MIXER.APP/MAIN.APP", "mixer", 5) == 0, "mixer image");
    e = install_copy("C:/", 'G', "NOAPP", NULL, missing, sizeof(missing));
    expect(e == ENOENT && strcmp(missing, "APPS/PICTURE.APP") == 0
               && !fs_exists("G:/NOAPP"),
           "missing Picture Viewer bundle fails before install");
    expect(fs_mkdir("C:/APPS", "PICTURE.APP") == 0, "Picture Viewer bundle folder");
    expect(write_logical("C:/APPS/PICTURE.APP/MANIFEST.INI",
                         "[App]\nName=Picture Viewer\n",
                         (int)strlen("[App]\nName=Picture Viewer\n"))
               == 0,
           "picture manifest");
    expect(write_logical("C:/APPS/PICTURE.APP/MAIN.APP", "picture", 7) == 0,
           "picture image");
    e = install_copy("C:/", 'G', "NOAPP", NULL, missing, sizeof(missing));
    expect(e == ENOENT && strcmp(missing, "APPS/EDITOR.APP") == 0
               && !fs_exists("G:/NOAPP"),
           "missing Text Editor bundle fails before install");
    expect(fs_mkdir("C:/APPS", "EDITOR.APP") == 0, "Text Editor bundle folder");
    expect(write_logical("C:/APPS/EDITOR.APP/MANIFEST.INI", "[App]\nName=Text Editor\n",
                         (int)strlen("[App]\nName=Text Editor\n"))
               == 0,
           "editor manifest");
    expect(write_logical("C:/APPS/EDITOR.APP/MAIN.APP", "editor", 6) == 0,
           "editor image");
    e = install_copy("C:/", 'G', "NOAPP", NULL, missing, sizeof(missing));
    expect(e == ENOENT && strcmp(missing, "APPS/SOUND.APP") == 0
               && !fs_exists("G:/NOAPP"),
           "missing Sound Player bundle fails before install");
    expect(fs_mkdir("C:/APPS", "SOUND.APP") == 0, "Sound Player bundle folder");
    expect(write_logical("C:/APPS/SOUND.APP/MANIFEST.INI", "[App]\nName=Sound Player\n",
                         (int)strlen("[App]\nName=Sound Player\n"))
               == 0,
           "sound manifest");
    expect(write_logical("C:/APPS/SOUND.APP/MAIN.APP", "sound", 5) == 0, "sound image");
    e = install_copy("C:/", 'G', "NOAPP", NULL, missing, sizeof(missing));
    expect(e == ENOENT && strcmp(missing, "APPS/VIDEO.APP") == 0
               && !fs_exists("G:/NOAPP"),
           "missing Video Player bundle fails before install");
    expect(fs_mkdir("C:/APPS", "VIDEO.APP") == 0, "Video Player bundle folder");
    expect(write_logical("C:/APPS/VIDEO.APP/MANIFEST.INI", "[App]\nName=Video Player\n",
                         (int)strlen("[App]\nName=Video Player\n"))
               == 0,
           "video manifest");
    expect(write_logical("C:/APPS/VIDEO.APP/MAIN.APP", "video", 5) == 0, "video image");
    e = install_copy("C:/", 'G', "NOAPP", NULL, missing, sizeof(missing));
    expect(e == ENOENT && strcmp(missing, "APPS/CDPLAYER.APP") == 0
               && !fs_exists("G:/NOAPP"),
           "missing CD Player bundle fails before install");
    expect(fs_mkdir("C:/APPS", "CDPLAYER.APP") == 0, "CD Player bundle folder");
    expect(write_logical("C:/APPS/CDPLAYER.APP/MANIFEST.INI", "[App]\nName=CD-Player\n",
                         (int)strlen("[App]\nName=CD-Player\n"))
               == 0,
           "CD Player manifest");
    expect(write_logical("C:/APPS/CDPLAYER.APP/MAIN.APP", "cd", 2) == 0,
           "CD Player image");
    e = install_copy("C:/", 'G', "NOAPP", NULL, missing, sizeof(missing));
    expect(e == ENOENT && strcmp(missing, "APPS/VIEWER.APP") == 0
               && !fs_exists("G:/NOAPP"),
           "missing Viewer bundle fails before install");
    expect(fs_mkdir("C:/APPS", "VIEWER.APP") == 0, "Viewer bundle folder");
    expect(write_logical("C:/APPS/VIEWER.APP/MANIFEST.INI", "[App]\nName=Viewer\n",
                         (int)strlen("[App]\nName=Viewer\n"))
               == 0,
           "Viewer manifest");
    expect(write_logical("C:/APPS/VIEWER.APP/MAIN.APP", "viewer", 6) == 0,
           "Viewer image");
    e = install_copy("C:/", 'G', "NOAPP", NULL, missing, sizeof(missing));
    expect(e == ENOENT && strcmp(missing, "APPS/KYUSHIKI.APP") == 0
               && !fs_exists("G:/NOAPP"),
           "missing Kyushiki bundle fails before install");
    expect(fs_mkdir("C:/APPS", "KYUSHIKI.APP") == 0, "Kyushiki bundle folder");
    expect(write_logical("C:/APPS/KYUSHIKI.APP/MANIFEST.INI",
                         "[App]\nName=Kyushiki (Web renderer)\n",
                         (int)strlen("[App]\nName=Kyushiki (Web renderer)\n"))
               == 0,
           "Kyushiki manifest");
    expect(write_logical("C:/APPS/KYUSHIKI.APP/MAIN.APP", "kyu", 3) == 0,
           "Kyushiki image");
    expect(fs_mkdir("C:/MODULES", "PIC") == 0, "picture decoder folder");
    expect(write_logical("C:/MODULES/PIC/JPEG.DXE", "jpeg", 4) == 0, "JPEG decoder");
    expect(fs_mkdir("F:/MYFIND", "APPS") == 0, "installed apps root");
    expect(fs_mkdir("F:/MYFIND/APPS", "USER.APP") == 0, "third-party bundle");
    expect(write_logical("F:/MYFIND/APPS/USER.APP/MAIN.APP", "user", 4) == 0,
           "third-party image");
    expect(fs_mkdir("F:/MYFIND", "APPDATA") == 0, "installed app data root");
    expect(fs_mkdir("F:/MYFIND/APPDATA", "EDITOR.APP") == 0, "editor data folder");
    expect(fs_mkdir("F:/MYFIND/APPDATA", "USER.APP") == 0, "third-party data folder");
    expect(write_logical("F:/MYFIND/APPDATA/EDITOR.APP/SETTINGS.INI", "wrap=1\n", 7)
               == 0,
           "seed editor settings");
    expect(write_logical("F:/MYFIND/APPDATA/USER.APP/SETTINGS.INI", "key=user\n", 9)
               == 0,
           "seed third-party settings");
    expect(write_logical("F:/MYFIND/APPDATA/AUDIO.INI", "volmaster=60\n", 13) == 0,
           "seed shared audio levels");
    e = install_copy_to("C:/", "F:/MYFIND", NULL, NULL, missing, sizeof(missing));
    expect(e == 0, "upgrade includes app bundle");
    expect_file("F:/MYFIND/MODULES/PIC/JPEG.DXE", "jpeg", 4, "upgraded JPEG decoder");
    expect_file("F:/MYFIND/APPS/CALC.APP/MAIN.APP", "calc", 4, "upgraded Calculator");
    expect_file("F:/MYFIND/APPS/MIXER.APP/MAIN.APP", "mixer", 5,
                "upgraded Sound Mixer");
    expect_file("F:/MYFIND/APPS/PICTURE.APP/MAIN.APP", "picture", 7,
                "upgraded Picture Viewer");
    expect_file("F:/MYFIND/APPS/EDITOR.APP/MAIN.APP", "editor", 6,
                "upgraded Text Editor");
    expect_file("F:/MYFIND/APPS/SOUND.APP/MAIN.APP", "sound", 5,
                "upgraded Sound Player");
    expect_file("F:/MYFIND/APPS/VIDEO.APP/MAIN.APP", "video", 5,
                "upgraded Video Player");
    expect_file("F:/MYFIND/APPS/CDPLAYER.APP/MAIN.APP", "cd", 2, "upgraded CD Player");
    expect_file("F:/MYFIND/APPS/VIEWER.APP/MAIN.APP", "viewer", 6, "upgraded Viewer");
    expect_file("F:/MYFIND/APPS/KYUSHIKI.APP/MAIN.APP", "kyu", 3, "upgraded Kyushiki");
    expect_file("F:/MYFIND/APPS/USER.APP/MAIN.APP", "user", 4,
                "upgrade preserves installed apps");
    expect_file("F:/MYFIND/APPDATA/EDITOR.APP/SETTINGS.INI", "wrap=1\n", 7,
                "upgrade preserves editor settings");
    expect_file("F:/MYFIND/APPDATA/USER.APP/SETTINGS.INI", "key=user\n", 9,
                "upgrade preserves third-party settings");
    expect_file("F:/MYFIND/APPDATA/AUDIO.INI", "volmaster=60\n", 13,
                "upgrade preserves shared audio levels");

    cleanup();
    if (g_fail) {
        fprintf(stderr, "%d install test(s) failed\n", g_fail);
        return 1;
    }
    printf("install tests passed\n");
    return 0;
}
