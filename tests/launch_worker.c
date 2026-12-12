/* A graphics-free stand-in for Finder, run by the real bundled supervisor. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dpmi.h>
#include <sys/stat.h>
#include <unistd.h>

static void
shell_input(void)
{
    const char *key;
    __dpmi_regs regs;
    FILE *fp;

    /* Queue one line because DOSBox-X can flush typeahead between commands. */
    fp = fopen("C:/SHELL.BAT", "w");
    assert(fp);
    fputs("@echo off\nmd SHELLOK\nexit\n", fp);
    assert(fclose(fp) == 0);
    for (key = "shell\r"; *key; key++) {
        memset(&regs, 0, sizeof(regs));
        regs.h.ah = 5;
        regs.h.cl = *key;
        assert(__dpmi_int(0x16, &regs) == 0 && regs.h.al == 0);
    }
}

static void
copy_self(const char *from, const char *to)
{
    FILE *in, *out;
    char bytes[4096];
    size_t n;
    in = fopen(from, "rb");
    out = fopen(to, "wb");
    assert(in && out);
    while ((n = fread(bytes, 1, sizeof(bytes), in)) > 0) {
        assert(fwrite(bytes, 1, n, out) == n);
    }
    assert(!ferror(in));
    fclose(in);
    assert(fclose(out) == 0);
}

int
main(int argc, char **argv)
{
    const char *dir;
    char request[260], cwd[260];
    FILE *fp;
    int stage, keys, begins, ends, failed;
    static const unsigned char com[] = {0xba, 0x14, 0x01, 0x31, 0xc9, 0xb4, 0x3c,
                                        0xcd, 0x21, 0x89, 0xc3, 0xb4, 0x3e, 0xcd,
                                        0x21, 0xb8, 0x00, 0x4c, 0xcd, 0x21, 'C',
                                        'O',  'M',  '.',  'O',  'K',  0};
    static const char *requests[] = {"C:/CHILD/PROG.EXE", "C:/CHILD/PROG.COM",
                                     "C:/CHILD/PROG.BAT", "C:/CHILD/MISSING.EXE",
                                     "SHELL"};

    (void)argc;
    assert(getcwd(cwd, sizeof(cwd)));
    if (strstr(argv[0], "PROG.EXE") || strstr(argv[0], "prog.exe")) {
        assert(strstr(cwd, "CHILD") || strstr(cwd, "child"));
        fp = fopen("EXE.OK", "w");
        assert(fp);
        fclose(fp);
        return 37;
    }
    dir = getenv("FINDER_LAUNCH_DIR");
    assert(dir && *dir);
    assert(getenv("FINDER_LAUNCH_EXE"));
    assert(strlen(cwd) == 3 && cwd[1] == ':');
    stage = 0;
    fp = fopen("C:/STAGE", "r");
    if (fp != NULL) {
        assert(fscanf(fp, "%d", &stage) == 1);
        fclose(fp);
    }
    if (stage == 0) {
        assert(getenv("FINDER_LAUNCH_RESUME") == NULL);
        assert(mkdir("C:/CHILD", 0700) == 0);
        copy_self(argv[0], "C:/CHILD/PROG.EXE");
        fp = fopen("C:/CHILD/PROG.COM", "wb");
        assert(fp);
        assert(fwrite(com, 1, sizeof(com), fp) == sizeof(com));
        fclose(fp);
        fp = fopen("C:/CHILD/PROG.BAT", "w");
        assert(fp);
        fputs("@echo off\necho batch > C:\\CHILD\\BAT.OK\n", fp);
        fclose(fp);
    } else {
        assert(getenv("FINDER_LAUNCH_RESUME"));
        assert(!strcmp(getenv("FINDER_LAUNCH_MODE"), "800 600 8"));
        fp = fopen("C:/KEY.CNT", "r");
        assert(fp);
        assert(fscanf(fp, "%d", &keys) == 1 && keys == (stage < 5 ? stage : 4));
        fclose(fp);
        assert(access("C:/CHILD/EXE.OK", F_OK) == 0);
        if (stage >= 2) {
            assert(access("C:/CHILD/COM.OK", F_OK) == 0);
        }
        if (stage >= 3) {
            assert(access("C:/CHILD/BAT.OK", F_OK) == 0);
        }
    }
    if (stage == 5) {
        assert(access("C:/SHELLOK", F_OK) == 0);
        begins = ends = failed = 0;
        fp = fopen("C:/FINDER.LOG", "r");
        assert(fp);
        while (fgets(request, sizeof(request), fp)) {
            if (strstr(request, "run begin path=")) {
                begins++;
            }
            if (strstr(request, "run end path=")) {
                ends++;
                if (strstr(request, "result=-1")) {
                    failed++;
                }
            }
        }
        fclose(fp);
        assert(begins == 5 && ends == 5 && failed == 1);
        fp = fopen("C:/LAUNCH.OUT", "w");
        assert(fp);
        fputs(
            "EXE, COM, BAT, failed launch, interactive shell, working directory, reload and four key waits passed\nRESULT OK\n",
            fp);
        fclose(fp);
        return 0;
    }
    snprintf(request, sizeof(request), "%s/RUN.REQ", dir);
    fp = fopen(request, "w");
    assert(fp);
    fprintf(fp, "%s\n800 600 8\n", requests[stage]);
    fclose(fp);
    fp = fopen("C:/STAGE", "w");
    assert(fp);
    fprintf(fp, "%d", stage + 1);
    fclose(fp);
    if (stage == 4) {
        shell_input();
    }
    return 77;
}
