#ifndef FINDER_ACTIVITY_H
#define FINDER_ACTIVITY_H

#include <stdint.h>
#include "finder_app.h"

/* Resident players and loaded apps share one registry.
 * A hold callback returns DF_APP_HANDLED once the activity is quiet,
 * or anything else when it cannot be held. Release drops one token.
 * Resume stays with the activity: a release is not a play command. */
typedef int (*AppActivityHoldFn)(void *ctx, uint32_t activity, uint32_t token,
                                 uint32_t reason);
typedef void (*AppActivityReleaseFn)(void *ctx, uint32_t activity, uint32_t token);

/* 0 when the class is unknown, the table is full, or a live matching
 * operation could not be acknowledged. The new activity is held before
 * this returns when a matching operation is already active. */
uint32_t app_activity_listen(uint32_t activity_class, uint32_t device,
                             AppActivityHoldFn hold, AppActivityReleaseFn release,
                             void *ctx);
/* Drop the activity without a release callback. A later release of its
 * old tokens does not reach a replacement. */
void app_activity_silence(uint32_t activity);

/* *op is 0 to open an operation, or an id returned earlier. 0 on success.
 * -1 when a necessary hold is refused: tokens added by this call are
 * released, and a new empty operation is cleared so *op comes back 0.
 * Acquiring a class this operation already holds does not send another
 * hold. device is a drive letter for DF_APP_ACTIVITY_DEVICE. */
int app_activity_acquire(uint32_t reason, uint32_t activity_class, uint32_t device,
                         uint32_t *op);
void app_activity_release_op(uint32_t op);

/* Copy, Move, and Delete hold a streaming activity. Search holds one
 * for a scan and never a device. Only Copy of a real volume also holds
 * a device activity for that letter. *op is kept when it is already set.
 * -1 releases the whole operation and stores 0. */
int app_file_hold_begin(const char *title, const char *path, uint32_t *op);

typedef int (*AppDialogOpenFn)(const DfAppDialogRequest *req, DfAppDialogEvent *event);

/* One outstanding request. Finder copies it and opens it later. */
int app_dialog_submit(uint32_t app, const DfAppDialogRequest *req);
void app_dialog_drop_window(uint32_t window);
/* 1 when a request was opened. The pending slot is cleared first. */
int app_dialog_flush(AppDialogOpenFn open, uint32_t *app, uint32_t *window,
                     DfAppDialogEvent *event);

#endif
