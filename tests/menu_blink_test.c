#include "res/resources.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <mgrxkeys.h>
#include "ui/finderui.h"
#include "shell/menus.h"
#include "platform/plat.h"
#include "platform/plat_input.h"

static UiState state;
static int frames, waits, commands, beeps, shortcut;
static int expected_frames;
static int phase_ms, phase_ticks, idle_ticks;
static int blink_probe, probe_inverted, slow_yield;
static unsigned long clock_ms;
unsigned long __wrap_plat_msec(void);

unsigned long
__wrap_plat_msec(void)
{
    return clock_ms;
}

GrFont GrFont_PC8x8;

UiState *
ui_get(void)
{
    return &state;
}
int
ui_text_width(const char *s)
{
    return (int)strlen(s) * 8;
}
int
GrFontStringWidth(const GrFont *font, const void *text, int len, int chrtype)
{
    assert(font == &GrFont_PC8x8 && chrtype == GR_BYTE_TEXT);
    assert(len == (int)strlen(text));
    return len * 8;
}
int
ui_df_glyph_w(void)
{
    return 8;
}
int
ui_check_glyph_w(void)
{
    return 8;
}
int
ui_submenu_glyph_w(void)
{
    return 3;
}
void
ui_dismiss_popups(void)
{
}
int
ui_in_rect(int x, int y, int rx, int ry, int w, int h)
{
    return x >= rx && x < rx + w && y >= ry && y < ry + h;
}
void
ui_invalidate(int x, int y, int w, int h)
{
    (void)x;
    (void)y;
    assert(w > 0 && h > 0);
    assert(h < 480);
}
static void
probe_paint(int inverted, void *ctx)
{
    (void)ctx;
    probe_inverted = inverted;
}

static void
check_phase(void)
{
    if (slow_yield) {
        assert(phase_ms == 55 && phase_ticks == 2);
    } else {
        assert(phase_ms == 50 && phase_ticks >= 5);
    }
}

void
ui_frame(void)
{
    assert(commands == 0);
    if (blink_probe) {
        assert(probe_inverted == (frames % 2 == 0 ? 0 : 1));
    } else {
        assert(state.menu_open == 0);
        assert(state.menu_hilite == (frames % 2 == 0 ? -1 : 0));
    }
    if (frames > 0) {
        check_phase();
    } else {
        assert(phase_ms == 0 && phase_ticks == 0);
    }
    phase_ms = 0;
    phase_ticks = 0;
    frames++;
}
void
ui_idle_tick(void)
{
    assert(state.menu_open == 0 && commands == 0);
    idle_ticks++;
    phase_ticks++;
}
void
plat_pause_ms(int msec)
{
    assert(msec > 0 && msec <= 10);
    assert(state.menu_open == 0 && commands == 0);
    assert(phase_ticks > 0);
    if (slow_yield) {
        msec = 55;
    }
    clock_ms += msec;
    phase_ms += msec;
    waits++;
    assert(phase_ms <= (slow_yield ? 55 : 50));
    assert(waits * 10 <= 300);
}
void
plat_beep(void)
{
    beeps++;
}
static int
shortcut_command(int key)
{
    (void)key;
    return shortcut;
}
static void
handle_command(int cmd)
{
    assert(cmd == CMD_ABOUT);
    assert(state.menu_open == -1);
    assert(frames == expected_frames);
    if (expected_frames > 0) {
        check_phase();
    } else {
        assert(phase_ms == 0 && waits == 0 && idle_ticks == 0);
    }
    commands++;
}

static void
reset_menu(int count)
{
    memset(&state, 0, sizeof(state));
    state.handlers.shortcut_command = shortcut_command;
    state.handlers.command = handle_command;
    state.nmenus = 1;
    state.menu_open = 0;
    state.menu_hilite = 0;
    strcpy(state.menus[0].title, "File");
    state.menus[0].nitems = 1;
    strcpy(state.menus[0].items[0].label, "About");
    state.menus[0].items[0].command = CMD_ABOUT;
    frames = waits = commands = beeps = 0;
    phase_ms = phase_ticks = idle_ticks = 0;
    shortcut = CMD_NONE;
    expected_frames = count * 2;
    ui_menu_set_blink(count);
}

static int clock_reads, clock_fail, wall_second, hundredths;
static long keyboard_deadline;

long
GrMsecTime(void)
{
    return (long)clock_ms;
}

int
plat_local_now(int *year, int *month, int *day, int *hour, int *minute, int *second,
               int *hund)
{
    ++clock_reads;
    if (clock_fail) return -1;
    *year = 2026;
    *month = *day = 1;
    *hour = *minute = 0;
    *second = wall_second;
    *hund = hundredths;
    return 0;
}

long
ui_keyboard_wake_ms(long until)
{
    return keyboard_deadline && keyboard_deadline < until ? keyboard_deadline : until;
}

