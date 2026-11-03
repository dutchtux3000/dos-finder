/* Finder build of libtiff 4.7.2. Not an upstream header.
 * Client I/O reads a memory buffer, so mmap stays off. */
#ifndef FINDER_TIF_CONFIG_H
#define FINDER_TIF_CONFIG_H

#include "tiffconf.h"

#define HAVE_ASSERT_H 1
#define HAVE_FCNTL_H 1
#define HAVE_STRINGS_H 1
#define HAVE_SYS_TYPES_H 1
#define HAVE_UNISTD_H 1
#define HAVE_FSEEKO 1

#define PACKAGE "libtiff"
#define PACKAGE_NAME "libtiff"
#define PACKAGE_TARNAME "tiff"
#define PACKAGE_VERSION "4.7.2"
#define PACKAGE_STRING "libtiff 4.7.2"
#define PACKAGE_BUGREPORT "https://gitlab.com/libtiff/libtiff"
#define PACKAGE_URL "https://libtiff.gitlab.io/libtiff/"

#if SIZE_MAX > 0xffffffffu
#define SIZEOF_SIZE_T 8
#else
#define SIZEOF_SIZE_T 4
#endif

#define STRIP_SIZE_DEFAULT 8192
#define TIFF_MAX_DIR_COUNT 1048576
#define WORDS_BIGENDIAN 0

/* DJGPP printf has no %z length. size_t there is unsigned int. */
#if defined(__DJGPP__)
#define TIFF_SIZE_FORMAT "u"
#define TIFF_SSIZE_FORMAT "d"
#else
#define TIFF_SIZE_FORMAT "zu"
#if SIZEOF_SIZE_T == 8
#define TIFF_SSIZE_FORMAT PRId64
#elif SIZEOF_SIZE_T == 4
#define TIFF_SSIZE_FORMAT PRId32
#else
#error "Unsupported size_t size"
#endif
#endif

#endif
