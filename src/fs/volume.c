#include <ctype.h>
#include <errno.h>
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
    unsigned long started;
    int space_err, label_err;

    v = volume_mut(letter);
    if (v == NULL || !removable_drive(v->drive)) {
        return;
    }
    started = plat_msec();
    plat_log("media %c: reading size and label", v->letter);
    /* Let DOS refresh its media state before looking up the label. */
    total_k = free_k = 0;
    space_err = plat_media_space(v->letter, &total_k, &free_k);
    memset(label, 0, sizeof(label));
    label_err = plat_media_label(v->letter, label, (int)sizeof(label));
    if (label_err != 0) {
        label[0] = '\0';
    }
    plat_log_step(started, "media %c: size error %d (%s), label error %d (%s)",
                  v->letter, space_err, space_err == 0 ? "ok" : "unavailable",
                  label_err, label_err == 0 ? "ok" : "unavailable");
    if (space_err != 0 && label_err != 0) {
        fs_volume_clear_media(v->letter);
        return;
    }
    if (space_err != 0) {
        total_k = free_k = 0;
    }
    memcpy(v->label, label, sizeof(v->label));
    v->label[sizeof(v->label) - 1] = '\0';
    v->total_k = total_k;
    v->free_k = free_k;
    v->media = 1;
}

int
fs_valid_volume_label(const char *label)
{
    int i, len;

    if (label == NULL) return 0;
    len = (int)strlen(label);
    if (len < 1 || len > 11 || label[0] == ' ' || label[len - 1] == ' ') return 0;
    for (i = 0; i < len; i++) {
        if ((unsigned char)label[i] < 32 || (unsigned char)label[i] == 127
            || strchr("*?/\\|.,;:+=<>[]\"", label[i]) != NULL) {
            return 0;
        }
    }
    return 1;
}

int
fs_volume_rename(int letter, const char *label)
{
    Volume *v;
    char name[12];
    unsigned long started;
    int i, err;

    v = volume_mut(letter);
    if (v == NULL) return ENODEV;
    if (v->drive == PLAT_DRIVE_CDROM) return EROFS;
    if (!fs_valid_volume_label(label)) return FS_ERR_BADNAME;
    for (i = 0; label[i]; i++) {
        name[i] = (char)toupper((unsigned char)label[i]);
    }
    name[i] = '\0';
    started = plat_msec();
    plat_log("volume rename %c: to %s", v->letter, name);
    err = plat_set_volume_label(v->letter, name);
    plat_log_step(started, "volume rename %c: error %d (%s)", v->letter, err,
                  err == 0 ? "ok" : fs_err_text(err));
    if (err == 0) {
        strcpy(v->label, name);
        v->media = 1;
    }
    return err;
}
