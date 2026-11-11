/* Sound Blaster 16 PCM and OPL3 ports. The IRQ handler uses inline
 * port I/O. libc inportb is not locked and must not run from the ISR. */
#include <ctype.h>
#include <dos.h>
#include <dpmi.h>
#include <go32.h>
#include <stdlib.h>
#include <string.h>
#include <sys/movedata.h>
#include "platform/plat.h"
#include "platform/plat_mixer_sb16.h"

static int g_open;
static int g_running;
static int g_held;
static int g_sixteen;
static int g_base;
static int g_irq;
static int g_dma;
static int g_sel = -1;
static int g_irq_on;
static int g_period_bytes;
static int g_channels;
static int g_bits;
static int g_rate;
static unsigned long g_phys;
static unsigned g_filled;
static volatile unsigned g_sb_irqs;
static volatile unsigned g_base_io;
static volatile unsigned g_irq_no;
static volatile unsigned g_is16;
static unsigned char g_old21, g_old_a1, g_touch21, g_touch_a1;
static _go32_dpmi_seginfo g_wrap, g_old_vec;

static const int k_car[18] = {
    3, 4, 5, 9, 10, 11, 15, 16, 17
};
static const int k_op[18] = {
    0, 1, 2, 3, 4, 5, 8, 9, 10, 11, 12, 13, 16, 17, 18, 19, 20, 21
};

static const unsigned char k_page8[4] = { 0x87, 0x83, 0x81, 0x82 };
static const unsigned char k_addr8[4] = { 0x00, 0x02, 0x04, 0x06 };
static const unsigned char k_cnt8[4] = { 0x01, 0x03, 0x05, 0x07 };
static const unsigned char k_page16[4] = { 0x00, 0x8B, 0x89, 0x8A };
static const unsigned char k_addr16[4] = { 0x00, 0xC4, 0xC8, 0xCC };
static const unsigned char k_cnt16[4] = { 0x00, 0xC6, 0xCA, 0xCE };

static unsigned char
io_inb(unsigned port)
{
    unsigned char v;

    asm volatile ("inb %w1, %0" : "=a"(v) : "Nd"(port));
    return v;
}

static void
io_outb(unsigned port, unsigned char val)
{
    asm volatile ("outb %0, %w1" : : "a"(val), "Nd"(port));
}

static void
sb_isr(void)
{
    unsigned char ignored;
    unsigned short port;

    port = (unsigned short)(g_base_io + (g_is16 ? 0x0Fu : 0x0Eu));
    asm volatile ("inb %w1, %0" : "=a"(ignored) : "Nd"(port));
    if (g_irq_no >= 8) {
        asm volatile ("outb %0, %w1" : : "a"((unsigned char)0x20), "Nd"(0xA0));
    }
    asm volatile ("outb %0, %w1" : : "a"((unsigned char)0x20), "Nd"(0x20));
    g_sb_irqs++;
    (void)ignored;
}

static void
opl_write_raw(unsigned reg, unsigned char val)
{
    unsigned addr, data;
    int i;

    if (reg & 0x100u) {
        addr = 0x38A;
        data = 0x38B;
    } else {
        addr = 0x388;
        data = 0x389;
    }
    io_outb(addr, (unsigned char)(reg & 0xFFu));
    for (i = 0; i < 6; i++) {
        io_inb(0x388);
    }
    io_outb(data, val);
    for (i = 0; i < 35; i++) {
        io_inb(0x388);
    }
}

static int
opl_detect(void)
{
    unsigned char s1, s2;
    int i;

    opl_write_raw(0x04, 0x60);
    opl_write_raw(0x04, 0x80);
    s1 = io_inb(0x388);
    opl_write_raw(0x02, 0xFF);
    opl_write_raw(0x04, 0x21);
    for (i = 0; i < 100; i++) {
        io_inb(0x388);
    }
    s2 = io_inb(0x388);
    opl_write_raw(0x04, 0x60);
    opl_write_raw(0x04, 0x80);
    return (s1 & 0xE0) == 0 && (s2 & 0xE0) == 0xC0;
}

