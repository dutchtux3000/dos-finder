#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <mgrxkeys.h>
#include "apps/viewer/viewer.h"
#include "apps/viewer/internal.h"
#include "platform/plat_clip.h"
#include "apps/editor/editor.h"
#include "apps/help/topics.h"
#include "apps/help/window.h"
#include "apps/picture/piccodec.h"
#include "apps/picture/picture.h"
#include "apps/search/search.h"
#include "apps/settings/settings.h"
#include "host/app_module.h"
#include "host/assoc.h"
#include "platform/memmeter.h"
#include "platform/plat.h"
#include "platform/plat_memory.h"
#include "shell/app.h"
#include "fileui/fileui.h"
#include "res/resources.h"
#include "fs/description.h"
#include "shell/desktop_model.h"
#include "shell/menus.h"
#include "shell/prefs.h"
#include "shell/session.h"
#include "shell/types.h"

#ifndef __DJGPP__
/* MGRX's memory screen has no separate core frame mode or X11 connection. */
GrContext *__real_GrCreateFrameContext(GrFrameMode, int, int, char *[4], GrContext *);
GrContext *__wrap_GrCreateFrameContext(GrFrameMode, int, int, char *[4], GrContext *);
void __wrap_GrSleep(int);
int __wrap_XSetSelectionOwner(void *, unsigned long, unsigned long, unsigned long);

/* Keep the MGRX clipboard conversion and storage on the memory driver. */
int
__wrap_XSetSelectionOwner(void *display, unsigned long selection, unsigned long owner,
                          unsigned long time)
{
    (void)display;
    (void)selection;
    (void)owner;
    (void)time;
    return 1;
}

GrContext *
__wrap_GrCreateFrameContext(GrFrameMode mode, int w, int h, char *memory[4],
                            GrContext *where)
{
    if (mode == GrCoreFrameMode()) {
        mode = GrScreenFrameMode();
    }
    return __real_GrCreateFrameContext(mode, w, h, memory, where);
}

void
__wrap_GrSleep(int msec)
{
    (void)msec;
}
#endif

static FILE *report;
static int checks, failures;

static void
check(int ok, const char *label)
{
    checks++;
    if (!ok) {
        failures++;
    }
    fprintf(report, "%s %s\n", ok ? "OK" : "FAIL", label);
    fflush(report);
#ifdef __DJGPP__
    fsync(fileno(report));
#endif
}

static void
dismiss_alert(void)
{
    ui_get()->dialog_open = 0;
}

static long
wake_now(long until)
{
    (void)until;
    return GrMsecTime();
}

static unsigned long
app_bytes(const char *name)
{
    MemAppUsage usage[MEM_APP_MAX];
    int i, n;

    n = mem_read_apps(usage, MEM_APP_MAX);
    for (i = 0; i < n; i++) {
        if (strcmp(usage[i].name, name) == 0) return usage[i].bytes;
    }
    return 0;
}

static PlatMemOwner
open_app_owner(const char *id, const char *name)
{
    PlatMemOwner owner;
    int entered;

    entered = app_module_enter_linked(id, name);
    if (entered < 0) return PLAT_MEM_SHARED;
    owner = app_module_alloc_owner();
    app_module_leave_linked(entered);
    return owner;
}

static void
close_app_window(int slot)
{
    if (slot >= 0) {
        ui_close_window(slot);
    }
    app_module_collect();
}

static FILE *
fixture(const char *logical)
{
    char path[PLAT_PATH_N];

    return plat_host_path(logical, path, sizeof(path)) == 0 ? fopen(path, "wb") : NULL;
}

static int
text_file(const char *logical, int bytes)
{
    FILE *f;
    int i, bad;

    f = fixture(logical);
    if (!f) return 0;
    for (i = 0; i < bytes; i++) {
        fputc('a', f);
    }
    bad = ferror(f);
    return fclose(f) == 0 && !bad;
}

static void
put_u32(FILE *f, unsigned long value)
{
    int i;

    for (i = 0; i < 4; i++) {
        fputc((int)(value & 255), f);
        value >>= 8;
    }
}

static int
picture_file(const char *logical, int edge)
{
    FILE *f;
    int i, bad;

    f = fixture(logical);
    if (!f) return 0;
    fputs("BM", f);
    put_u32(f, 54 + 3ul * edge * edge);
    put_u32(f, 0);
    put_u32(f, 54);
    put_u32(f, 40);
    put_u32(f, (unsigned long)edge);
    put_u32(f, (unsigned long)edge);
    put_u32(f, 1 + (24ul << 16));
    for (i = 0; i < 6; i++) {
        put_u32(f, 0);
    }
    for (i = 0; i < 3 * edge * edge; i++) {
        fputc(i & 255, f);
    }
    bad = ferror(f);
    return fclose(f) == 0 && !bad;
}

static void
check_allocators(void)
{
    void *heap, *block, *grown;
    unsigned long before;
    PlatMemOwner first, second, previous;

    first = app_module_new_owner();
    second = app_module_new_owner();

    heap = plat_mem_calloc(first, 64, 2);
    check(heap && ((unsigned char *)heap)[127] == 0
              && plat_mem_owner_bytes(first) == 128,
          "heap calloc tracks the zeroed allocation");
    grown = plat_mem_realloc(PLAT_MEM_SHARED, heap, 256);
    check(grown && plat_mem_owner_bytes(first) == 256,
          "heap growth retains the original owner across a service call");
    if (grown) {
        heap = grown;
    }
    before = plat_mem_owner_bytes(first);
    check(plat_mem_realloc(second, heap, (size_t)-1) == NULL
              && plat_mem_owner_bytes(first) == before,
          "failed heap growth retains the allocation and owner");
    plat_mem_free(heap);
    block = plat_mem_block_alloc(second, 20 * 1024);
    before = plat_mem_owner_bytes(second);
    check(block && before == plat_block_allocated_bytes(block),
          "block tracks its actual allocation size");
    check(plat_block_realloc(block, (unsigned long)-1) == NULL
              && plat_mem_owner_bytes(second) == before,
          "failed block growth keeps the old accounting");
    plat_mem_block_set_owner(block, PLAT_MEM_SHARED);
    check(plat_mem_owner_bytes(second) == 0,
          "a shared block is excluded from an app's total");
    plat_mem_block_set_owner(block, first);
    check(plat_mem_owner_bytes(first) == before,
          "a handoff charges only the receiving owner");
    plat_block_free(block);
    check(plat_mem_owner_bytes(first) == 0, "the release removes the charge");
    heap = plat_mem_malloc(first, 64);
    check(heap && plat_mem_owner_bytes(first) == 64,
          "SDK instance owns its private heap");
    plat_mem_release_heap(first);
    check(plat_mem_owner_bytes(first) == 0,
          "instance unload reclaims remaining SDK heap");
}

static int
editor_menu_row(int command, int invoke)
{
    UiState *ui = ui_get();
    UiMenu *edit = &ui->menus[2];
    int i;

    menus_apply_front();
    ui_menu_open(2);
    menus_poll_shift();
    for (i = 0; i < edit->nitems; i++) {
        GrEvent ev = {0};

        if (edit->items[i].command != command) continue;
        if (invoke) {
            ui->menu_hilite = i;
            ev.type = GREV_KEY;
            ev.p1 = GrKey_Return;
            ev.p2 = GRKEY_KEYCODE;
            return ui_menu_handle_key(&ev);
        }
        ui_menu_close();
        return !edit->items[i].disabled;
    }
    ui_menu_close();
    return -1;
}

static int
editor_row_enabled(int command)
{
    return editor_menu_row(command, FINDER_FALSE);
}

