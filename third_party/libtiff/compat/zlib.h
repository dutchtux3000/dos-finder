/* zlib names for libtiff's Deflate codec.
 * The bodies are miniz from third_party/zip/miniz.h. Symbols stay
 * static in this translation unit so they do not collide with the
 * copy linked from third_party/zip/zip.c. No second zlib, and MGRX
 * does not link zlib. */
#ifndef FINDER_TIFF_ZLIB_H
#define FINDER_TIFF_ZLIB_H

#include <assert.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MINIZ_NO_ARCHIVE_APIS
#define MINIZ_NO_ARCHIVE_WRITING_APIS
#define MINIZ_NO_STDIO
#define MINIZ_NO_TIME
#define MINIZ_NO_ZLIB_COMPATIBLE_NAMES
#define MINIZ_EXPORT static
/* Three helpers are declared `extern MINIZ_EXPORT`. Drop that extern
 * so the static definition is the only one. */
#define extern
#include "miniz.h"
#undef extern

typedef unsigned char Byte;
typedef unsigned int uInt;
typedef mz_ulong uLong;
typedef Byte Bytef;

#define Z_NULL 0
#define Z_NO_FLUSH MZ_NO_FLUSH
#define Z_PARTIAL_FLUSH MZ_PARTIAL_FLUSH
#define Z_SYNC_FLUSH MZ_SYNC_FLUSH
#define Z_FULL_FLUSH MZ_FULL_FLUSH
#define Z_FINISH MZ_FINISH
#define Z_OK MZ_OK
#define Z_STREAM_END MZ_STREAM_END
#define Z_NEED_DICT MZ_NEED_DICT
#define Z_ERRNO MZ_ERRNO
#define Z_STREAM_ERROR MZ_STREAM_ERROR
#define Z_DATA_ERROR MZ_DATA_ERROR
#define Z_MEM_ERROR MZ_MEM_ERROR
#define Z_BUF_ERROR MZ_BUF_ERROR
#define Z_VERSION_ERROR MZ_VERSION_ERROR
#define Z_NO_COMPRESSION MZ_NO_COMPRESSION
#define Z_BEST_SPEED MZ_BEST_SPEED
#define Z_BEST_COMPRESSION MZ_BEST_COMPRESSION
#define Z_DEFAULT_COMPRESSION MZ_DEFAULT_COMPRESSION
#define Z_DEFAULT_STRATEGY MZ_DEFAULT_STRATEGY
#define Z_DEFLATED MZ_DEFLATED
#define Z_BINARY 0
#define MAX_WBITS 15
#define MAX_MEM_LEVEL 9
#define ZLIB_VERSION MZ_VERSION

/* Same type as mz_stream, so tif_zip.c and miniz share the object. */
typedef mz_stream z_stream;
typedef mz_streamp z_streamp;

static int
deflateInit(z_streamp strm, int level)
{
    return mz_deflateInit(strm, level);
}

static int
deflate(z_streamp strm, int flush)
{
    return mz_deflate(strm, flush);
}

static int
deflateEnd(z_streamp strm)
{
    return mz_deflateEnd(strm);
}

static int
deflateReset(z_streamp strm)
{
    return mz_deflateReset(strm);
}

static int
deflateParams(z_streamp strm, int level, int strategy)
{
    /* Finder only reads. libtiff calls this when a writer changes
     * ZipQuality on an open encoder. */
    (void)strm;
    (void)level;
    (void)strategy;
    return Z_OK;
}

static int
inflateInit(z_streamp strm)
{
    return mz_inflateInit(strm);
}

static int
inflate(z_streamp strm, int flush)
{
    return mz_inflate(strm, flush);
}

static int
inflateEnd(z_streamp strm)
{
    return mz_inflateEnd(strm);
}

static int
inflateReset(z_streamp strm)
{
    return mz_inflateReset(strm);
}

#endif