static int
parse_field(const char *env, char key, int hex, int *out)
{
    const char *p;
    int v, any, d;

    if (env == NULL) {
        return 0;
    }
    for (p = env; *p != '\0'; p++) {
        if (*p != key && *p != (char)(key - 'A' + 'a')) {
            continue;
        }
        p++;
        v = 0;
        any = 0;
        while (*p != '\0') {
            if (hex) {
                if (!isxdigit((unsigned char)*p)) {
                    break;
                }
                d = *p;
                if (d >= '0' && d <= '9') {
                    d = d - '0';
                } else if (d >= 'a' && d <= 'f') {
                    d = d - 'a' + 10;
                } else {
                    d = d - 'A' + 10;
                }
                v = v * 16 + d;
            } else {
                if (*p < '0' || *p > '9') {
                    break;
                }
                v = v * 10 + (*p - '0');
            }
            any = 1;
            p++;
        }
        if (any) {
            *out = v;
            return 1;
        }
        return 0;
    }
    return 0;
}

int
plat_mixer_set(int path, int level, int muted)
{
    int base;

    if (path < 0 || path > 3) return -1;
    base = 0;
    if (!parse_field(getenv("BLASTER"), 'A', 1, &base)
        || base < 0x200 || base > 0xFFF0) return 0;
    return plat_sb16_mixer_set((unsigned)base, path, level, muted, io_inb, io_outb);
}

void
plat_mixer_scale(void *pcm, int bytes, int bits, int midi)
{
    (void)pcm;
    (void)bytes;
    (void)bits;
    (void)midi;
}

static int
dsp_write(unsigned char val)
{
    int i;

    for (i = 0; i < 65536; i++) {
        if ((io_inb((unsigned)g_base + 0x0C) & 0x80) == 0) {
            io_outb((unsigned)g_base + 0x0C, val);
            return 1;
        }
    }
    return 0;
}

static int
dsp_reset(void)
{
    int i, j;

    io_outb((unsigned)g_base + 6, 1);
    for (i = 0; i < 8; i++) {
        io_inb((unsigned)g_base + 6);
    }
    io_outb((unsigned)g_base + 6, 0);
    for (j = 0; j < 65536; j++) {
        if (io_inb((unsigned)g_base + 0x0E) & 0x80) {
            if (io_inb((unsigned)g_base + 0x0A) == 0xAA) {
                return 1;
            }
        }
    }
    return 0;
}

static void
dma_mask(int on)
{
    unsigned port, ch;

    ch = (unsigned)g_dma & 3u;
    if (g_sixteen) {
        port = 0xD4;
    } else {
        port = 0x0A;
    }
    io_outb(port, (unsigned char)((on ? 0x04 : 0x00) | ch));
}

static void
dma_program(void)
{
    unsigned long addr, count;
    unsigned ch, page, lo;
    unsigned char mode;

    ch = (unsigned)g_dma & 3u;
    dma_mask(1);
    if (g_sixteen) {
        io_outb(0xD8, 0);
        mode = (unsigned char)(0x58 | ch);
        io_outb(0xD6, mode);
        addr = g_phys >> 1;
        lo = (unsigned)(addr & 0xFFFFu);
        io_outb(k_addr16[ch], (unsigned char)(lo & 0xFF));
        io_outb(k_addr16[ch], (unsigned char)((lo >> 8) & 0xFF));
        page = (unsigned)((g_phys >> 16) & 0xFFu);
        io_outb(k_page16[ch], (unsigned char)page);
        count = (unsigned long)g_period_bytes - 1ul;
        io_outb(k_cnt16[ch], (unsigned char)(count & 0xFF));
        io_outb(k_cnt16[ch], (unsigned char)((count >> 8) & 0xFF));
    } else {
        io_outb(0x0C, 0);
        mode = (unsigned char)(0x58 | ch);
        io_outb(0x0B, mode);
        lo = (unsigned)(g_phys & 0xFFFFu);
        io_outb(k_addr8[ch], (unsigned char)(lo & 0xFF));
        io_outb(k_addr8[ch], (unsigned char)((lo >> 8) & 0xFF));
        page = (unsigned)((g_phys >> 16) & 0xFFu);
        io_outb(k_page8[ch], (unsigned char)page);
        count = (unsigned long)g_period_bytes * 2ul - 1ul;
        io_outb(k_cnt8[ch], (unsigned char)(count & 0xFF));
        io_outb(k_cnt8[ch], (unsigned char)((count >> 8) & 0xFF));
    }
    dma_mask(0);
}