static void
check_editor_menu(int slot)
{
    EditorDoc *doc = ui_get()->windows[slot].model;
    char copied[16];

    check(!editor_row_enabled(CMD_COPY) && !editor_row_enabled(CMD_UNDO),
          "empty selection and history disable Copy and Undo");
    editor_menu_row(CMD_SELECT_ALL, FINDER_TRUE);
    check(editor_row_enabled(CMD_COPY) == 1 && editor_row_enabled(CMD_CUT) == 1,
          "open Edit menu keeps document Copy and Cut enabled");
    editor_menu_row(CMD_COPY, FINDER_TRUE);
    check(plat_clip_get(copied, sizeof(copied)) == 8 && !memcmp(copied, "aaaaaaaa", 8),
          "Copy places the document selection on the clipboard");
    editor_menu_row(CMD_CUT, FINDER_TRUE);
    check(doc->text.len == 0 && editor_row_enabled(CMD_PASTE) == 1
              && editor_row_enabled(CMD_UNDO) == 1 && !editor_row_enabled(CMD_REDO),
          "Cut enables Paste and Undo in the open menu");
    editor_menu_row(CMD_UNDO, FINDER_TRUE);
    check(doc->text.len == 8 && editor_row_enabled(CMD_REDO) == 1,
          "Undo restores text and enables Redo");
    editor_menu_row(CMD_REDO, FINDER_TRUE);
    check(doc->text.len == 0, "Redo cuts the document again");
    editor_menu_row(CMD_PASTE, FINDER_TRUE);
    check(doc->text.len == 8 && !memcmp(doc->text.buf, "aaaaaaaa", 8),
          "Paste restores the document text");
    editor_menu_row(CMD_FIND, FINDER_TRUE);
    check(!editor_row_enabled(CMD_UNDO) && editor_row_enabled(CMD_PASTE) == 1,
          "Search field has its own history and accepts Paste");
    editor_menu_row(CMD_REPLACE, FINDER_TRUE);
    check(!editor_row_enabled(CMD_UNDO) && !editor_row_enabled(CMD_COPY),
          "empty Replace field has its own selection and history");
    editor_menu_row(CMD_PASTE, FINDER_TRUE);
    check(editor_row_enabled(CMD_UNDO) == 1 && !strcmp(doc->replace_text, "aaaaaaaa"),
          "Replace field receives Paste and enables Undo");
    editor_menu_row(CMD_UNDO, FINDER_TRUE);
    check(!doc->replace_text[0] && editor_row_enabled(CMD_REDO) == 1,
          "Replace Undo enables field Redo");
    editor_menu_row(CMD_REPLACE, FINDER_TRUE);
    check(editor_row_enabled(CMD_UNDO) == 1 && !editor_row_enabled(CMD_REDO),
          "returning to the document restores its history");
    editor_menu_row(CMD_UNDO, FINDER_TRUE);
    editor_menu_row(CMD_UNDO, FINDER_TRUE);
}

static int document_paints, header_top, header_bottom;
static void (*draw_document)(UiWindow *);
static void (*draw_find_bar)(UiWindow *);

static void
count_document_paint(UiWindow *w)
{
    document_paints++;
    draw_document(w);
}

static void
record_header_clip(UiWindow *w)
{
    int left, right;

    ui_clip_get(&left, &header_top, &right, &header_bottom);
    draw_find_bar(w);
}

static void
find_key(int key)
{
    GrEvent ev = {0};

    document_paints = 0;
    header_top = header_bottom = -1;
    ev.type = GREV_KEY;
    ev.p1 = key;
    ev.p2 = GRKEY_KEYCODE;
    check(ui_window_capture_key(&ev), "find bar handles key");
    ui_frame();
}

static void
check_find_paint(UiWindow *w)
{
    EditorDoc *doc = w->model;
    int x, y, width, height;

    draw_document = w->draw_content;
    draw_find_bar = w->draw_header;
    w->draw_content = count_document_paint;
    w->draw_header = record_header_clip;
    menus_handle_command(CMD_FIND);
    ui_frame();
    ui_window_content_rect(w, &x, &y, &width, &height);
    find_key('a');
    check(!strcmp(doc->find_query, "a") && !document_paints && header_top >= y
              && header_bottom < y + UI_INFOSTRIP_H,
          "typing in Search repaints only its row");
    find_key(GrKey_Return);
    check(document_paints && doc->text.sel_b == doc->text.sel_a + 1,
          "submitting Search repaints the selected match");
    menus_handle_command(CMD_REPLACE);
    ui_frame();
    find_key('b');
    check(!strcmp(doc->replace_text, "b") && !document_paints
              && header_top >= y + UI_INFOSTRIP_H && header_bottom < y + w->fixed_top,
          "typing in Replace repaints only its row");
    find_key(GrKey_Return);
    check(document_paints && memchr(doc->text.buf, 'b', doc->text.len),
          "submitting Replace repaints the changed document");
    w->draw_content = draw_document;
    w->draw_header = draw_find_bar;
    menus_handle_command(CMD_REPLACE);
    menus_handle_command(CMD_UNDO);
}

static void
check_editor(void)
{
    int small, big;
    unsigned long before, after;
    PlatMemOwner owner;

    check(text_file("C:/SMALL.TXT", 8) && text_file("C:/BIG.TXT", 20 * 1024),
          "create text fixtures");
    small = editor_open_path("C:/SMALL.TXT");
    before = app_bytes("Text Editor");
    big = editor_open_path("C:/BIG.TXT");
    after = app_bytes("Text Editor");
    owner = small >= 0 ? open_app_owner("EDITOR.APP", "Text Editor") : PLAT_MEM_SHARED;
    check(plat_mem_owner_bytes(owner) >= 20 * 1024,
          "the editor's SDK handle owns its text buffer");
    check(small >= 0 && big >= 0 && small != big && before
              && after >= before + 20 * 1024,
          "opening a 20 KiB text file increases the editor row");
    fprintf(report, "Editor with one file: %lu bytes, with two files: %lu bytes\n",
            before, after);
    close_app_window(big);
    check(app_bytes("Text Editor") == before,
          "closing the second document drops its charge");
    if (small >= 0) {
        check_editor_menu(small);
        check_find_paint(&ui_get()->windows[small]);
    }
    close_app_window(small);
    check(app_bytes("Text Editor") == 0 && plat_mem_owner_bytes(owner) == 0,
          "closing the last document clears the editor row and its allocations");
}

static void
check_picture(void)
{
    const PicCodec *codec;
    unsigned long long baseline, shared;
    unsigned long before, after, with_two, remaining;
    PlatMemOwner owner;
    int first, second;

    check(picture_file("C:/SMALL.BMP", 8) && picture_file("C:/BIG.BMP", 128)
              && picture_file("C:/OTHER.BMP", 128),
          "create picture fixtures");
    baseline = plat_block_direct_bytes();
    if (pic_codec_acquire(PIC_FMT_BMP, &codec) != 0) {
        check(0, "acquire the shared decoder");
        return;
    }
    shared = plat_block_direct_bytes();
    check(app_bytes("Picture Viewer") == 0,
          "acquiring a shared decoder does not charge it to the viewer");
#ifdef __DJGPP__
    check(shared > baseline, "the DOS decoder occupies a shared DPMI block");
#endif
    first = picture_open_path("C:/SMALL.BMP");
    before = app_bytes("Picture Viewer");
    check(first >= 0 && before
              && picture_replace_path(&ui_get()->windows[first], "C:/BIG.BMP"),
          "replace the displayed picture in the same window");
    after = app_bytes("Picture Viewer");
    owner =
        first >= 0 ? open_app_owner("PICTURE.APP", "Picture Viewer") : PLAT_MEM_SHARED;
    check(plat_mem_owner_bytes(owner) >= 16000,
          "the viewer's SDK handle owns the decoded pixels after a direct callback");
    check(plat_mem_current_owner() == PLAT_MEM_SHARED,
          "picture decoding restores the caller's scope");
    check(after >= before + 16000,
          "larger decoded pixels increase the existing viewer row");
    fprintf(report,
            "Viewer with small picture: %lu bytes, with large picture: %lu bytes\n",
            before, after);
    second = picture_open_path("C:/OTHER.BMP");
    with_two = app_bytes("Picture Viewer");
    check(second >= 0 && second != first && with_two >= after + 16000,
          "another window adds a pixel buffer to the same viewer row");
    close_app_window(second);
    remaining = app_bytes("Picture Viewer");
    check(remaining >= after && with_two >= remaining + 16000,
          "closing the second window drops its pixels and preserves the first window");
    check(text_file("C:/BROKEN.BMP", 40 * 1024)
              && picture_open_path("C:/BROKEN.BMP") < 0
              && app_bytes("Picture Viewer") == remaining,
          "a failed picture load releases its buffers and preserves the open picture");
    close_app_window(first);
    check(app_bytes("Picture Viewer") == 0 && plat_mem_owner_bytes(owner) == 0,
          "closing the last window clears the viewer row and its allocations");
    check(plat_block_direct_bytes() == shared,
          "an outstanding reference keeps just the shared decoder loaded");
    pic_codec_release(PIC_FMT_BMP);
    check(plat_block_direct_bytes() == baseline,
          "the final reference releases the shared decoder");
}

