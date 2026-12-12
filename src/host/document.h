#ifndef FINDER_DOCUMENT_H
#define FINDER_DOCUMENT_H

#include <stdint.h>
#include <stdio.h>
#include "finder_app.h"
#include "fs/fs.h"

/* Borrowed document. Release it, or retain it and release that reference
 * later. A reader holds its own reference until document_close. */

uint32_t finder_document_open(const char *logical);
/* location is the connection path of this remote file. folder is the
 * connection directory the listing came from. remote is the server path. */
uint32_t finder_document_open_remote(const char *location, const char *folder,
                                     const char *remote, const char *name,
                                     unsigned long size, unsigned long mtime);
int finder_document_prepare(uint32_t doc, FsHooks *hooks);
int finder_document_read_path(uint32_t doc, char *out, int n);
/* Path used to identify a source in Finder's own filesystem namespace. */
int finder_document_logical_path(uint32_t doc, char *out, int n);
int finder_document_is_snapshot(uint32_t doc);
int finder_document_file_size(uint32_t doc, unsigned long *out);
int finder_document_error(uint32_t doc);
void finder_document_mark_readonly(uint32_t doc);

int finder_document_info(uint32_t doc, DfAppDocumentInfo *info);
int finder_document_retain(uint32_t doc);
int finder_document_retain_app(uint32_t doc, uint32_t app, uint32_t cookie);
int finder_document_release(uint32_t doc);
/* cookie matches an open in progress. A retain from that open is undone. */
int finder_document_release_during(uint32_t doc, uint32_t cookie);
uint32_t finder_document_open_read(uint32_t doc);
/* Borrowed FILE for a resident codec. document_close closes it. */
FILE *finder_document_reader_file(uint32_t reader);
int finder_document_read(uint32_t reader, void *buf, uint32_t n);
int finder_document_seek(uint32_t reader, int32_t offset, int whence);
void finder_document_close(uint32_t reader);
void finder_document_tag_reader(uint32_t reader, uint32_t app, uint32_t cookie);

typedef int (*FinderDocFetch)(const char *folder, const char *remote,
                              unsigned long size, const char *logical, FILE *file,
                              FsHooks *hooks);
void finder_document_set_fetch(FinderDocFetch fetch);

/* Save staging. A handle is index + 1. Commit and abort consume it.
 * begin returns 0 when the save does not start. write returns a byte
 * count or a negative error. commit returns an owned document, or 0.
 * begin_to writes an explicit destination and does not open the picker. */
enum {
    FINDER_SAVE_FAULT_NONE = 0,
    FINDER_SAVE_FAULT_WRITE = 1,
    FINDER_SAVE_FAULT_CLOSE = 2,
    FINDER_SAVE_FAULT_PUBLISH = 3,
    FINDER_SAVE_FAULT_ROLLBACK = 4,
    FINDER_SAVE_FAULT_MEMBER = 5
};
uint32_t finder_save_begin(uint32_t doc, uint32_t mode);
uint32_t finder_save_begin_to(uint32_t doc, const char *logical);
int finder_save_write(uint32_t save, const void *buf, uint32_t n);
uint32_t finder_save_commit(uint32_t save);
void finder_save_abort(uint32_t save);
void finder_save_set_fault(int fault);
const char *finder_save_message(void);
/* Drop retains and readers taken through the host during this open. */
void finder_document_fail_open(uint32_t cookie);
/* Drop every document a shutting-down app still holds. */
void finder_document_release_app(uint32_t app);

#endif