static int
dos_alloc(unsigned long bytes)
{
    unsigned long bound, paras, phys, off, span;
    int seg;

    bound = g_sixteen ? 0x20000ul : 0x10000ul;
    paras = (bytes + 15ul) / 16ul;
    seg = __dpmi_allocate_dos_memory((int)paras, &g_sel);
    if (seg != -1) {
        phys = (unsigned long)seg << 4;
        if ((phys & (bound - 1ul)) + bytes <= bound) {
            g_phys = phys;
            return 1;
        }
        __dpmi_free_dos_memory(g_sel);
        g_sel = -1;
    }
    span = bytes + bound;
    paras = (span + 15ul) / 16ul;
    seg = __dpmi_allocate_dos_memory((int)paras, &g_sel);
    if (seg == -1) {
        g_sel = -1;
        return 0;
    }
    phys = (unsigned long)seg << 4;
    off = (bound - (phys & (bound - 1ul))) & (bound - 1ul);
    if (off + bytes > paras * 16ul) {
        __dpmi_free_dos_memory(g_sel);
        g_sel = -1;
        return 0;
    }
    g_phys = phys + off;
    return 1;
}

static void
irq_off(void)
{
    unsigned char now;

    if (!g_irq_on) {
        return;
    }
    now = io_inb(0x21);
    io_outb(0x21, (unsigned char)((now & (unsigned char)~g_touch21)
                                  | (g_old21 & g_touch21)));
    if (g_touch_a1) {
        now = io_inb(0xA1);
        io_outb(0xA1, (unsigned char)((now & (unsigned char)~g_touch_a1)
                                      | (g_old_a1 & g_touch_a1)));
    }
    _go32_dpmi_set_protected_mode_interrupt_vector(g_irq < 8
                                                   ? 0x08 + g_irq
                                                   : 0x70 + (g_irq - 8),
                                                   &g_old_vec);
    _go32_dpmi_free_iret_wrapper(&g_wrap);
    g_irq_on = 0;
    g_touch21 = 0;
    g_touch_a1 = 0;
}

static int
irq_on(void)
{
    int vec;

    vec = g_irq < 8 ? 0x08 + g_irq : 0x70 + (g_irq - 8);
    memset(&g_wrap, 0, sizeof(g_wrap));
    g_wrap.pm_offset = (unsigned long)sb_isr;
    g_wrap.pm_selector = _go32_my_cs();
    if (_go32_dpmi_allocate_iret_wrapper(&g_wrap) != 0) {
        return 0;
    }
    _go32_dpmi_get_protected_mode_interrupt_vector(vec, &g_old_vec);
    _go32_dpmi_lock_code((void *)sb_isr, 512);
    _go32_dpmi_lock_data((void *)&g_sb_irqs, sizeof(g_sb_irqs));
    _go32_dpmi_lock_data((void *)&g_base_io, sizeof(g_base_io));
    _go32_dpmi_lock_data((void *)&g_irq_no, sizeof(g_irq_no));
    _go32_dpmi_lock_data((void *)&g_is16, sizeof(g_is16));
    g_base_io = (unsigned)g_base;
    g_irq_no = (unsigned)g_irq;
    g_is16 = g_sixteen ? 1u : 0u;
    g_sb_irqs = 0;
    _go32_dpmi_set_protected_mode_interrupt_vector(vec, &g_wrap);
    g_old21 = io_inb(0x21);
    g_touch21 = 0;
    g_touch_a1 = 0;
    if (g_irq >= 8) {
        g_old_a1 = io_inb(0xA1);
        g_touch_a1 = (unsigned char)(1u << (g_irq - 8));
        g_touch21 = (unsigned char)(1u << 2);
    } else {
        g_touch21 = (unsigned char)(1u << g_irq);
    }
    g_irq_on = 1;
    return 1;
}