static void
viewer_key(UiWindow *w, int key, int mods)
{
    GrEvent ev = {0};

    ev.type = GREV_KEY;
    ev.p1 = key;
    ev.p2 = GRKEY_KEYCODE;
    ev.kbstat = mods;
    if (!w->capture_key(w, &ev)) {
        if (!ui_menu_handle_key(&ev)) {
            w->event_content(w, &ev);
        }
    }
}

static void
check_comments(void)
{
    const char *path = "C:/COMTEST/NOTE.TXT";
    FsDescription d;
    UiWindow *w;
    int slot;

    check(!fs_mkdir("C:/", "COMTEST") && text_file(path, 4), "create comment fixture");
    app_info_show(path);
    slot = ui_window_front();
    if (slot < 0) {
        check(0, "open Info");
        return;
    }
    w = &ui_get()->windows[slot];
    ui_draw_window_chrome(w, 1);
    viewer_key(w, GrKey_Tab, GRKBS_SHIFT);
    check(ui_active_edit_field(ui_get()) && !ui_active_edit_field(ui_get())->readonly,
          "Info focuses editable comment");
    {
        UiTextArea *area = (UiTextArea *)ui_active_edit_field(ui_get());
        int x, y, width, height, i;

        ui_window_content_rect(w, &x, &y, &width, &height);
        x += width / 2;
        y += height - 17 - 1;
        check(GrPixel(x, y - 10) == GrBlack() && GrPixel(x, y - 5) == GrWhite()
                  && GrPixel(x, y - 75) == GrBlack(),
              "Comment field has a 10 px bottom inset");
        for (i = 0; i < 5; i++) {
            viewer_key(w, GrKey_Return, 0);
        }
        check(area && area->top == 0, "six comment lines fit without scrolling");
        viewer_key(w, GrKey_Return, 0);
        check(area && area->top == 1, "seventh comment line scrolls");
        for (i = 0; i < 6; i++) {
            viewer_key(w, GrKey_BackSpace, 0);
        }
    }
    viewer_key(w, 'A', 0);
    viewer_key(w, GrKey_Return, 0);
    viewer_key(w, 'B', 0);
    viewer_key(w, GrKey_Tab, 0);
    check(!desc_load(path, &d) && !d.present, "Tab stays in Info without writing");
    viewer_key(w, GrKey_Control_S, GRKBS_CTRL);
    check(!desc_load(path, &d) && !strcmp(d.text, "A\nB"), "force save multiline");
    viewer_key(w, GrKey_Tab, GRKBS_SHIFT);
    viewer_key(w, 'C', 0);
    viewer_key(w, GrKey_Control_Z, GRKBS_CTRL);
    viewer_key(w, GrKey_Control_Y, GRKBS_CTRL);
    ui_focus_desktop();
    check(!desc_load(path, &d) && !strcmp(d.text, "A\nBC"),
          "desktop focus saves changes");
    ui_window_raise(slot);
    viewer_key(w, 'D', 0);
    app_info_show("C:/COMTEST");
    check(!desc_load(path, &d) && !strcmp(d.text, "A\nBCD"),
          "new window saves comment");
    ui_close_window(ui_window_front());
    ui_window_raise(slot);
    viewer_key(w, 'E', 0);
    {
        char host[PLAT_PATH_N];

        check(!plat_host_path("C:/COMTEST/DESCRIPT.ION", host, sizeof(host))
                  && !plat_set_readonly(host, 1),
              "protect index while editing");
        ui_focus_desktop();
        check(!desc_load(path, &d) && !strcmp(d.text, "A\nBCD") && w->in_use,
              "failed blur keeps original");
        ui_window_raise(slot);
        check(!ui_close_window(slot) && w->in_use, "cancel failed close keeps draft");
        check(!plat_set_readonly(host, 0), "unlock comment file for retry");
    }
    ui_close_window(slot);
    check(!desc_load(path, &d) && !strcmp(d.text, "A\nBCDE"), "close saves comment");
    app_info_show(path);
    slot = ui_window_front();
    if (slot < 0) return;
    w = &ui_get()->windows[slot];
    viewer_key(w, GrKey_Tab, GRKBS_SHIFT);
    viewer_key(w, GrKey_Control_A, GRKBS_CTRL);
    viewer_key(w, GrKey_Delete, 0);
    check(app_info_save_all() && !desc_load(path, &d) && !d.present,
          "quit saves and removes empty index");
    ui_close_window(slot);
}

static void
answer_percent(void)
{
    UiState *ui = ui_get();

    if (ui->dialog.has_field) {
        strcpy(ui->dialog.field, "50");
        ui->dialog.result = 2;
    }
    ui->dialog_open = 0;
}

static int
hex_cell_has_ink(int x, int y, int column)
{
    int dx, dy;

    for (dy = 1; dy <= 14; dy++) {
        for (dx = 0; dx < 8; dx++) {
            if (GrPixel(x + 4 + column * 8 + dx, y + dy) == GrBlack()) return 1;
        }
    }
    return 0;
}

static void
check_viewer_info(UiWindow *w, int keyboard)
{
    Viewer *v = w->model;
    UiWindow *info;
    int slot;

    if (keyboard) {
        viewer_key(w, GrKey_Control_I, GRKBS_CTRL);
    } else {
        menus_handle_command(CMD_GET_INFO);
    }
    slot = ui_window_front();
    info = slot >= 0 ? &ui_get()->windows[slot] : NULL;
    check(info && info->context_tag == HELP_INFO && info->location
              && info->location(info)
              && !plat_pathcasecmp(info->location(info), v->path),
          "Viewer opens Info for the currently displayed file");
    if (info && info->context_tag == HELP_INFO) {
        close_app_window(slot);
    }
    menus_apply_front();
    check(viewer_front() == w, "closing Info returns to the same Viewer");
}

static void
check_viewer_header(UiWindow *w)
{
    int x, y, width, height, right, field, i;
    int centers[4];

    ui_window_content_rect(w, &x, &y, &width, &height);
    right = w->x + w->w - 8;
    field = w->x + 54;
    centers[0] = field + 10;
    centers[1] = right - 114;
    centers[2] = right - 62;
    centers[3] = right - 18;
    ui_draw_window_chrome(w, 1);
    for (i = 0; i < 4; i++) {
        check(GrPixel(centers[i], y + 3) == GrBlack()
                  && GrPixel(centers[i], y + 14) == GrBlack()
                  && GrPixel(centers[i], y + 15) == GrWhite(),
              "Viewer field and buttons align above the double rule");
    }
    check(w->ibeam_at(w, field, y + 3) && !w->ibeam_at(w, field - 1, y + 3)
              && !w->ibeam_at(w, field, y + 15),
          "Viewer Search hit area matches the editor field position");
}

