#ifndef KYU_BOOKMARKS_H
#define KYU_BOOKMARKS_H

#include "apps/kyushiki/wrp_proto.h"

typedef struct {
    char name[256], url[KYU_URL_N];
} KyuBookmark;

typedef struct {
    KyuBookmark *rows;
    int count;
} KyuBookmarks;

int kyu_bookmark_url(const char *url);
int kyu_bookmark_name(const char *name);
int kyu_bookmarks_load(KyuBookmarks *list);
int kyu_bookmarks_change(KyuBookmarks *list, int row, const KyuBookmark *value,
                         int move);

#endif