long
ui_redraw_debug_wake(long until)
{
    return until;
}

static void
test_clock_wake(void)
{
    clock_ms = 1000;
    wall_second = 58;
    hundredths = 75;
    assert(ui_clock_wake_ms() == 2250);
    clock_ms = 1100;
    keyboard_deadline = 1150;
    assert(ui_clock_wake_ms() == keyboard_deadline);
    keyboard_deadline = 0;
    assert(ui_clock_wake_ms() == 2250 && clock_reads == 1);
    clock_ms = 1250;
    wall_second = 59;
    hundredths = 0;
    assert(ui_clock_wake_ms() == 2250 && clock_reads == 2);
    clock_ms = 2250;
    clock_fail = 1;
    assert(ui_clock_wake_ms() == 3250);
    clock_fail = 0;
    wall_second = 0;
    assert(ui_clock_wake_ms() == 62250 && clock_reads == 4);
    clock_ms = 100;
    assert(ui_clock_wake_ms() == 60100 && clock_reads == 5);
    clock_ms = 0;
}

int
main(void)
{
    GrEvent ev;
    int count, mouse, x, y, w, h;

    test_clock_wake();
    memset(&ev, 0, sizeof(ev));
    ev.type = GREV_KEY;
    ev.p1 = GrKey_Return;
    for (count = 0; count <= 3; count++) {
        for (mouse = 0; mouse <= 1; mouse++) {
            reset_menu(count);
            if (mouse) {
                ui_menu_pulldown_rect(0, &x, &y, &w, &h);
                ui_menu_release(x + 5, y + 4);
            } else {
                assert(ui_menu_handle_key(&ev));
            }
            assert(commands == 1 && beeps == 0);
            assert(frames == count * 2);
            if (count == 0) {
                assert(waits == 0 && idle_ticks == 0);
            } else {
                assert(waits == frames * 5);
                assert(idle_ticks == frames * 6);
            }
        }
    }
    reset_menu(3);
    state.menus[0].items[0].disabled = 1;
    assert(ui_menu_handle_key(&ev));
    assert(beeps == 1 && commands == 0 && frames == 0 && idle_ticks == 0);
    assert(state.menu_open == -1);
    reset_menu(3);
    state.menus[0].nitems = 2;
    state.menus[0].items[1].separator = 1;
    ui_menu_pulldown_rect(0, &x, &y, &w, &h);
    ui_menu_release(x + 5, y + 2 + UI_MENU_ITEM_H + 1);
    assert(state.menu_open == -1 && frames == 0 && commands == 0 && beeps == 0);
    reset_menu(3);
    ev.p1 = GrKey_Escape;
    assert(ui_menu_handle_key(&ev));
    assert(state.menu_open == -1 && frames == 0 && commands == 0);
    reset_menu(3);
    ui_menu_release(600, 400);
    assert(state.menu_open == -1 && frames == 0 && commands == 0);
    reset_menu(3);
    state.menu_open = -1;
    expected_frames = 0;
    shortcut = CMD_ABOUT;
    ev.p1 = 'a';
    assert(ui_menu_handle_key(&ev));
    assert(commands == 1 && frames == 0 && waits == 0);
    for (count = 0; count <= 3; count++) {
        memset(&state, 0, sizeof(state));
        frames = waits = commands = beeps = 0;
        phase_ms = phase_ticks = idle_ticks = 0;
        probe_inverted = -1;
        blink_probe = 1;
        ui_menu_set_blink(count);
        ui_choice_blink(probe_paint, NULL);
        assert(frames == count * 2);
        if (count == 0) {
            assert(waits == 0 && idle_ticks == 0);
        } else {
            assert(waits == frames * 5);
            assert(idle_ticks == frames * 6);
        }
    }
    blink_probe = 0;
    reset_menu(3);
    slow_yield = 1;
    ev.p1 = GrKey_Return;
    assert(ui_menu_handle_key(&ev));
    assert(commands == 1 && waits == frames && idle_ticks == frames * 2);
    slow_yield = 0;
    reset_menu(0);
    state.nmenus = 2;
    strcpy(state.menus[1].title, "Edit");
    ui_menu_pulldown_rect(1, &x, &y, &w, &h);
    strcpy(state.menu_context, "DOS-Finder");
    assert(ui_menu_hit_title(x + UI_MENU_HILITE_PAD, 6) == -1);
    x += 10 * 8 + UI_MENU_TITLE_GAP;
    assert(ui_menu_hit_title(x, 6) == 1);
    ui_menu_pulldown_rect(1, &count, &y, &w, &h);
    assert(count == x);
    puts(
        "Menu blink: mouse, Return, counts, timing, disabled, separator, Esc, outside, shortcut passed");
    return 0;
}
