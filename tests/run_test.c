#include <assert.h>
#include <stdarg.h>
#include <stdlib.h>
#include <unistd.h>
#include "../src/shell/run.c"

static UiState state;
static struct _GR_driverInfo driver;
static struct _GR_videoMode video;
const struct _GR_driverInfo *const GrDriverInfo = &driver;
static int answer, edits, errors, snapshots, confirms, dos = 1, archive;
static int allow_close = 1, fail_save;
static char root[] = "/tmp/finder-run-XXXXXX";
UiState *ui_get(void) { return &state; }
void ui_zoom_cancel(void) { }
int ui_confirm(const char *m, const char *a, const char *b)
{ (void)m; assert(!strcmp(a, "Cancel") && !strcmp(b, "Run")); return answer; }
int ui_confirm3(const char *m, const char *a, const char *b, const char *c)
{ (void)m; assert(!strcmp(a, "Edit") && !strcmp(b, "Cancel") && !strcmp(c, "Run")); return answer; }
void ui_error(const char *m) { assert(m && *m); errors++; }
int editor_open_text(const char *p) { assert(strstr(p, ".bat")); edits++; return 4; }
int editor_confirm_close(UiWindow *w) { assert(w->kind == UI_WK_DOCUMENT); confirms++; return allow_close; }
int session_save_run(const char *dir) { assert(!strcmp(dir, root)); snapshots++; return fail_save; }
int fs_is_app_name(const char *p) { return strrchr(p, '.') != NULL; }
int fs_zip_is_inside(const char *p) { (void)p; return archive; }
int plat_is_dos(void) { return dos; }
int plat_pathcasecmp(const char *a, const char *b) { return strcasecmp(a, b); }
int plat_host_path(const char *p, char *out, int n) { snprintf(out, (size_t)n, "%s", p); return 0; }
int finder_screen_bpp(void) { return 8; }
unsigned long plat_msec(void) { return 10; }
void plat_log(const char *fmt, ...) { (void)fmt; }
void plat_log_step(unsigned long t, const char *fmt, ...) { assert(t == 10); (void)fmt; }

int
main(void)
{
    char path[PLAT_PATH_N], line[PLAT_PATH_N];
    FILE *fp;

    assert(mkdtemp(root));
    assert(setenv("FINDER_LAUNCH_DIR", root, 1) == 0);
    driver.curmode = &video;
    video.width = 800; video.height = 600;
    answer = 1;
    assert(app_run_program("C:/TEST.EXE") == -1 && snapshots == 0);
    answer = 3;
    assert(app_run_program("C:/TEST.bat") == -1 && edits == 0);
    answer = 0;
    assert(app_run_program("C:/TEST.bat") == -1);
    answer = 1;
    assert(app_run_program("C:/TEST.bat") == 4 && edits == 1);
    answer = 2; archive = 1;
    assert(app_run_program("C:/TEST.EXE") == -1 && errors == 1);
    archive = 0; dos = 0;
    assert(app_run_program("C:/TEST.EXE") == -1 && errors == 2);
    dos = 1;
    state.windows[0].in_use = 1; state.windows[0].kind = UI_WK_DOCUMENT;
    allow_close = 0;
    assert(app_run_program("C:/TEST.EXE") == -1 && confirms == 1 && snapshots == 0);
    allow_close = 1; fail_save = -1;
    assert(app_run_program("C:/TEST.EXE") == -1 && !app_run_pending());
    assert(errors == 3 && snapshots == 1);
    fail_save = 0;
    assert(app_run_program("C:/TEST.bat") == -1 && app_run_pending());
    snprintf(path, sizeof(path), "%s/RUN.REQ", root);
    fp = fopen(path, "r"); assert(fp);
    assert(fgets(line, sizeof(line), fp) && !strcmp(line, "C:/TEST.bat\n"));
    assert(fgets(line, sizeof(line), fp) && !strcmp(line, "800 600 8\n"));
    fclose(fp);
    assert(app_run_program("C:/SECOND.EXE") == -1 && snapshots == 2);
    assert(unlink(path) == 0);
    g_pending = 0;
    dos = 0;
    app_run_shell();
    assert(!app_run_pending() && snapshots == 2 && errors == 3);
    dos = 1;
    allow_close = 0;
    app_run_shell();
    assert(!app_run_pending() && snapshots == 2);
    allow_close = 1;
    app_run_shell();
    assert(app_run_pending() && snapshots == 3);
    fp = fopen(path, "r"); assert(fp);
    assert(fgets(line, sizeof(line), fp) && !strcmp(line, "SHELL\n"));
    assert(fgets(line, sizeof(line), fp) && !strcmp(line, "800 600 8\n"));
    fclose(fp);
    unlink(path); rmdir(root);
    puts("run_test ok");
    return 0;
}
