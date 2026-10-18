#include <stdio.h>
#include <string.h>
#include "fs/fs.h"
#include "platform/plat.h"

static Volume g_vols[FS_MAX_VOLS];
static int g_nvols;

static int
removable_drive(int drive)
{
    return drive == PLAT_DRIVE_FLOPPY || drive == PLAT_DRIVE_CDROM;
}

int
fs_refresh_volumes(void)
{
    Volume old[FS_MAX_VOLS];
    char letters[FS_MAX_VOLS];
    Volume *v;
    int nold, n, i, j;

    /* Keep a size and label already read from a floppy or CD-ROM.
     * The scan itself must not touch that media. */
    nold = g_nvols;
    memcpy(old, g_vols, sizeof(g_vols));
    memset(g_vols, 0, sizeof(g_vols));
    n = plat_list_drives(letters, FS_MAX_VOLS);
    g_nvols = 0;
    for (i = 0; i < n; i++) {
        v = &g_vols[g_nvols];
        v->present = 1;
        v->letter = letters[i];
        v->drive = plat_drive_kind(letters[i]);
        v->root[0] = letters[i];
        v->root[1] = ':';
        v->root[2] = '/';
        v->root[3] = '\0';
        v->label[0] = '\0';
        if (removable_drive(v->drive)) {
            for (j = 0; j < nold; j++) {
                if (old[j].letter == v->letter && old[j].drive == v->drive
                    && old[j].media) {
                    memcpy(v->label, old[j].label, sizeof(v->label));
                    v->total_k = old[j].total_k;
                    v->free_k = old[j].free_k;
                    v->media = 1;
                    break;
                }
            }
        } else {
            plat_volume_label(letters[i], v->label, (int)sizeof(v->label));
            plat_disk_space(letters[i], &v->total_k, &v->free_k);
            v->media = 1;
        }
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

static Volume *
volume_mut(int letter)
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

const Volume *
fs_volume_letter(int letter)
{
    return volume_mut(letter);
}

int
fs_volume_is_removable(int letter)
{
    Volume *v;

    v = volume_mut(letter);
    if (v == NULL) {
        return 0;
    }
    return removable_drive(v->drive);
}

void
fs_volume_clear_media(int letter)
{
    Volume *v;

    v = volume_mut(letter);
    if (v == NULL || !removable_drive(v->drive)) {
        return;
    }
    v->label[0] = '\0';
    v->total_k = 0;
    v->free_k = 0;
    v->media = 0;
}

void
fs_volume_read_media(int letter)
{
    Volume *v;
    char label[12];
    unsigned long total_k, free_k;

    v = volume_mut(letter);
    if (v == NULL || !removable_drive(v->drive)) {
        return;
    }
    memset(label, 0, sizeof(label));
    if (plat_media_label(v->letter, label, (int)sizeof(label)) != 0) {
        label[0] = '\0';
    }
    if (plat_media_space(v->letter, &total_k, &free_k) != 0) {
        fs_volume_clear_media(v->letter);
        return;
    }
    memcpy(v->label, label, sizeof(v->label));
    v->label[sizeof(v->label) - 1] = '\0';
    v->total_k = total_k;
    v->free_k = free_k;
    v->media = 1;
}