static void
check_viewer(void)
{
    FILE *f;
    UiWindow *w;
    Viewer *v;
    PlatMemOwner owner;
    int other;
    int slot, x, y, width, height, i, vx, vy, vh, live;
    char copied[8];
    unsigned long bytes;
    GrEvent ev = {0};

    f = fixture("C:/VIEW1.BIN");
    check(f != NULL, "create Viewer binary fixture");
    if (!f) return;
    fputs("abc\r\n", f);
    for (i = 5; i < 4094; i++) {
        fputc(i == 511 ? 0 : 'a', f);
    }
    fwrite("Np12\0\032Np12", 1, 10, f);
    for (i = 0; i < 10000; i++) {
        fputs("word\n", f);
    }
    fclose(f);
    check(text_file("C:/VIEW2.BIN", 0), "create empty neighbor");
    f = fixture("C:/VIEW3.DAT");
    if (f) {
        for (i = 0; i < 512; i++) {
            fputc('a', f);
        }
        fputc(0, f);
        fclose(f);
    }
    f = fixture("C:/VIEW4.DOC");
    if (f) {
        fwrite("\320\317\021\340\241\261\032\341", 1, 8, f);
        fclose(f);
    }
    check(menus_shortcut_command(GrKey_F3) == CMD_VIEWER, "Finder F3 opens Viewer");
    menus_apply_front();
    for (i = 0; i < ui_get()->menus[1].nitems; i++) {
        if (ui_get()->menus[1].items[i].command == CMD_VIEWER) break;
    }
    check(i < ui_get()->menus[1].nitems
              && !strcmp(ui_get()->menus[1].items[i].label, "View file"),
          "Finder File menu names the command View file");
    check(i < ui_get()->menus[1].nitems && ui_get()->menus[1].items[i].disabled,
          "View file is disabled without a desktop selection");
    check(app_catalog_cached("VIEWER.APP", NULL, 0), "Viewer is in Applications");
    check(!app_module_loaded(VIEWER_APP_ID), "catalog lookup leaves Viewer unloaded");
    menus_handle_command(menus_shortcut_command(GrKey_F3));
    check(!app_module_loaded(VIEWER_APP_ID), "F3 ignores an empty selection");
    slot = viewer_open("C:/VIEW1.BIN");
    check(slot >= 0, "open a binary file in Viewer");
    if (slot < 0) return;
    w = &ui_get()->windows[slot];
    v = w->model;
    check(!strcmp(w->title, "Viewer - VIEW1.BIN"),
          "Viewer title shows only the filename");
    menus_apply_front();
    check(strcmp(ui_get()->menu_context, "Viewer") == 0,
          "the active Viewer owns the menu title");
    owner = open_app_owner(VIEWER_APP_ID, "Viewer");
    bytes = app_bytes("Viewer");
    check(app_module_loaded(VIEWER_APP_ID) && owner != PLAT_MEM_SHARED
              && plat_mem_owner_bytes(owner) == sizeof(*v),
          "Viewer provider owns its window data");
    check(bytes >= sizeof(*v) && v->size == 54104 && v->base == 0 && v->starts[1] == 80
              && v->percent < 100,
          "Viewer keeps only a bounded block and viewport offsets");
    check(strcmp(ui_get()->menus[3].title, "Options") == 0 && app_menu_owner() != 0
              && app_menu_checked(CMD_VIEWER_BINARY) == 1
              && ui_get()->menus[3].items[4].disabled,
          "the bundle menu checks Binary view and disables Text Wrap");
    ui_draw_window_chrome(w, 1);
    check(v->base == 0, "painting the first page reads only the first block");
    viewer_key(w, '3', 0);
    viewer_key(w, GrKey_Down, 0);
    check(v->mode == CMD_VIEWER_HEX && v->top == 16, "hex arrow advances 16 bytes");
    ui_window_scroll_rect(w, &x, &y, &width, &height);
    ui_draw_window_chrome(w, 1);
    check(ui_get()->menus[1].items[0].command == CMD_OPEN
              && ui_get()->menus[1].items[1].command == CMD_GET_INFO
              && !strcmp(ui_get()->menus[1].items[1].label, "File information")
              && menus_shortcut_command(GrKey_Control_I) == CMD_GET_INFO,
          "File information follows Open and uses Ctrl+I");
    check(!v->searching && w->fixed_top == 20 && !w->ibeam_at(w, x + 60, y - 10),
          "Viewer keeps Search hidden until Find");
    check(GrPixel(x + 10, y - 3) == GrBlack() && GrPixel(x + 10, y - 2) == GrWhite()
              && GrPixel(x + 10, y - 1) == GrBlack(),
          "Viewer header has the Files window double rule");
    vx = x + width;
    vy = y + height;
    check(GrPixel(vx + 5, vy - 1) == GrWhite() && GrPixel(vx + 5, vy) == GrBlack()
              && GrPixel(vx - 1, vy + 5) == GrWhite()
              && GrPixel(vx, vy + 5) == GrBlack(),
          "Viewer scrollbars share single edges with the grow box");
    check(GrPixel(w->x + 1, vy + 6) == GrWhite()
              && GrPixel(vx - 6, w->y + w->h - 2) == GrWhite()
              && GrPixel(w->x + w->w - 2, vy - 6) == GrWhite()
              && GrPixel(w->x + w->w - 2, w->y + w->h - 2) == GrWhite(),
          "Viewer uses the outer frame for scrollbar and grow box borders");
    menus_handle_command(CMD_FIND);
    check(v->searching && w->ibeam_at(w, x + 60, y - 10),
          "Edit Find reveals Search beside the percentage");
    check_viewer_info(w, FINDER_TRUE);
    check(v->searching && v->focus == QUERY && v->top == 16,
          "Ctrl+I preserves search focus and the file position");
    check_viewer_header(w);
    viewer_key(w, GrKey_Tab, GRKBS_SHIFT);
    viewer_key(w, GrKey_Tab, 0);
    check(v->focus == QUERY, "Tab goes directly from the file to Search");
    viewer_key(w, GrKey_Control_F, GRKBS_CTRL);
    viewer_key(w, GrKey_Tab, 0);
    check(!v->searching && v->focus == PERCENT && !w->ibeam_at(w, x + 60, y - 10),
          "hidden Search leaves only the percentage in the header focus order");
    viewer_key(w, GrKey_Control_F, GRKBS_CTRL);
    viewer_key(w, GrKey_Tab, 0);
    viewer_key(w, GrKey_Tab, 0);
    check(v->focus == FIND_NEXT, "both match buttons follow the Search field");
    menus_handle_command(CMD_FIND);
    for (i = 34; i <= 60; i += 26) {
        check(!hex_cell_has_ink(x, y, i - 1) && hex_cell_has_ink(x, y, i)
                  && !hex_cell_has_ink(x, y, i + 1),
              "hex divider has a blank cell on each side");
    }
    ev.type = GREV_MOUSE;
    ev.p1 = GRMOUSE_LB_PRESSED;
    ev.p2 = x + 4 + 36 * 8;
    ev.p3 = y + 4;
    w->event_content(w, &ev);
    ev.type = GREV_MMOVE;
    ev.p2 = x + 4 + 71 * 8;
    w->event_content(w, &ev);
    ui_get()->tracking = UI_TRACK_NONE;
    check(v->anchor == 24 && v->caret == 25,
          "second hex group and character column select the same byte");
    v->anchor = v->caret = 0;
    w->on_wheel(w, x, y, 0, 1);
    check(v->top == 64, "wheel advances three rows");
    ui_vscroll_rect(w, &vx, &vy, &vh);
    ui_scroll_press(w, vx + 6, vy + vh - 6);
    ui_scroll_arrow_up();
    check(v->top == 80, "scrollbar arrow steps one file row");
    live = ui_live_scroll();
    ui_set_live_scroll(0);
    viewer_key(w, GrKey_Home, 0);
    ui_scroll_press(w, vx + 6, vy + UI_ARROW + 4);
    ui_scroll_move(vx + 6, vy + vh - UI_ARROW);
    check(v->top == 0 && w->scroll_y == 0, "deferred thumb preserves the page");
    ui_scroll_release();
    ui_get()->tracking = UI_TRACK_NONE;
    w->draw_header(w);
    check(v->percent == 100, "releasing the thumb reaches the last page");
    ui_set_live_scroll(live);
    viewer_key(w, GrKey_End, 0);
    check(v->percent == 100 && v->end == v->size, "End fills final page");
    ui_draw_window_chrome(w, 1);
    ui_get()->handlers.idle_tick = answer_percent;
    ev.type = GREV_MOUSE;
    ev.p1 = GRMOUSE_LB_PRESSED;
    ev.p2 = w->x + w->w - 20;
    ev.p3 = y - 10;
    w->event_content(w, &ev);
    ev.p1 = GRMOUSE_LB_RELEASED;
    ui_get()->tracking = UI_TRACK_NONE;
    w->event_content(w, &ev);
    check(v->top == (v->size / 2 / 16) * 16, "clicking the percentage opens Go to");
    viewer_key(w, GrKey_Home, 0);
    viewer_key(w, GrKey_Control_G, GRKBS_CTRL);
    ui_get()->handlers.idle_tick = dismiss_alert;
    check(v->top == (v->size / 2 / 16) * 16, "Go to 50 percent aligns the hex row");
    viewer_key(w, GrKey_Home, 0);
    viewer_key(w, GrKey_Control_F, GRKBS_CTRL);
    for (i = 0; i < 4; i++) {
        viewer_key(w, "Np12"[i], 0);
    }
    viewer_key(w, GrKey_Return, 0);
    check(v->searching && v->anchor == 4094 && v->caret == 4098,
          "search captures shortcut letters and matches across a block");
    viewer_key(w, GrKey_Return, 0);
    check(v->anchor == 4100, "next match after NUL and Ctrl-Z");
    viewer_key(w, GrKey_Return, GRKBS_SHIFT);
    check(v->anchor == 4094, "reverse search spans block boundary");
    viewer_key(w, GrKey_Return, GRKBS_SHIFT);
    check(v->anchor == 4100, "Previous wraps to the final match");
    viewer_key(w, GrKey_Return, 0);
    check(v->anchor == 4094, "Next wraps to the first match");
    viewer_key(w, GrKey_Escape, 0);
    viewer_key(w, GrKey_Control_C, GRKBS_CTRL);
    check(!v->searching && plat_clip_get(copied, sizeof(copied)) == 4
              && !memcmp(copied, "Np12", 4),
          "copy selected source text from hex");
    viewer_key(w, GrKey_Control_A, GRKBS_CTRL);
    check(v->anchor == 0 && v->caret == v->size && app_bytes("Viewer") == bytes,
          "Select All stores a range without loading the file");
    viewer_key(w, GrKey_Control_C, GRKBS_CTRL);
    check(plat_clip_get(copied, sizeof(copied)) == 4 && !memcmp(copied, "Np12", 4),
          "oversize copy preserves the clipboard");
    viewer_key(w, GrKey_Home, 0);
    viewer_key(w, '1', 0);
    w->w = w->min_w;
    w->h = w->min_h;
    viewer_key(w, GrKey_Control_F, GRKBS_CTRL);
    check_viewer_header(w);
    check(v->starts[1] == 5 && v->starts[2] == 5 + v->cols && w->fixed_top == 20
              && w->ibeam_at(w, x + 60, y - 10) && !w->ibeam_at(w, x + 12, y - 10),
          "CRLF, text wrap and search cursor at minimum size");
    viewer_key(w, GrKey_Escape, 0);
    menus_handle_command(CMD_VIEWER_WRAP);
    check(!v->wrap && v->starts[2] == 4109 && w->content_w > width,
          "unwrapped text exposes horizontal scrolling");
    ev.type = GREV_MOUSE;
    ev.p1 = GRMOUSE_LB_PRESSED;
    ev.p2 = x + 4;
    ev.p3 = y + 4;
    w->event_content(w, &ev);
    ev.type = GREV_MMOVE;
    ev.p2 += 24;
    w->event_content(w, &ev);
    ui_get()->tracking = UI_TRACK_NONE;
    check(v->anchor == 0 && v->caret == 3, "drag selects three characters");
    viewer_key(w, 'n', 0);
    check(!strncmp(w->title, "Viewer - ", 9) && !strcmp(w->title + 9, v->path + 3)
              && !plat_pathcasecmp(v->path, "C:/VIEW2.BIN"),
          "Viewer title follows the next file");
    check(v->size == 0 && v->percent == 100 && v->caret == 0,
          "next file clears selection and handles empty data");
    check(v->mode == CMD_VIEWER_TEXT, "empty files use Text view");
    check_viewer_info(w, FINDER_FALSE);
    viewer_key(w, 'n', 0);
    check(v->size == 513 && v->mode == CMD_VIEWER_TEXT,
          "a NUL after the text sample does not change the initial view");
    viewer_key(w, 'n', 0);
    check(v->size == 8 && v->mode == CMD_VIEWER_BINARY,
          "an OLE document uses Binary view even without a NUL");
    viewer_key(w, 'p', 0);
    check(v->mode == CMD_VIEWER_TEXT, "previous file detects text again");
    viewer_key(w, 'p', 0);
    viewer_key(w, 'p', 0);
    check(v->mode == CMD_VIEWER_BINARY && v->size == 54104
              && app_bytes("Viewer") == bytes,
          "previous file reuses the bounded Viewer window");
    check(viewer_open("C:/ABSENT.BIN") < 0 && app_bytes("Viewer") == bytes,
          "failed open releases its allocations");
    check(text_file("C:/PLAIN.TXT", 24), "create plain text fixture");
    other = finder_open_app("C:/PLAIN.TXT", VIEWER_APP_ID, FINDER_FALSE);
    menus_apply_front();
    check(other >= 0 && app_menu_checked(CMD_VIEWER_TEXT) == 1
              && !ui_get()->menus[3].items[4].disabled,
          "Open With starts a plain file in Text view");
    check(other >= 0 && other != slot && app_module_loaded(VIEWER_APP_ID)
              && plat_mem_owner_bytes(owner) == 2 * sizeof(*v),
          "two windows share the loaded Viewer provider");
    close_app_window(other);
    check(app_module_loaded(VIEWER_APP_ID) && app_bytes("Viewer") == bytes,
          "closing one window keeps Viewer loaded");
    close_app_window(slot);
    check(!app_module_loaded(VIEWER_APP_ID) && !app_bytes("Viewer")
              && !plat_mem_owner_bytes(owner),
          "closing the final window unloads Viewer and releases its memory");
    ui_focus_desktop();
    menus_apply_front();
    check(app_menu_owner() == 0 && app_menu_checked(CMD_VIEWER_TEXT) == -1
              && menus_shortcut_command('3') != CMD_VIEWER_HEX,
          "closing Viewer restores Finder routing without bundle callbacks");

    f = fixture("C:/VIEW.EXE");
    if (f) {
        fseek(f, 800000, SEEK_SET);
        fputc('x', f);
        fclose(f);
    }
    slot = finder_open_app("C:/VIEW.EXE", VIEWER_APP_ID, FINDER_FALSE);
    check(slot >= 0, "view a program as data");
    if (slot < 0) return;
    w = &ui_get()->windows[slot];
    w->w = 400;
    w->h = 220;
    viewer_key(w, '1', 0);
    menus_handle_command(CMD_VIEWER_WRAP);
    viewer_key(w, '3', 0);
    viewer_key(w, GrKey_End, 0);
    viewer_key(w, GrKey_Right, 0);
    viewer_key(w, GrKey_Control_F, GRKBS_CTRL);
    check(session_save_enabled(1) == 0 && session_save_windows() == 0,
          "save Viewer window with Remember open windows");
    close_app_window(slot);
    check(assoc_store("EXE", "EDITOR.APP") == 0,
          "change the association before restoring the saved Viewer");

    session_load();
    session_restore();
    w = viewer_front();
    v = w ? w->model : NULL;
    check(v && !strcmp(v->path, "C:/VIEW.EXE") && v->mode == CMD_VIEWER_HEX && !v->wrap
              && !v->searching && v->top > 790000 && v->end == v->size
              && w->scroll_x == 16 && w->w == 400 && w->h == 220,
          "restore Viewer without launching the file or restoring Search");
    if (w) close_app_window(ui_window_front());
    check(assoc_store("EXE", NULL) == 0, "clear the test association");
    check(session_save_enabled(0) == 0, "disable remembered windows after Viewer test");
    menus_apply_front();
}

