#include <limits.h>
#include <stdio.h>
#include <string.h>
#include <mgrx.h>
#include "platform/plat_input.h"
#include "platform/plat_memory.h"
#ifdef __DJGPP__
#include <dpmi.h>
#include <time.h>
#endif

static FILE *out;
static int failures, slept = -1, sleep_calls, mouse_probes;
#ifdef __DJGPP__
static int mouse_present = 1, keyboard_calls, hides, shows;
static unsigned repeat_delay, repeat_rate;
static uclock_t ticks, step;
static int yields;

uclock_t backend_clock(void);
void backend_yield(void);

uclock_t
backend_clock(void)
{
    return ticks;
}

void
backend_yield(void)
{
    ++yields;
    ticks += step;
}

/* Only the test build of plat_input.c substitutes this interrupt transport.
 * Memory allocation uses the real DPMI functions and real guest pages. */
int backend_test_interrupt(int vector, __dpmi_regs *regs);
int
backend_test_interrupt(int vector, __dpmi_regs *regs)
{
    if (vector == 0x16 && regs->x.ax == 0x0305) {
        keyboard_calls++;
        repeat_delay = regs->h.bh;
        repeat_rate = regs->h.bl;
    } else if (vector == 0x33 && regs->x.ax == 2) {
        hides++;
    } else if (vector == 0x33 && regs->x.ax == 1) {
        shows++;
    } else {
        failures++;
    }
    return 0;
}
#endif

int
GrMouseDetect(void)
{
    mouse_probes++;
#ifdef __DJGPP__
    return mouse_present;
#else
    return 0;
#endif
}

void
GrSleep(int ms)
{
    slept = ms;
    sleep_calls++;
}

static void
expect(int condition, const char *message)
{
    if (!condition) {
        fprintf(out, "FAIL %s\n", message);
        failures++;
    }
}

static void
test_blocks(void)
{
    static const unsigned long sizes[] = {1, 31, 32767, 32768, 32769, 131072};
    unsigned long i, j;
    unsigned char *p, *q;

    expect(plat_block_alloc(0) == NULL, "zero allocation");
    expect(plat_block_alloc(ULONG_MAX) == NULL, "overflow allocation");
    plat_block_free(NULL);
    for (j = 0; j < sizeof(sizes) / sizeof(sizes[0]); j++) {
        p = (unsigned char *)plat_block_alloc(sizes[j]);
        expect(p != NULL, "allocate threshold block");
        if (p == NULL) continue;
        for (i = 0; i < sizes[j]; i++) {
            p[i] = (unsigned char)(i % 251);
        }
        expect(plat_block_realloc(p, sizes[j] / 2 + 1) == p, "shrink keeps storage");
        q = (unsigned char *)plat_block_realloc(p, sizes[j] + 65536);
        expect(q != NULL, "grow across allocation threshold");
        if (q == NULL) {
            plat_block_free(p);
            continue;
        }
        for (i = 0; i < sizes[j]; i++) {
            if (q[i] != (unsigned char)(i % 251)) {
                expect(0, "growth preserves bytes");
                break;
            }
        }
        expect(plat_block_realloc(q, ULONG_MAX) == NULL, "overflow growth fails");
        expect(q[0] == 0 && q[sizes[j] - 1] == (unsigned char)((sizes[j] - 1) % 251),
               "failed growth leaves original valid");
        plat_block_free(q);
    }
    p = (unsigned char *)plat_block_realloc(NULL, 64);
    expect(p != NULL, "realloc NULL allocates");
    expect(plat_block_realloc(p, 0) == NULL, "realloc zero frees");
    fputs(
        "Block allocation, threshold growth, shrink, overflow, and byte preservation checked\n",
        out);
}

