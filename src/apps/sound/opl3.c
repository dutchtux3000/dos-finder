/* GNU11 boundary around Nuked OPL3. Finder does not include opl3.h. */
#include <string.h>
#include "opl3.h"
#include "apps/sound/oplwrap.h"

static opl3_chip g_chip;
static int g_open;

void
opl3_chip_open(int rate)
{
    if (rate < 8000) {
        rate = 44100;
    }
    OPL3_Reset(&g_chip, (uint32_t)rate);
    g_open = 1;
}

void
opl3_chip_write(unsigned reg, unsigned char val)
{
    if (!g_open) {
        opl3_chip_open(44100);
    }
    OPL3_WriteReg(&g_chip, (uint16_t)reg, val);
}

void
opl3_chip_render(short *dst, int frames)
{
    if (dst == NULL || frames <= 0) {
        return;
    }
    if (!g_open) {
        opl3_chip_open(44100);
    }
    OPL3_GenerateStream(&g_chip, dst, (uint32_t)frames);
}