static void
click_list_header(UiWindow *w, int x, int y)
{
    GrEvent ev = {0};

    ev.type = GREV_MOUSE;
    ev.p1 = GRMOUSE_LB_PRESSED;
    ev.p2 = x;
    ev.p3 = y;
    w->event_content(w, &ev);
    ui_draw_window_chrome(w, 1);
}

static int
sort_triangle_at(int right, int y, int descending)
{
    int x, row, half;

    for (row = 0; row < 3; row++) {
        half = descending ? 2 - row : row;
        for (x = -2; x <= 2; x++) {
            if (GrPixel(right - 7 + x, y + 6 + row)
                != (abs(x) <= half ? GrBlack() : GrWhite())) {
                return 0;
            }
        }
    }
    return 1;
}

static void
check_search_kind(UiWindow *w, int location_width, int date_width)
{
    int x, y, width, height, date, kind, row, col, match = 1;

    ui_window_content_rect(w, &x, &y, &width, &height);
    ui_draw_window_chrome(w, 1);
    check(GrPixel(x + width - 1, y + height - UI_GROWBOX - 6) == GrWhite()
              && GrPixel(x + width - 5, y + height - UI_GROWBOX - 1) == GrWhite()
              && GrPixel(x + width - 5, y + height - UI_GROWBOX) == GrBlack()
              && GrPixel(x + width - UI_GROWBOX, y + height - 5) == GrBlack(),
          "Search shares the down arrow border and keeps the grow box left edge");
    date = x + width - UI_SCROLL_W - location_width - date_width;
    kind = date - UI_LIST_COL_KIND;
    y += 8 + 3 * 24 + 4 + UI_BTN_H + 16 + 2 + UI_LIST_HEADER_H + 4;
    ui_text_face(UI_FONT_PC6X8, 0, 0, "QuickTime movie", GrWhite(), GrBlack());
    for (row = 0; row < 8; row++) {
        for (col = 0; col < 15 * 6; col++) {
            if (GrPixel(kind + 4 + col, y + row) != GrPixel(col, row)) {
                match = 0;
            }
        }
        if (GrPixel(kind, y + row) != GrBlack()
            || GrPixel(date, y + row) != GrBlack()) {
            match = 0;
        }
    }
    check(match, "selected Search hit shows the full folder Kind at the same width");
}

