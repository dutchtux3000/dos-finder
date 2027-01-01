#include <errno.h>
#include <fcntl.h>
#include <string.h>
#include <unistd.h>

#include "apps/kyushiki/prp_swap.h"
#include "host/app_storage.h"
#include "platform/plat.h"
#include "platform/plat_memory.h"
#include "shell/types.h"

enum { WRITING = 1, VERIFYING, READING, CHUNK = 16384, DELETE_TRIES = 3 };

static void
put32(unsigned char *p, uint32_t value)
{
    int i;

    for (i = 0; i < 4; i++) {
        p[i] = value >> (i * 8);
    }
}

static size_t
describe(unsigned char *header, const PrpSwapKey *key)
{
    size_t length;

    if (!key->width || !key->height || key->width > PRP_WIDTH_MAX
        || key->height > PRP_HEIGHT_MAX
        || (key->bits != 1 && key->bits != 4 && key->bits != 8 && key->bits != 16
            && key->bits != 24 && key->bits != 32)) {
        return 0;
    }
    length = (key->width * key->height * key->bits + 7) / 8;
    memcpy(header, "KYSP", 4);
    put32(header + 4, 1);
    put32(header + 8, key->session);
    put32(header + 12, key->page);
    put32(header + 16, key->slot_generation);
    put32(header + 20, key->revision);
    put32(header + 24, key->display);
    put32(header + 28, key->width);
    put32(header + 32, key->height);
    put32(header + 36, key->bits);
    put32(header + 40, length);
    put32(header + 44, 0);
    return length;
}

static int
open_read(PrpSwap *swap, PrpSwapFile *file)
{
    char host[PLAT_PATH_N];
    unsigned char header[48];
    FILE *fp;

    if (plat_host_path(file->path, host, sizeof(host))) return -1;
    fp = fopen(host, "rb");
    if (!fp) return -1;
    if (fseek(fp, 0, SEEK_END) || ftell(fp) != (long)(sizeof(header) + file->length)
        || fseek(fp, 0, SEEK_SET)
        || fread(header, 1, sizeof(header), fp) != sizeof(header)
        || memcmp(header, file->header, sizeof(header))) {
        fclose(fp);
        return -1;
    }
    swap->stream = fp;
    swap->current = file;
    swap->offset = 0;
    swap->checksum = 2166136261u;
    return 0;
}

static int
create_file(PrpSwap *swap, PrpSwapFile *file)
{
    char dir[FS_PATH_N], cache[FS_PATH_N], host[PLAT_PATH_N], name[13];
    int i, fd, err, flags = O_CREAT | O_EXCL | O_WRONLY;

#ifdef O_BINARY
    flags |= O_BINARY;
#endif
    if (app_storage_directory("KYUSHIKI.APP", dir, sizeof(dir))
        || fs_join(cache, sizeof(cache), dir, "CACHE")) {
        return -1;
    }
    err = fs_mkdir(dir, "CACHE");
    if (err && err != EEXIST) return -1;
    for (i = 0; i < 64; i++) {
        char path[FS_PATH_N];

        snprintf(name, sizeof(name), "KY%06u.SWP", ++swap->serial % 1000000);
        if (fs_join(path, sizeof(path), cache, name)
            || plat_host_path(path, host, sizeof(host))) {
            return -1;
        }
        fd = open(host, flags, 0600);
        if (fd < 0) {
            if (errno != EEXIST) return -1;
            continue;
        }
        strcpy(file->path, path);
        swap->stream = fdopen(fd, "wb");
        if (!swap->stream) {
            close(fd);
            file->retired = FINDER_TRUE;
            return -1;
        }
        return 0;
    }
    return -1;
}

void
prp_swap_cancel(PrpSwap *swap)
{
    if (swap->stream) {
        fclose(swap->stream);
        swap->stream = NULL;
    }
    if (swap->current && swap->phase != READING) {
        swap->current->retired = FINDER_TRUE;
    }
    plat_block_free(swap->buffer);
    swap->buffer = NULL;
    swap->current = NULL;
    swap->phase = 0;
}

int
prp_swap_save(PrpSwap *swap, const PrpSwapKey *key)
{
    PrpSwapFile *file;
    int i;

    if (swap->current) return SWAP_FAILURE;
    for (i = 0; i < PRP_PAGE_LIMIT; i++) {
        if (!swap->files[i].path[0]) {
            break;
        }
    }
    if (i == PRP_PAGE_LIMIT) return SWAP_FAILURE;
    file = &swap->files[i];
    file->length = describe(file->header, key);
    if (!file->length || create_file(swap, file)) return SWAP_FAILURE;
    file->tail_mask =
        (unsigned char)(0xffu << ((8 - key->width * key->height * key->bits) & 7));
    swap->phase = WRITING;
    swap->current = file;
    swap->offset = 0;
    swap->checksum = 2166136261u;
    if (fwrite(file->header, 1, 48, swap->stream) != 48) {
        prp_swap_cancel(swap);
        return SWAP_FAILURE;
    }
    return SWAP_MORE;
}

