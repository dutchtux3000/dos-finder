#ifndef PRP_SWAP_H
#define PRP_SWAP_H

#include <stdio.h>
#include "apps/kyushiki/prp_proto.h"
#include "fs/fs.h"

typedef struct {
    uint32_t session, page, slot_generation, revision, display;
    uint32_t width, height, bits;
} PrpSwapKey;

typedef struct {
    char path[FS_PATH_N];
    unsigned char header[48];
    size_t length;
    unsigned char tail_mask;
    int retired, attempts, verified;
} PrpSwapFile;

/* One transaction per browser. The caller owns the source until verification. */
typedef struct {
    PrpSwapFile files[PRP_PAGE_LIMIT], *current;
    FILE *stream;
    unsigned char *buffer;
    size_t offset;
    uint32_t checksum;
    unsigned serial;
    int phase;
} PrpSwap;

enum { SWAP_FAILURE = -1, SWAP_NO_RAM = -2, SWAP_DONE = 0, SWAP_MORE = 1 };

int prp_swap_save(PrpSwap *swap, const PrpSwapKey *key);
int prp_swap_load(PrpSwap *swap, const PrpSwapKey *key, PrpSwapFile *file);
/* On completion a save returns an owned file, a load returns a pixel block. */
int prp_swap_step(PrpSwap *swap, const unsigned char *source, PrpSwapFile **saved,
                  unsigned char **restored);
void prp_swap_cancel(PrpSwap *swap);
int prp_swap_collect(PrpSwap *swap);
int prp_swap_dispose(PrpSwap *swap);

#endif