static int
hidden_icon_matches(UiWindow *w, int list, int selected)
{
    FolderView *view = w->model;
    const UiIcon *icon = icon_for_name(0, "HIDE.TXT", "C:/VIS/SUB/HIDE.TXT");
    int x, y, width, height, dx, dy, skipped = 0, kept = 0;
    int size = list ? ICON_SMALL : ICON_SIZE;
    GrColor bg = list && selected ? GrBlack() : GrWhite();
    GrColor pixel;

    ui_draw_window_chrome(w, 1);
    ui_window_content_rect(w, &x, &y, &width, &height);
    x += list ? 2 : view->ents[0].x;
    y += list ? UI_LIST_HEADER_H : view->ents[0].y;
    GrFilledBox(0, 0, size - 1, size - 1, bg);
    if (list) {
        ui_icon_blit16(0, 0, icon, selected);
    } else {
        ui_icon_blit(0, 0, icon, selected);
    }
    for (dy = 0; dy < size; dy++) {
        for (dx = 0; dx < size; dx++) {
            pixel = GrPixel(dx, dy);
            if ((dx + dy) & 1) {
                skipped += pixel != bg;
                GrPlot(dx, dy, bg);
            } else {
                kept += pixel != bg;
            }
        }
    }
    ui_draw_icon_lock_badge(0, 0, size, selected);
    for (dy = 0; dy < size; dy++) {
        for (dx = 0; dx < size; dx++) {
            if (GrPixel(x + dx, y + dy) != GrPixel(dx, dy)) return 0;
        }
    }
    return kept && skipped;
}

static void
check_hidden_files(void)
{
    char host[PLAT_PATH_N];
    FolderView *a, *b;
    int first, second;

    check(!fs_mkdir("C:/", "VIS") && !fs_mkdir("C:/VIS", "SUB")
              && text_file("C:/VIS/KEEP.TXT", 1) && text_file("C:/VIS/SUB/HIDE.TXT", 1)
              && !plat_host_path("C:/VIS/SUB", host, sizeof(host))
              && !plat_set_attrs(host, PLAT_ATTR_HIDDEN)
              && !plat_host_path("C:/VIS/SUB/HIDE.TXT", host, sizeof(host))
              && !plat_set_attrs(host, PLAT_ATTR_HIDDEN | PLAT_ATTR_RDONLY),
          "create hidden read-only file and hidden folder");
    first = app_open_folder("C:/VIS", 20, 32);
    second = app_open_folder("C:/VIS/SUB", 40, 52);
    check(first >= 0 && second >= 0, "open two visibility fixtures");
    if (first < 0 || second < 0) return;
    a = ui_get()->windows[first].model;
    b = ui_get()->windows[second].model;
    check(!app_view_checked(CMD_SHOW_HIDDEN) && a->n == 1 && b->n == 0
              && a->data->listing.n == 2 && b->data->listing.n == 1,
          "default hides files and folders without losing underlying records");
    if (a->n) {
        folder_state_click_sel(a, 0, 0, 0);
    }
    menus_handle_command(CMD_VIEW_LIST);
    menus_handle_command(CMD_SHOW_HIDDEN);
    check(app_view_checked(CMD_SHOW_HIDDEN) && a->n == 2 && b->n == 1
              && folder_state_sel_count(a) == 1 && b->view == 1,
          "show hidden updates both windows and retains visible selection");
    if (b->n) {
        check(hidden_icon_matches(&ui_get()->windows[second], 1, 0),
              "hidden list icon skips alternate pixels under a solid lock");
        folder_state_click_sel(b, 0, 0, 0);
        check(hidden_icon_matches(&ui_get()->windows[second], 1, 1),
              "hidden list icon retains selection inversion");
        menus_handle_command(CMD_VIEW_ICON);
        check(hidden_icon_matches(&ui_get()->windows[second], 0, 1),
              "hidden large icon retains selection inversion");
    }
    close_app_window(second);
    second = app_open_folder("C:/VIS/SUB", 40, 52);
    if (second < 0) {
        check(0, "reopen hidden fixture");
        close_app_window(first);
        return;
    }
    b = ui_get()->windows[second].model;
    check(b->n == 1, "new window uses current visibility");
    if (b->n) {
        folder_state_click_sel(b, 0, 0, 0);
    }
    /* DJGPP unlink can remove an empty directory. */
    check(!fs_mkdir("C:/", "FINDER.BAK") && text_file("C:/FINDER.BAK/KEEP.TXT", 1),
          "block settings backup");
    menus_handle_command(CMD_SHOW_HIDDEN);
    check(app_view_checked(CMD_SHOW_HIDDEN) && a->n == 2 && b->n == 1,
          "failed settings save keeps visibility unchanged");
    check(!plat_host_path("C:/FINDER.BAK/KEEP.TXT", host, sizeof(host)) && !unlink(host)
              && !plat_host_path("C:/FINDER.BAK", host, sizeof(host)) && !rmdir(host),
          "allow settings save retry");
    menus_handle_command(CMD_SHOW_HIDDEN);
    check(!app_view_checked(CMD_SHOW_HIDDEN) && a->n == 1 && b->n == 0
              && b->primary == -1 && b->anchor == -1 && folder_state_sel_count(a) == 1,
          "hide removes invisible selection and keeps visible selection");
    close_app_window(second);
    close_app_window(first);
}

static void
check_list_kind(void)
{
    UiWindow *w;
    int slot, search, x, y, width, height, date, row, col, clear = 1, match = 1;

    if (fs_mkdir("C:/", "KINDS") || !text_file("C:/KINDS/CLIP.MOV", 1)) {
        check(0, "create QuickTime list fixture");
        return;
    }
    slot = app_open_folder("C:/KINDS", 20, 32);
    check(slot >= 0, "open QuickTime list fixture");
    if (slot < 0) return;
    w = &ui_get()->windows[slot];
    menus_handle_command(CMD_VIEW_LIST);
    menus_handle_command(CMD_VIEW_NAME);
    ui_window_content_rect(w, &x, &y, &width, &height);
    ui_draw_window_chrome(w, 1);
    date = x + width - UI_LIST_COL_DATE;
    y += UI_LIST_HEADER_H + 4;
    ui_text_face(UI_FONT_PC6X8, 0, 0, "QuickTime movie", GrBlack(), GrWhite());
    for (row = y; row < y + 8; row++) {
        for (col = 0; col < 15 * 6; col++) {
            if (GrPixel(date - UI_LIST_COL_KIND + 4 + col, row)
                != GrPixel(col, row - y)) {
                match = 0;
            }
        }
        for (col = date; col < date + 4; col++) {
            if (GrPixel(col, row) != (col == date ? GrBlack() : GrWhite())) {
                clear = 0;
            }
        }
    }
    check(match, "folder shows the complete QuickTime movie label");
    check(clear, "QuickTime kind leaves date divider and padding intact");
    app_search();
    search = ui_window_front();
    check(app_search_front_is(), "open Search in the movie folder");
    if (app_search_front_is()) {
        w = &ui_get()->windows[search];
        viewer_key(w, '*', 0);
        viewer_key(w, GrKey_Return, 0);
        check(app_search_can_locate(), "Search selects the movie");
        check_search_kind(w, 168, UI_LIST_COL_DATE);
        w->w = w->min_w;
        check_search_kind(w, 80, 48);
        close_app_window(search);
    }
    close_app_window(slot);
}