static void
test_input(void)
{
#ifdef __DJGPP__
    expect(plat_keyboard_repeat_is_hardware(), "DOS owns normal repeat");
    plat_keyboard_repeat(500, 10);
    expect(keyboard_calls == 1 && repeat_delay == 1 && repeat_rate == 12,
           "BIOS repeat request uses 500 ms and 10 cps");
    plat_keyboard_repeat(0, 0);
    expect(repeat_delay == 0 && repeat_rate == 0, "Off requests fastest BIOS repeat");
    plat_keyboard_repeat(2000, 2);
    expect(repeat_delay == 3 && repeat_rate == 31, "BIOS delay clamps to 1000 ms");
    expect(!plat_mouse_driver_show() && shows == 0, "show without hide is a no-op");
    plat_mouse_driver_hide();
    plat_mouse_driver_hide();
    expect(hides == 1, "driver hide is idempotent");
    expect(plat_mouse_driver_show() && shows == 1,
           "driver show requests custom repaint");
    expect(!plat_mouse_driver_show() && shows == 1, "driver show is idempotent");
    mouse_present = 0;
    plat_mouse_driver_hide();
    expect(!plat_mouse_driver_show() && hides == 1 && shows == 1,
           "no mouse skips interrupts");
    mouse_present = 1;
    plat_mouse_driver_hide();
    mouse_present = 0;
    expect(!plat_mouse_driver_show(), "missing driver cannot repaint");
    mouse_present = 1;
    expect(plat_mouse_driver_show() && hides == 2 && shows == 2,
           "driver can restore later");
    step = 100;
    plat_cursor_present();
    expect(!sleep_calls && ticks >= UCLOCKS_PER_SEC / 50
               && ticks < UCLOCKS_PER_SEC / 50 + step,
           "DOS presents the cursor for 20 ms without GrSleep");
    ticks = 0;
    plat_pause_ms(1500);
    expect(ticks >= UCLOCKS_PER_SEC * 3 / 2 && ticks < UCLOCKS_PER_SEC * 3 / 2 + step,
           "long waits continue while the clock advances");
    yields = 0;
    plat_pause_ms(0);
    expect(!yields, "zero delay skips DOS polling");
    step = 0;
    plat_pause_ms(10);
    expect(yields > 0 && yields <= 4096, "a stalled DOS clock ends the wait");
    step = -1;
    yields = 0;
    plat_pause_ms(10);
    expect(yields == 1, "a reversed DOS clock ends the wait");
    step = UCLOCKS_PER_SEC;
    yields = 0;
    plat_pause_ms(10);
    expect(yields == 1 && !sleep_calls, "DOS waits recover after a clock stall");
#else
    expect(!plat_keyboard_repeat_is_hardware(), "host repeats use UI filtering");
    plat_keyboard_repeat(500, 10);
    plat_mouse_driver_hide();
    plat_mouse_driver_hide();
    expect(!plat_mouse_driver_show() && mouse_probes == 0,
           "host has no driver cursor probes");
    plat_cursor_present();
    expect(sleep_calls == 1 && slept == 0, "host flushes cursor without a delay");
    plat_pause_ms(1500);
    expect(sleep_calls == 2 && slept == 1500, "host preserves the gallery delay");
#endif
    fputs("Keyboard repeat, driver cursor ownership, and presentation checked\n", out);
}

#ifdef __DJGPP__
static void
test_dpmi_release(void)
{
    __dpmi_free_mem_info before, during, after;
    unsigned char *p;
    unsigned long i;

    /* Warm up near-pointer setup before taking the baseline. */
    p = (unsigned char *)plat_block_alloc(65536);
    if (p == NULL) {
        expect(0, "warm DPMI allocator");
        return;
    }
    plat_block_free(p);
    expect(__dpmi_get_free_memory_information(&before) == 0, "DPMI baseline");
    p = (unsigned char *)plat_block_alloc(2ul * 1024ul * 1024ul);
    if (p == NULL) {
        expect(0, "large DPMI allocation");
        return;
    }
    for (i = 0; i < 2ul * 1024ul * 1024ul; i += 4096) {
        p[i] = 123;
    }
    expect(__dpmi_get_free_memory_information(&during) == 0, "DPMI allocated query");
    plat_block_free(p);
    expect(__dpmi_get_free_memory_information(&after) == 0, "DPMI freed query");
    fprintf(out, "DPMI free pages: before=%lu during=%lu after=%lu\n",
            before.total_number_of_free_pages, during.total_number_of_free_pages,
            after.total_number_of_free_pages);
    expect(before.total_number_of_free_pages != ULONG_MAX
               && during.total_number_of_free_pages < before.total_number_of_free_pages,
           "large block consumes guest DPMI pages");
    expect(after.total_number_of_free_pages >= before.total_number_of_free_pages,
           "free returns guest DPMI pages");
}
#endif

int
main(void)
{
#ifdef __DJGPP__
    out = fopen("BACKEND.OUT", "wt");
    if (out == NULL) return 1;
#else
    out = stdout;
#endif
    test_blocks();
    test_input();
#ifdef __DJGPP__
    test_dpmi_release();
#endif
    fprintf(out, "RESULT %s\n", failures ? "FAIL" : "OK");
#ifdef __DJGPP__
    fclose(out);
#endif
    return failures ? 1 : 0;
}
