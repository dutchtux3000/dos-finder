#ifndef FINDER_FOLDER_COMMENTS_H
#define FINDER_FOLDER_COMMENTS_H

#include <stdio.h>

#include "shell/folder_state.h"

/* Name stays at least this wide. Comment is hidden until Size, Kind,
 * Date, and a 200 px Comment column fit beside it. */
#define FOLDER_LIST_NAME_MIN 80

/* 1 when List view should draw the Comment column. */
int folder_list_shows_comment(int content_w, int enabled, int has_file);
/* Copy the first line, at most FOLDER_COMMENT_CHARS, with no ellipsis. */
void folder_comment_first_line(char *dst, int dst_n, const char *text);
/* enabled 0 drops the cache and does not read. Does not touch preferences.
 * A missing sidecar leaves the column hidden. An empty sidecar still
 * counts as present. A read error is logged and is not an alert. */
int folder_comments_sync(FolderView *v, int enabled);
/* Walk an open DESCRIPT.ION. exact 1 compares names with strcmp.
 * label is the path written to the log. The caller closes file. */
int folder_comments_sync_file(FolderView *v, FILE *file, int exact, const char *label);
/* The sidecar is present but was not read. Cells stay blank. */
void folder_comments_mark_present(FolderView *v);
/* First stored line for this listing record, or "". */
const char *folder_comments_text(const FolderView *v, const FolderRecord *file);

#endif
