/* Audio CD listing. The folder window shows tracks only for an
 * audio-only volume root. A hybrid keeps its files. The player asks
 * for the audio tracks of either disc. */
#include <stdio.h>
#include <string.h>
#include "fs/fs.h"
#include "platform/plat.h"

#define CD_FRAME_BYTES 2352ul

static unsigned long g_cd_audio;

static int
cd_letter(int letter)
{
    if (letter >= 'a' && letter <= 'z') {
        letter = letter - 'a' + 'A';
    }
    if (letter < 'A' || letter > 'Z') {
        return 0;
    }
    return letter;
}

static int
cd_bit(int letter)
{
    letter = cd_letter(letter);
    if (letter == 0) {
        return -1;
    }
    return letter - 'A';
}

static void
cd_note(int letter, int audio)
{
    int bit;

    bit = cd_bit(letter);
    if (bit < 0) {
        return;
    }
    if (audio) {
        g_cd_audio |= 1ul << bit;
    } else {
        g_cd_audio &= ~(1ul << bit);
    }
}

static int
cd_root(const char *path)
{
    if (path == NULL || path[0] == '\0' || path[1] != ':') {
        return 0;
    }
    if (path[2] == '\0') {
        return 1;
    }
    if ((path[2] == '/' || path[2] == '\\') && path[3] == '\0') {
        return 1;
    }
    return 0;
}

static void
cd_lengths(const PlatCdToc *toc, unsigned long *frames)
{
    int order[PLAT_CD_MAX];
    int i, j, tmp, n, next;
    unsigned long end;

    n = toc->n;
    if (n > PLAT_CD_MAX) {
        n = PLAT_CD_MAX;
    }
    for (i = 0; i < n; i++) {
        order[i] = i;
        frames[i] = 0;
    }
    for (i = 1; i < n; i++) {
        tmp = order[i];
        j = i;
        while (j > 0
               && toc->track[order[j - 1]].start_frame
                  > toc->track[tmp].start_frame) {
            order[j] = order[j - 1];
            j--;
        }
        order[j] = tmp;
    }
    for (i = 0; i < n; i++) {
        end = toc->lead_frame;
        if (i + 1 < n) {
            next = order[i + 1];
            end = toc->track[next].start_frame;
        }
        if (end < toc->track[order[i]].start_frame) {
            end = toc->track[order[i]].start_frame;
        }
        frames[order[i]] = end - toc->track[order[i]].start_frame;
    }
}

static int
cd_read(int letter, PlatCdToc *toc)
{
    int err;

    memset(toc, 0, sizeof(*toc));
    letter = cd_letter(letter);
    err = plat_cd_toc(letter, toc);
    cd_note(letter, err == 0 && toc->audio_n > 0);
    return err;
}

int
fs_cd_cached_audio(int letter)
{
    int bit;

    bit = cd_bit(letter);
    if (bit < 0) {
        return 0;
    }
    return (g_cd_audio & (1ul << bit)) != 0;
}

int
fs_cd_drives(char *letters, int max)
{
    char all[26];
    int n, i, out;

    if (letters == NULL || max < 1) {
        return 0;
    }
    n = plat_list_drives(all, 26);
    out = 0;
    for (i = 0; i < n && out < max; i++) {
        if (plat_drive_kind(all[i]) == PLAT_DRIVE_CDROM) {
            letters[out++] = all[i];
        }
    }
    return out;
}

void
fs_cd_drive_label(int letter, char *out, int n)
{
    const Volume *vol;
    char tmp[32];

    if (out == NULL || n < 1) {
        return;
    }
    out[0] = '\0';
    letter = cd_letter(letter);
    if (letter == 0) {
        return;
    }
    vol = fs_volume_letter(letter);
    if (vol != NULL && vol->media && vol->label[0] != '\0') {
        sprintf(tmp, "%c: (%s)", letter, vol->label);
    } else {
        sprintf(tmp, "%c:", letter);
    }
    strncpy(out, tmp, (size_t)n - 1);
    out[n - 1] = '\0';
}