static void
pic_unmask(void)
{
    unsigned char now;

    now = io_inb(0x21);
    io_outb(0x21, (unsigned char)(now & (unsigned char)~g_touch21));
    if (g_touch_a1) {
        now = io_inb(0xA1);
        io_outb(0xA1, (unsigned char)(now & (unsigned char)~g_touch_a1));
    }
}

static void
sb_stop_hw(void)
{
    if (!g_running) {
        return;
    }
    dsp_write((unsigned char)(g_sixteen ? 0xD5 : 0xD0));
    dma_mask(1);
    dsp_reset();
    g_running = 0;
}

static int
sb_kick(void)
{
    unsigned mode, len;

    io_inb((unsigned)g_base + 0x0E);
    io_inb((unsigned)g_base + 0x0F);
    dma_program();
    pic_unmask();
    if (!dsp_write(0xD1)) {
        return 0;
    }
    if (!dsp_write(0x41)
        || !dsp_write((unsigned char)((g_rate >> 8) & 0xFF))
        || !dsp_write((unsigned char)(g_rate & 0xFF))) {
        return 0;
    }
    mode = 0;
    if (g_sixteen) {
        mode |= 0x10u;
    }
    if (g_channels == 2) {
        mode |= 0x20u;
    }
    if (g_sixteen) {
        len = (unsigned)(g_period_bytes / 2) - 1u;
        if (!dsp_write(0xB6) || !dsp_write((unsigned char)mode)) {
            return 0;
        }
    } else {
        len = (unsigned)g_period_bytes - 1u;
        if (!dsp_write(0xC6) || !dsp_write((unsigned char)mode)) {
            return 0;
        }
    }
    if (!dsp_write((unsigned char)(len & 0xFF))
        || !dsp_write((unsigned char)((len >> 8) & 0xFF))) {
        return 0;
    }
    g_running = 1;
    return 1;
}

void
plat_audio_close(void)
{
    sb_stop_hw();
    irq_off();
    if (g_sel >= 0) {
        __dpmi_free_dos_memory(g_sel);
        g_sel = -1;
    }
    g_open = 0;
    g_filled = 0;
    g_sb_irqs = 0;
    g_period_bytes = 0;
    g_held = 0;
}

void
plat_audio_pause(void)
{
    if (!g_open || g_held) {
        return;
    }
    if (g_running) {
        if (!dsp_write((unsigned char)(g_sixteen ? 0xD5 : 0xD0))) {
            plat_log("sound card: DSP pause failed");
        }
        dma_mask(1);
    }
    g_held = 1;
}

void
plat_audio_resume(void)
{
    if (!g_held) {
        return;
    }
    g_held = 0;
    if (!g_open || !g_running) {
        return;
    }
    dma_mask(0);
    if (!dsp_write((unsigned char)(g_sixteen ? 0xD6 : 0xD4))) {
        plat_log("sound card: DSP continue failed");
    }
}

void
plat_audio_silence(void)
{
    sb_stop_hw();
    plat_audio_close();
}

