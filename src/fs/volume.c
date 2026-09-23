#include <stdio.h>
#include <string.h>
#include "fs/fs.h"
#include "platform/plat.h"

static Volume g_vols[FS_MAX_VOLS];
static int g_nvols;

int
fs_refresh_volumes(void)
{
    char letters[FS_MAX_VOLS];
    int n, i;
    memset(g_vols, 0, sizeof(g_vols));
    n = plat_list_drives(letters, FS_MAX_VOLS);
    g_nvols = 0;
    for (i = 0; i < n; i++) {
        Volume *v = &g_vols[g_nvols];
        v->present = 1;
        v->letter = letters[i];
        v->drive = plat_drive_kind(letters[i]);
        v->label[0] = '\0';
        plat_volume_label(letters[i], v->label, (int)sizeof(v->label));
        v->root[0] = letters[i];
        v->root[1] = ':';
        v->root[2] = '/';
        v->root[3] = '\0';
        plat_disk_space(letters[i], &v->total_k, &v->free_k);
        g_nvols++;
    }
    return g_nvols;
}

int
fs_init(void)
{
    if (plat_init() != 0) {
        return -1;
    }
    fs_refresh_volumes();
    return 0;
}

int
fs_volume_count(void)
{
    return g_nvols;
}

const Volume *
fs_volume_at(int i)
{
    if (i < 0 || i >= g_nvols) {
        return NULL;
    }
    return &g_vols[i];
}

const Volume *
fs_volume_letter(int letter)
{
    int i;
    if (letter >= 'a' && letter <= 'z') {
        letter = letter - 'a' + 'A';
    }
    for (i = 0; i < g_nvols; i++) {
        if (g_vols[i].letter == letter) {
            return &g_vols[i];
        }
    }
    return NULL;
}