int
fs_cd_audio(int letter, FsCdTrack *out, int max, int *n)
{
    PlatCdToc toc;
    unsigned long frames[PLAT_CD_MAX];
    int err, i, count, idx[PLAT_CD_MAX], tmp, j;

    if (n != NULL) {
        *n = 0;
    }
    err = cd_read(letter, &toc);
    if (err != 0 || out == NULL || max < 1) {
        return err;
    }
    cd_lengths(&toc, frames);
    count = 0;
    for (i = 0; i < toc.n && count < PLAT_CD_MAX; i++) {
        if (!toc.track[i].data) {
            idx[count++] = i;
        }
    }
    for (i = 1; i < count; i++) {
        tmp = idx[i];
        j = i;
        while (j > 0 && toc.track[idx[j - 1]].number > toc.track[tmp].number) {
            idx[j] = idx[j - 1];
            j--;
        }
        idx[j] = tmp;
    }
    if (count > max) {
        count = max;
    }
    for (i = 0; i < count; i++) {
        out[i].number = toc.track[idx[i]].number;
        out[i].start_frame = toc.track[idx[i]].start_frame;
        out[i].frames = frames[idx[i]];
        out[i].bytes = out[i].frames * CD_FRAME_BYTES;
    }
    if (n != NULL) {
        *n = count;
    }
    return 0;
}

static void
cd_entry(FolderEntry *ent, int number, unsigned long bytes)
{
    memset(ent, 0, sizeof(*ent));
    sprintf(ent->label, "Track %02d", number);
    ent->size = bytes;
    ent->attr = FS_ATTR_TRACK | FS_ATTR_RDONLY;
}

int
fs_cd_tracks(int letter, FolderEntry *ents, int max, int *n)
{
    FsCdTrack audio[PLAT_CD_MAX];
    int err, count, i;

    if (n != NULL) {
        *n = 0;
    }
    err = fs_cd_audio(letter, audio, PLAT_CD_MAX, &count);
    if (err != 0 || ents == NULL || max < 1) {
        return err;
    }
    if (count > max) {
        count = max;
    }
    for (i = 0; i < count; i++) {
        cd_entry(&ents[i], audio[i].number, audio[i].bytes);
    }
    if (n != NULL) {
        *n = count;
    }
    return 0;
}

int
fs_cd_finish(const char *logical, FolderEntry *ents, int max, int *n, int err)
{
    PlatCdToc toc;
    unsigned long frames[PLAT_CD_MAX];
    int letter, rc, count, i, shown;

    if (!cd_root(logical)) {
        return err;
    }
    letter = cd_letter(fs_volume_of(logical));
    if (letter == 0 || plat_drive_kind(letter) != PLAT_DRIVE_CDROM) {
        return err;
    }
    rc = cd_read(letter, &toc);
    if (rc != 0 || toc.has_data || toc.audio_n <= 0) {
        return err;
    }
    shown = (n != NULL) ? *n : 0;
    if (err == 0 && shown > 0) {
        return err;
    }
    if (ents == NULL || max < 1) {
        return err;
    }
    cd_lengths(&toc, frames);
    {
        int idx[PLAT_CD_MAX];
        int naudio, tmp, j;

        naudio = 0;
        for (i = 0; i < toc.n && naudio < PLAT_CD_MAX; i++) {
            if (!toc.track[i].data) {
                idx[naudio++] = i;
            }
        }
        for (i = 1; i < naudio; i++) {
            tmp = idx[i];
            j = i;
            while (j > 0 && toc.track[idx[j - 1]].number > toc.track[tmp].number) {
                idx[j] = idx[j - 1];
                j--;
            }
            idx[j] = tmp;
        }
        if (naudio > max) {
            naudio = max;
        }
        for (i = 0; i < naudio; i++) {
            cd_entry(&ents[i], toc.track[idx[i]].number,
                     frames[idx[i]] * CD_FRAME_BYTES);
        }
        count = naudio;
    }
    if (n != NULL) {
        *n = count;
    }
    return 0;
}