int
prp_swap_load(PrpSwap *swap, const PrpSwapKey *key, PrpSwapFile *file)
{
    unsigned char header[48];

    if (swap->current || !file || file->retired || !file->length
        || describe(header, key) != file->length || memcmp(header, file->header, 44)
        || open_read(swap, file)) {
        return SWAP_FAILURE;
    }
    swap->phase = READING;
    swap->buffer = plat_block_realloc(NULL, file->length);
    if (!swap->buffer) {
        prp_swap_cancel(swap);
        return SWAP_NO_RAM;
    }
    return SWAP_MORE;
}

static int
finish_write(PrpSwap *swap)
{
    PrpSwapFile *file = swap->current;
    int err;

    put32(file->header + 44, swap->checksum);
    if (fseek(swap->stream, 0, SEEK_SET)
        || fwrite(file->header, 1, 48, swap->stream) != 48) {
        return -1;
    }
    err = fclose(swap->stream);
    swap->stream = NULL;
    if (err || open_read(swap, file)) return -1;
    swap->phase = VERIFYING;
    swap->buffer = plat_block_realloc(NULL, CHUNK);
    return swap->buffer ? 0 : -1;
}

int
prp_swap_step(PrpSwap *swap, const unsigned char *source, PrpSwapFile **saved,
              unsigned char **restored)
{
    PrpSwapFile *file = swap->current;
    unsigned char checksum[4], *bytes, tail;
    size_t i, n;
    int err;

    if (!file) return SWAP_FAILURE;
    n = file->length - swap->offset;
    if (n > CHUNK) n = CHUNK;
    if (swap->phase == WRITING) {
        if (!source) {
            goto fail;
        }
        source += swap->offset;
        if (swap->offset + n == file->length && file->tail_mask != 0xff) {
            tail = source[n - 1] & file->tail_mask;
            if (n > 1 && fwrite(source, 1, n - 1, swap->stream) != n - 1) {
                goto fail;
            }
            if (fwrite(&tail, 1, 1, swap->stream) != 1) {
                goto fail;
            }
        } else if (fwrite(source, 1, n, swap->stream) != n) {
            goto fail;
        }
    } else {
        bytes = swap->buffer;
        if (swap->phase == READING) {
            bytes += swap->offset;
        }
        if (fread(bytes, 1, n, swap->stream) != n) {
            goto fail;
        }
        source = bytes;
    }
    for (i = 0; i < n; i++) {
        unsigned char value = source[i];

        if (swap->phase == WRITING && swap->offset + i + 1 == file->length) {
            value &= file->tail_mask;
        }
        swap->checksum = (swap->checksum ^ value) * 16777619u;
    }
    swap->offset += n;
    if (swap->offset < file->length) return SWAP_MORE;
    if (swap->phase == WRITING) {
        if (finish_write(swap)) {
            goto fail;
        }
        return SWAP_MORE;
    }
    put32(checksum, swap->checksum);
    if (memcmp(checksum, file->header + 44, 4) || fread(checksum, 1, 1, swap->stream)
        || ferror(swap->stream)) {
        goto fail;
    }
    err = fclose(swap->stream);
    swap->stream = NULL;
    if (err) {
        goto fail;
    }
    if (swap->phase == READING) {
        *restored = swap->buffer;
        swap->buffer = NULL;
        file->retired = FINDER_TRUE;
    } else {
        file->verified = FINDER_TRUE;
        *saved = file;
    }
    swap->current = NULL;
    prp_swap_cancel(swap);
    return SWAP_DONE;

fail:
    prp_swap_cancel(swap);
    return SWAP_FAILURE;
}

/* Only remove paths acquired by exclusive create in this session. Check
 * identity again for completed files, including after a failed restore. */
static int
remove_owned(PrpSwapFile *file)
{
    char host[PLAT_PATH_N];
    unsigned char identity[28];
    FILE *fp;
    size_t n;

    if (plat_host_path(file->path, host, sizeof(host))) return -1;
    fp = fopen(host, "rb");
    if (!fp) return errno == ENOENT ? 0 : -1;
    n = fread(identity, 1, sizeof(identity), fp);
    if (fclose(fp) || (file->verified && n != sizeof(identity))
        || memcmp(identity, file->header, n)) {
        return -1;
    }
    return unlink(host);
}

int
prp_swap_collect(PrpSwap *swap)
{
    int i, failed = 0;

    for (i = 0; i < PRP_PAGE_LIMIT; i++) {
        PrpSwapFile *file = &swap->files[i];

        if (file == swap->current || !file->retired) continue;
        if (file->attempts < DELETE_TRIES && !remove_owned(file)) {
            memset(file, 0, sizeof(*file));
        } else {
            if (file->attempts < DELETE_TRIES) {
                file->attempts++;
            }
            failed++;
        }
    }
    return failed;
}

int
prp_swap_dispose(PrpSwap *swap)
{
    int i;

    prp_swap_cancel(swap);
    for (i = 0; i < PRP_PAGE_LIMIT; i++) {
        if (swap->files[i].path[0]) {
            swap->files[i].retired = FINDER_TRUE;
        }
    }
    for (i = 0; i < DELETE_TRIES; i++) {
        if (!prp_swap_collect(swap)) return 0;
    }
    return -1;
}