static void
check_window_limits(void)
{
    UiState *ui;
    UiMenu *menu;
    int slots[UI_MAX_WINDOWS], i, n;
    char path[32];

    ui = ui_get();
    n = 0;
    for (i = 0; i < APP_MAX_FOLDER_WINDOWS; i++) {
        snprintf(path, sizeof(path), "C:/POOL%d", i);
        if (fs_mkdir("C:/", path + 3) != 0) break;
        slots[n] = app_open_folder(path, 20, 32);
        if (slots[n] < 0) break;
        n++;
    }
    check(n == 16 && app_open_folder("C:/", 20, 32) < 0,
          "sixteen distinct folders open and the next is refused");
    while (n < UI_MAX_WINDOWS) {
        slots[n] = app_window_create(UI_WK_DIALOG, "Test", 20, 32, 200, 120);
        if (slots[n] < 0) break;
        n++;
    }
    check(n == 32 && app_window_create(UI_WK_DIALOG, "Extra", 20, 32, 200, 120) < 0,
          "the thirty-third window is refused");
    menus_sync_windows();
    for (i = 0; i < ui->nmenus; i++) {
        if (strcmp(ui->menus[i].title, "Window") == 0) break;
    }
    menu = i < ui->nmenus ? &ui->menus[i] : NULL;
    check(menu && n == 32 && menu->nitems == n + 3
              && menu->items[n + 2].command == CMD_WINDOW_BASE + slots[0],
          "Window menu includes the oldest window at capacity");
    if (n > 0) {
        close_app_window(slots[0]);
        slots[0] = app_open_folder("C:/", 20, 32);
        check(slots[0] >= 0, "closing a folder frees both slots for reuse");
    }
    while (n > 0) {
        close_app_window(slots[--n]);
    }
    menus_sync_windows();
}

static void
check_list_headers(void)
{
    UiWindow *w;
    FolderView *folder;
    int slot, x, y, width, height, right, name_right, loc, px;

    slot = app_open_folder("C:/", 20, 32);
    check(slot >= 0, "open a folder to check list headers");
    if (slot >= 0) {
        w = &ui_get()->windows[slot];
        folder = w->model;
        menus_handle_command(CMD_VIEW_SIZE);
        check(folder->view == 0 && folder->sort == 1 && folder->sort_dir == 0
                  && app_view_checked(CMD_VIEW_ICON) && app_view_checked(CMD_VIEW_SIZE),
              "sorting by Size keeps icon view and checks both active options");
        menus_handle_command(CMD_VIEW_SIZE);
        menus_handle_command(CMD_VIEW_LIST);
        check(folder->view == 1 && folder->sort == 1 && folder->sort_dir == 1
                  && app_view_checked(CMD_VIEW_LIST) && app_view_checked(CMD_VIEW_SIZE),
              "switching to List view keeps descending Size order");
        menus_handle_command(CMD_VIEW_NAME);
        ui_window_content_rect(w, &x, &y, &width, &height);
        right = x + width;
        name_right = right - UI_LIST_COL_SIZE - UI_LIST_COL_KIND - UI_LIST_COL_DATE;
        ui_draw_window_chrome(w, 1);
        check(sort_triangle_at(name_right, y, 0), "folder starts with Name ascending");
        click_list_header(w, right - 7, y + 7);
        check(sort_triangle_at(right, y, 0)
                  && GrPixel(name_right - 7, y + 7) == GrWhite()
                  && GrPixel(x + 4, y + 12) == GrWhite(),
              "folder moves the sort mark to Date, ascending");
        click_list_header(w, right - 7, y + 7);
        check(sort_triangle_at(right, y, 1), "folder reverses Date to descending");
        menus_handle_command(CMD_VIEW_ICON);
        check(folder->view == 0 && folder->sort == 3 && folder->sort_dir == 1,
              "switching to Icon view keeps descending Date order");
        close_app_window(slot);
        slot = app_open_folder("C:/", 20, 32);
        folder = slot >= 0 ? ui_get()->windows[slot].model : NULL;
        check(folder != NULL && folder->view == 0 && folder->sort == 3
                  && folder->sort_dir == 1,
              "reopening the folder restores its icon sort");
        close_app_window(slot);
    }

    app_search();
    slot = ui_window_front();
    check(slot >= 0, "open Search to check result headers");
    if (slot < 0) return;
    w = &ui_get()->windows[slot];
    w->w = w->min_w;
    w->h = w->min_h;
    ui_window_content_rect(w, &x, &y, &width, &height);
    right = x + width - UI_SCROLL_W;
    /* Top pad, three form rows, button gap and button, then the list gap. */
    y += 8 + 3 * 24 + 4 + UI_BTN_H + 16 + 2;
    click_list_header(w, right - 7, y + 7);
    loc = right - 1;
    while (loc > x && GrPixel(loc, y + 1) == GrWhite()) {
        loc--;
    }
    for (px = loc + 4; px < loc + 4 + 8 * 8; px++) {
        if (GrPixel(px, y + 12) != GrBlack()) break;
    }
    check(loc > x && px == loc + 4 + 8 * 8 && GrPixel(px, y + 12) == GrWhite(),
          "Search underlines all eight letters of Location at minimum width");
    check(sort_triangle_at(right, y, 0), "Search sorts Location ascending");
    click_list_header(w, right - 7, y + 7);
    check(sort_triangle_at(right, y, 1), "Search reverses Location to descending");
    close_app_window(slot);
}

