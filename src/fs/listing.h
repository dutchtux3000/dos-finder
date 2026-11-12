#ifndef FINDER_FS_LISTING_H
#define FINDER_FS_LISTING_H

#include "fs/fs.h"

/* Internal builders for owned compact listings. */
int fs_listing_append(FolderListing *listing, const FolderEntry *entry);
int fs_zip_read_listing(const char *logical, FolderListing *listing);

#endif