int
plat_audio_open(int rate, int channels, int bits, int frames, int *got_frames)
{
    const char *env;
    int port, irq, dma8, dma16, sixteen;
    unsigned long bytes, bpf;

    plat_audio_close();
    if (got_frames != NULL) {
        *got_frames = 0;
    }
    if ((channels != 1 && channels != 2) || (bits != 8 && bits != 16)
        || rate < 8000 || rate > 45454 || frames < 1) {
        return PLAT_AUDIO_NOCARD;
    }
    env = getenv("BLASTER");
    if (env == NULL || env[0] == '\0') {
        plat_log("sound card: BLASTER is not set");
        return PLAT_AUDIO_NOCARD;
    }
    port = 0;
    irq = 0;
    dma8 = -1;
    dma16 = -1;
    if (!parse_field(env, 'A', 1, &port) || port < 0x200) {
        plat_log("sound card: BLASTER has no port");
        return PLAT_AUDIO_NOCARD;
    }
    if (!parse_field(env, 'I', 0, &irq) || irq < 2 || irq > 15) {
        plat_log("sound card: BLASTER has no IRQ");
        return PLAT_AUDIO_NOCARD;
    }
    sixteen = bits == 16;
    if (sixteen) {
        if (!parse_field(env, 'H', 0, &dma16) || dma16 < 5 || dma16 > 7) {
            plat_log("sound card: BLASTER has no 16-bit DMA");
            return PLAT_AUDIO_NOCARD;
        }
    } else {
        if (!parse_field(env, 'D', 0, &dma8) || dma8 < 0 || dma8 > 3) {
            plat_log("sound card: BLASTER has no 8-bit DMA");
            return PLAT_AUDIO_NOCARD;
        }
    }
    g_base = port;
    g_irq = irq;
    g_sixteen = sixteen;
    g_dma = sixteen ? dma16 : dma8;
    g_channels = channels;
    g_bits = bits;
    g_rate = rate;
    if (!dsp_reset()) {
        plat_log("sound card: DSP did not answer at %X", port);
        return PLAT_AUDIO_NOCARD;
    }
    bpf = (unsigned long)channels * (unsigned long)(bits / 8);
    bytes = bpf * (unsigned long)frames;
    if (bytes < 1 || bytes > 32768ul) {
        return PLAT_AUDIO_NOMEM;
    }
    g_period_bytes = (int)bytes;
    if (!dos_alloc(bytes * 2ul)) {
        plat_log("sound card: DOS memory");
        g_period_bytes = 0;
        return PLAT_AUDIO_NOMEM;
    }
    if (!irq_on()) {
        plat_audio_close();
        plat_log("sound card: IRQ %d", irq);
        return PLAT_AUDIO_NOCARD;
    }
    g_open = 1;
    g_filled = 0;
    g_running = 0;
    if (got_frames != NULL) {
        *got_frames = frames;
    }
    return PLAT_AUDIO_OK;
}

int
plat_audio_ready(void)
{
    unsigned irqs;

    if (!g_open || g_held) {
        return 0;
    }
    if (g_filled < 2) {
        return 1;
    }
    irqs = g_sb_irqs;
    return (irqs + 2u > g_filled) ? 1 : 0;
}

int
plat_audio_write(const void *pcm, int bytes)
{
    unsigned half;
    unsigned long dest;

    if (!g_open || pcm == NULL || g_period_bytes < 1) {
        return -1;
    }
    if (g_held) {
        return 1;
    }
    if (g_filled >= 2 && g_sb_irqs + 2u <= g_filled) {
        return 1;
    }
    if (bytes < g_period_bytes) {
        return -1;
    }
    half = g_filled & 1u;
    dest = g_phys + (unsigned long)half * (unsigned long)g_period_bytes;
    dosmemput(pcm, (size_t)g_period_bytes, dest);
    g_filled++;
    if (g_filled == 2) {
        if (!sb_kick()) {
            plat_log("sound card: DSP start failed");
            sb_stop_hw();
            return -1;
        }
    }
    return 0;
}

int
plat_opl_present(void)
{
    static int known, ok;

    if (!known) {
        ok = opl_detect();
        known = 1;
        if (!ok) {
            plat_log("sound card: OPL3 did not answer");
        }
    }
    return ok;
}

void
plat_opl_write(unsigned reg, unsigned char val)
{
    opl_write_raw(reg, val);
}

void
plat_opl_reset(void)
{
    opl_write_raw(0x104, 0);
    opl_write_raw(0x105, 0);
}

int
plat_opl_render(short *dst, int frames)
{
    (void)dst;
    (void)frames;
    return 0;
}

void
plat_opl_notes_off(void)
{
    int i, ch, bank, op;

    for (i = 0; i < 18; i++) {
        bank = i >= 9 ? 0x100 : 0;
        ch = i >= 9 ? i - 9 : i;
        op = k_op[k_car[i]];
        plat_opl_write((unsigned)(0xB0 + ch + bank), 0);
        plat_opl_write((unsigned)(0x40 + op + bank), 0x3F);
    }
}

int
plat_opl_renders_pcm(void)
{
    return 0;
}