static void
check_desktop_sort(void)
{
    char desk[FS_PATH_N], dir2[FS_PATH_N], dir10[FS_PATH_N];
    char big[FS_PATH_N], small[FS_PATH_N], host[PLAT_PATH_N];
    char *files[] = {big, small, dir2, dir10};
    FolderEntry visible[2];
    int count;
    UiState *ui = ui_get();
    const UiMenu *view = NULL;
    int i, first, drive_x, drive_y, trash_x, trash_y, trash;

    if (fs_desktop_path(desk, sizeof(desk)) != 0
        || fs_join(dir2, sizeof(dir2), desk, "DIR2") != 0
        || fs_join(dir10, sizeof(dir10), desk, "DIR10") != 0
        || fs_join(big, sizeof(big), desk, "A_BIG.TXT") != 0
        || fs_join(small, sizeof(small), desk, "Z_SMALL.TXT") != 0
        || fs_ensure_desktop() != 0 || fs_mkdir(desk, "DIR2") != 0
        || fs_mkdir(desk, "DIR10") != 0 || !text_file(big, 40)
        || !text_file(small, 3)) {
        check(0, "create desktop sort fixtures");
        return;
    }

    app_focus_desktop();
    desktop_rebuild();
    for (i = 0; i < ui->nmenus; i++) {
        if (strcmp(ui->menus[i].title, "View") == 0) {
            view = &ui->menus[i];
            break;
        }
    }
    check(view && view->items[0].command == CMD_VIEW_ICON && view->items[0].disabled
              && view->items[1].command == CMD_VIEW_LIST && view->items[1].disabled
              && view->items[2].separator && view->items[3].command == CMD_VIEW_NAME
              && !view->items[3].disabled && !view->items[4].disabled,
          "desktop View menu separates layouts from enabled sorts");
    check(view && view->nitems == 12 && view->items[7].separator
              && view->items[8].command == CMD_SHOW_HIDDEN && !view->items[8].disabled
              && view->items[9].command == CMD_SHOW_COMMENTS && !view->items[9].disabled
              && view->items[10].separator && view->items[11].command == CMD_REFRESH,
          "desktop enables Show hidden files and Show comments above Refresh");
    trash = ui->ndesk - 1;
    first = trash - 2;
    if (first < 3) {
        check(0, "desktop shows a drive, two folders, two files and Trash");
    } else {
        drive_x = ui->desk[0].x;
        drive_y = ui->desk[0].y;
        trash_x = ui->desk[trash].x;
        trash_y = ui->desk[trash].y;
        check(plat_pathcasecmp(app_desktop_item(first - 2)->path, dir2) == 0
                  && plat_pathcasecmp(app_desktop_item(first - 1)->path, dir10) == 0
                  && plat_pathcasecmp(app_desktop_item(first)->path, big) == 0,
              "desktop starts in natural Name order with folders first");
        ui->desk[first].selected = 1;
        menus_handle_command(CMD_VIEW_NAME);
        check(plat_pathcasecmp(app_desktop_item(first - 2)->path, dir10) == 0
                  && plat_pathcasecmp(app_desktop_item(first - 1)->path, dir2) == 0
                  && plat_pathcasecmp(app_desktop_item(first)->path, small) == 0
                  && plat_pathcasecmp(app_desktop_item(first + 1)->path, big) == 0,
              "desktop reverses both folders and files by Name");
        menus_handle_command(CMD_VIEW_SIZE);
        check(app_view_checked(CMD_VIEW_SIZE)
                  && plat_pathcasecmp(app_desktop_item(first)->path, small) == 0
                  && plat_pathcasecmp(app_desktop_item(first + 1)->path, big) == 0
                  && ui->desk[first + 1].selected,
              "desktop sorts files by Size and preserves the selected file");
        check(app_desktop_item(0)->volume && ui->desk[0].x == drive_x
                  && ui->desk[0].y == drive_y && app_desktop_item(trash)->is_trash
                  && ui->desk[trash].x == trash_x && ui->desk[trash].y == trash_y,
              "desktop sort keeps the drive and Trash in place");
        menus_handle_command(CMD_VIEW_SIZE);
        menus_handle_command(CMD_REFRESH);
        check(plat_pathcasecmp(app_desktop_item(first)->path, big) == 0
                  && ui->desk[first].selected
                  && plat_pathcasecmp(app_desktop_item(first + 1)->path, small) == 0,
              "desktop reverses Size and keeps the order after Refresh");
        check(!plat_host_path(dir2, host, sizeof(host))
                  && !plat_set_attrs(host, PLAT_ATTR_HIDDEN)
                  && !plat_host_path(small, host, sizeof(host))
                  && !plat_set_attrs(host, PLAT_ATTR_HIDDEN),
              "hide desktop folder and file");
        check(!fs_list_desktop(desk, visible, 2, &count, FINDER_FALSE) && count == 2,
              "hidden desktop items do not consume icon slots");
        desktop_rebuild();
        check(ui->ndesk == trash - 1
                  && !plat_pathcasecmp(app_desktop_item(first - 2)->path, dir10)
                  && !plat_pathcasecmp(app_desktop_item(first - 1)->path, big)
                  && ui->desk[first - 1].selected,
              "desktop filters hidden entries and keeps visible selection");
        menus_handle_command(CMD_SHOW_HIDDEN);
        check(app_view_checked(CMD_SHOW_HIDDEN) && ui->ndesk == trash + 1
                  && !plat_pathcasecmp(app_desktop_item(first + 1)->path, small),
              "desktop toggle restores hidden icons in sort order");
        check(ui->desk[first - 1].dithered && !ui->desk[first].dithered
                  && ui->desk[first + 1].dithered,
              "only hidden desktop folders and files are dithered");
        ui->desk[first + 1].selected = FINDER_TRUE;
        menus_handle_command(CMD_SHOW_HIDDEN);
        check(!app_view_checked(CMD_SHOW_HIDDEN) && ui->ndesk == trash - 1
                  && ui->desk_anchor == first - 1 && app_desktop_item(0)->volume
                  && app_desktop_item(ui->ndesk - 1)->is_trash
                  && !ui->desk[ui->ndesk - 1].selected,
              "hiding desktop icons keeps drives and Trash and drops hidden selection");
    }
    check(fs_delete(files, 4, NULL) == 0, "remove desktop sort fixtures");
    menus_handle_command(CMD_VIEW_NAME);
}

static void
check_resident_apps(void)
{
    int slot;

    app_search();
    check(app_bytes("Search") > 0, "Search appears while its window is open");
    close_app_window(ui_window_front());
    check(app_bytes("Search") == 0, "closing Search removes its row");
    app_settings();
    check(app_bytes("Settings") > 0, "Settings appears while its window is open");
    slot = ui_window_front();
    if (slot >= 0) {
        UiWindow *w = &ui_get()->windows[slot];
        int x, y, width, height, selector, page;

        ui_window_content_rect(w, &x, &y, &width, &height);
        ui_draw_window_chrome(w, 1);
        /* The 84 px selector and the General page have 8 px outer margins. */
        selector = x + 8 + 84 - UI_SCROLL_W;
        page = x + width - 8 - UI_SCROLL_W;
        y += 8 + UI_ARROW;
        check(GrPixel(selector, y) == GrBlack() && GrPixel(selector + 1, y) == GrWhite()
                  && GrPixel(page, y) == GrBlack() && GrPixel(page + 1, y) == GrWhite(),
              "Settings thumbs share the side and upper arrow borders");
    }
    close_app_window(ui_window_front());
    check(app_bytes("Settings") == 0, "closing Settings removes its row");
    slot = help_show(HELP_MEM, -1);
    check(slot >= 0 && app_bytes("Help") > sizeof(UiWindow),
          "Help includes its loaded topic");
    close_app_window(slot);
    check(app_bytes("Help") == 0,
          "closing Help releases the topic and removes its row");
}

int
main(int argc, char **argv)
{
    FinderPrefs prefs;

#ifdef __DJGPP__
    (void)argc;
    report = fopen("APPMEM.OUT", "w");
    if (!report) return 1;
    plat_set_exe(argv[0]);
    plat_log_open("APPMEM.LOG");
    if (plat_init() != 0 || !finder_try_mode_bpp(640, 480, 8)) return 1;
#else
    report = stdout;
    /* app_init() calls plat_init() again. Keep its default dosroot isolated. */
    if (argc != 2 || chdir(argv[1]) != 0 || plat_init() != 0) {
        fputs("Cannot initialize the Linux test sandbox.\n", stderr);
        return 1;
    }
    GrSetDriver("memory gw 640 gh 480 nc 64K");
    if (!GrSetMode(GR_width_height_bpp_graphics, 640, 480, 16)) {
        fputs("Cannot set the memory graphics mode.\n", stderr);
        return 1;
    }
#endif
    prefs_load();
    prefs_get(&prefs);
    prefs.menutitle = 1;
    prefs_set(&prefs);
    finder_init_input();
    finder_restore_gfx();
    if (!ui_init()) {
        fputs("Cannot initialize Finder UI.\n", report);
        return 1;
    }
    app_init();
    menus_init();
    ui_get()->handlers.idle_tick = dismiss_alert;
    ui_get()->handlers.idle_wake = wake_now;
    check_allocators();
    check_editor();
    check_picture();
    check_viewer();
    check_list_headers();
    check_list_kind();
    check_desktop_sort();
    check_resident_apps();
    check_comments();
    check_hidden_files();
    check_window_limits();
    app_module_shutdown();
    ui_shutdown();
    GrEventUnInit();
    GrSetMode(GR_default_text);
    plat_shutdown();
    plat_log_close();
    fprintf(report, "%d checks, %d failures\nRESULT %s\n", checks, failures,
            failures ? "FAIL" : "OK");
    if (report != stdout) {
        fclose(report);
    }
    return failures != 0;
}
