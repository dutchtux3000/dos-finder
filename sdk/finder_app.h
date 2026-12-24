#ifndef FINDER_APP_SDK_H
#define FINDER_APP_SDK_H

#include <stdint.h>

/* Append compatible fields to sized records. Use one minor for compatible
 * additions in a Finder release cycle, as documented in AGENTS.md. */
#define DF_APP_ABI_MAJOR 1u
#define DF_APP_ABI_MINOR 1u

typedef uint32_t DfAppHandle;
typedef uint32_t DfAppWindow;
typedef uint32_t DfAppPaint;
typedef uint32_t DfAppDocument;
typedef uint32_t DfAppActivity;

enum {
    DF_APP_AUDIO_BUSY = 3,
    DF_APP_OK = 0,
    DF_APP_ERROR = -1,
    DF_APP_UNHANDLED = 0,
    DF_APP_HANDLED = 1,
    DF_APP_CLOSE_CANCEL = 0,
    DF_APP_CLOSE_ALLOW = 1
};
enum {
    DF_APP_EVENT_KEY = 1,
    DF_APP_EVENT_POINTER_DOWN,
    DF_APP_EVENT_POINTER_UP,
    DF_APP_EVENT_POINTER_MOVE,
    DF_APP_EVENT_COMMAND,
    DF_APP_EVENT_DISPLAY_WILL_CHANGE,
    DF_APP_EVENT_DISPLAY_DID_CHANGE,
    DF_APP_EVENT_ACTIVITY_HOLD,
    DF_APP_EVENT_ACTIVITY_RELEASE,
    DF_APP_EVENT_DIALOG,
    DF_APP_EVENT_DOCUMENT_MOVED
};
enum { DF_APP_EVENT_GROUP_DISPLAY = 1 };
enum { DF_APP_MOD_SHIFT = 1, DF_APP_MOD_CTRL = 2, DF_APP_MOD_ALT = 4 };
enum {
    DF_APP_KEY_BACKSPACE = 8,
    DF_APP_KEY_TAB = 9,
    DF_APP_KEY_ENTER = 13,
    DF_APP_KEY_ESCAPE = 27,
    DF_APP_KEY_BACKTAB = 256,
    DF_APP_KEY_LEFT = 257,
    DF_APP_KEY_UP,
    DF_APP_KEY_RIGHT,
    DF_APP_KEY_DOWN,
    DF_APP_KEY_HOME,
    DF_APP_KEY_END
};
enum { DF_APP_FONT_UI = 0, DF_APP_FONT_SMALL = 1 };
enum { DF_APP_WORK_NORMAL = 1, DF_APP_WORK_MODAL = 2, DF_APP_WORK_SCREENSAVER = 4 };
enum { DF_APP_ACTIVITY_STREAM = 1, DF_APP_ACTIVITY_DEVICE = 2 };
enum { DF_APP_HOLD_SCAN = 1, DF_APP_HOLD_MUTATION = 2, DF_APP_HOLD_DEVICE = 3 };
enum { DF_APP_DIALOG_ALERT = 1, DF_APP_DIALOG_CONFIRM = 2, DF_APP_DIALOG_OPEN = 3 };
enum { DF_APP_CLOSE_USER = 1, DF_APP_CLOSE_SHUTDOWN = 2 };
enum { DF_APP_LAUNCH_MENU = 1, DF_APP_LAUNCH_PATH = 2, DF_APP_LAUNCH_RESTORE = 3 };
enum {
    DF_APP_SOURCE_LOCAL = 1,
    DF_APP_SOURCE_ZIP,
    DF_APP_SOURCE_REMOTE,
    DF_APP_SOURCE_REMOTE_ZIP
};
enum { DF_APP_DOC_SAVE = 1, DF_APP_DOC_SAVE_AS = 2 };
enum { DF_APP_SEEK_SET = 0, DF_APP_SEEK_CUR = 1, DF_APP_SEEK_END = 2 };

/* size_bytes and mtime are -1 when Finder does not know them. name is the
 * original file or member name. location is the logical source, never a
 * scratch path. extension has no dot. */
typedef struct DfAppDocumentInfo {
    uint32_t size;
    uint32_t source;
    uint32_t flags;
    int64_t size_bytes;
    int64_t mtime;
    char name[256];
    char extension[16];
    char location[260];
} DfAppDocumentInfo;

typedef struct DfAppRect {
    int32_t x, y, w, h;
} DfAppRect;

typedef struct DfAppOpenRequest {
    uint32_t size;
    uint32_t reason;
    DfAppDocument document;
    /* ABI 1.1. Borrowed state, present for DF_APP_LAUNCH_RESTORE. */
    const char *saved_state;
} DfAppOpenRequest;

typedef struct DfAppDocumentMove {
    const char *previous_path, *path;
} DfAppDocumentMove;

#define DF_APP_SESSION_STATE_MAX 63u

typedef struct DfAppEvent {
    uint32_t size;
    uint32_t kind;
    DfAppWindow window;
    uint32_t payload_size;
    const void *payload;
} DfAppEvent;

typedef struct DfAppKey {
    uint32_t key, modifiers;
} DfAppKey;

typedef struct DfAppPointer {
    int32_t x, y; /* Relative to window content. */
} DfAppPointer;

typedef struct DfAppWorkEvent {
    uint32_t size;
    uint32_t token;
    uint32_t context;
    uint32_t now_ms;
    uint32_t due_ms;
} DfAppWorkEvent;

/* Usable screen bounds are below the menu bar. indexed is 1 for a palette
 * screen. generation increases after each rebuilt drawing context. */
typedef struct DfAppDisplayInfo {
    uint32_t size;
    int32_t x, y, w, h;
    uint32_t depth;
    uint32_t indexed;
    uint32_t generation;
} DfAppDisplayInfo;

/* outcome is 1 when the requested mode is showing, 0 when the previous
 * mode was restored, and -1 when the rebuild failed. */
typedef struct DfAppDisplayEvent {
    uint32_t size;
    int32_t outcome;
    DfAppDisplayInfo info;
} DfAppDisplayEvent;

/* device is 0 for a stream. A CD activity uses the drive letter.
 * A zero DfAppActivity is invalid. */
typedef struct DfAppActivityDesc {
    uint32_t size;
    uint32_t activity_class;
    uint32_t device;
} DfAppActivityDesc;

typedef struct DfAppActivityEvent {
    uint32_t size;
    uint32_t activity;
    uint32_t token;
    uint32_t reason;
} DfAppActivityEvent;

/* Finder copies this and opens the dialog after the app returns.
 * text, accept, and cancel are NUL-terminated. accept and cancel
 * label a confirm. An open request returns a DfAppDialogEvent. */
typedef struct DfAppDialogRequest {
    uint32_t size;
    uint32_t kind;
    DfAppWindow window;
    uint32_t token;
    char text[160];
    char accept[16];
    char cancel[16];
} DfAppDialogRequest;

typedef struct DfAppDialogEvent {
    uint32_t size;
    uint32_t token;
    int32_t result;
    char path[260]; /* The selected Finder path. */
    /* Open returns 1 for a selection, 0 for cancellation, or
     * DF_APP_ERROR if Finder could not create a document. On success
     * document is borrowed until this callback returns. Retain it to
     * use it later. Other results and dialog types leave it zero. */
    DfAppDocument document;
} DfAppDialogEvent;

/* Audio tracks in table-of-contents order. Frames are Red Book, 75 per second. */
#define DF_APP_DISC_MAX 99

typedef struct DfAppDiscTrack {
    int32_t number;
    uint32_t start_frame;
    uint32_t frames;
} DfAppDiscTrack;

typedef struct DfAppDiscToc {
    uint32_t size;
    int32_t count;
    DfAppDiscTrack track[DF_APP_DISC_MAX];
} DfAppDiscToc;

/* A zero handle is invalid. All buffers and event pointers are borrowed
 * for the duration of a call; the host copies window titles and menu text. */
typedef struct DfAppHostApiV1 {
    uint32_t size;
    uint32_t abi_minor;
    DfAppWindow (*window_create)(DfAppHandle, const char *, int32_t, int32_t);
    int32_t (*window_raise)(DfAppHandle, DfAppWindow);
    int32_t (*window_close)(DfAppHandle, DfAppWindow);
    int32_t (*window_invalidate)(DfAppHandle, DfAppWindow);
    int32_t (*window_focused)(DfAppHandle, DfAppWindow);
    int32_t (*window_track_pointer)(DfAppHandle, DfAppWindow);
    int32_t (*menu_item)(DfAppHandle, DfAppWindow, const char *menu, const char *label,
                         uint32_t command, uint32_t ctrl_key, int32_t enabled);
    void (*draw_button)(DfAppPaint, const DfAppRect *, const char *, int32_t, int32_t);
    void (*draw_readout)(DfAppPaint, const DfAppRect *, const char *, int32_t, int32_t);
    int32_t (*clipboard_get)(DfAppHandle, char *, uint32_t);
    void (*clipboard_put)(DfAppHandle, const char *, uint32_t);
    void (*beep)(DfAppHandle);
    int32_t (*schedule_work)(DfAppHandle, uint32_t, uint32_t, uint32_t);
    void (*cancel_work)(DfAppHandle, uint32_t);
    /* Reads return byte count, zero for EOF, and a negative error. */
    uint32_t (*resource_open)(DfAppHandle, const char *);
    int32_t (*resource_read)(DfAppHandle, uint32_t, void *, uint32_t);
    void (*resource_close)(DfAppHandle, uint32_t);
    /* settings_get returns 1 for a value, 0 for absent, -1 for an error. */
    int32_t (*settings_get)(DfAppHandle, const char *, char *, uint32_t);
    int32_t (*settings_set)(DfAppHandle, const char *, const char *);
    int32_t (*settings_remove)(DfAppHandle, const char *);
    int32_t (*settings_commit)(DfAppHandle);
    /* document_read returns a byte count, zero at EOF, or a negative error.
     * document_open_read returns zero when the reader cannot be opened.
     * document_seek uses DF_APP_SEEK_SET, DF_APP_SEEK_CUR, or DF_APP_SEEK_END. */
    int32_t (*document_info)(DfAppHandle, DfAppDocument, DfAppDocumentInfo *);
    int32_t (*document_retain)(DfAppHandle, DfAppDocument);
    int32_t (*document_release)(DfAppHandle, DfAppDocument);
    uint32_t (*document_open_read)(DfAppHandle, DfAppDocument);
    int32_t (*document_read)(DfAppHandle, uint32_t, void *, uint32_t);
    int32_t (*document_seek)(DfAppHandle, uint32_t, int32_t, int32_t);
    void (*document_close)(DfAppHandle, uint32_t);
    /* subscribe_events selects DF_APP_EVENT_GROUP_DISPLAY and other groups.
     * display_info copies the current display record. */
    int32_t (*subscribe_events)(DfAppHandle, uint32_t);
    int32_t (*display_info)(DfAppHandle, DfAppDisplayInfo *);
    /* save_begin returns a save handle, or 0 when the save did not start.
     * mode is DF_APP_DOC_SAVE or DF_APP_DOC_SAVE_AS. A cancelled picker or
     * confirmation returns 0 and leaves the document unchanged.
     * save_write returns a byte count or a negative error.
     * save_commit returns an owned document for the saved source, or 0
     * when the save did not publish. save_abort drops staging. */
    uint32_t (*save_begin)(DfAppHandle, DfAppWindow, DfAppDocument, uint32_t);
    int32_t (*save_write)(DfAppHandle, uint32_t, const void *, uint32_t);
    uint32_t (*save_commit)(DfAppHandle, uint32_t);
    void (*save_abort)(DfAppHandle, uint32_t);
    /* activity_register returns 0 when the activity was not accepted.
     * dialog_request queues one picker or alert and returns DF_APP_OK,
     * or DF_APP_ERROR when a request is already waiting. */
    uint32_t (*activity_register)(DfAppHandle, const DfAppActivityDesc *);
    void (*activity_unregister)(DfAppHandle, DfAppActivity);
    int32_t (*dialog_request)(DfAppHandle, const DfAppDialogRequest *);
    /* One process-wide PCM stream. audio_open returns 0, 1 when no
     * device is available, 2 when memory runs out, or DF_APP_AUDIO_BUSY while held.
     * Pause retains ownership. Close, silence and unload release it.
     * Non-owners get ready=0, write/drain=-1 and no control. got_frames
     * receives the period the device accepted. audio_write takes
     * interleaved bytes. audio_drain returns 1 while the device is
     * still playing, 0 when it has finished, and -1 on failure. */
    int32_t (*audio_open)(DfAppHandle, int32_t rate, int32_t channels, int32_t bits,
                          int32_t frames, int32_t *got_frames);
    void (*audio_close)(DfAppHandle);
    int32_t (*audio_ready)(DfAppHandle);
    int32_t (*audio_write)(DfAppHandle, const void *pcm, int32_t bytes);
    int32_t (*audio_drain)(DfAppHandle);
    void (*audio_silence)(DfAppHandle);
    void (*audio_pause)(DfAppHandle);
    void (*audio_resume)(DfAppHandle);
    /* The drive plays the disc. disc_tracks lists audio tracks only.
     * disc_stop is one platform stop: the first pauses, the second clears.
     * disc_tracks, disc_play, disc_stop, disc_resume, and disc_position
     * return a platform errno, or 0. */
    int32_t (*disc_tracks)(DfAppHandle, int32_t letter, DfAppDiscToc *);
    int32_t (*disc_play)(DfAppHandle, int32_t letter, uint32_t start_frame,
                         uint32_t nframes);
    int32_t (*disc_stop)(DfAppHandle, int32_t letter);
    int32_t (*disc_resume)(DfAppHandle, int32_t letter);
    int32_t (*disc_position)(DfAppHandle, int32_t letter, uint32_t *frame,
                             int32_t *playing, int32_t *paused);
    void (*disc_keep_playing)(DfAppHandle, int32_t letter);
    /* Drawing coordinates are content-relative. Font is DF_APP_FONT_UI
     * or DF_APP_FONT_SMALL. slider_value matches the drawn thumb.
     * mixer_get and mixer_set use rows 0..3. levels_commit writes the
     * shared level file. log_line is one opt-in diagnostic line. */
    void (*draw_line)(DfAppPaint, int32_t x1, int32_t y1, int32_t x2, int32_t y2);
    void (*draw_text)(DfAppPaint, int32_t x, int32_t y, const char *, uint32_t font);
    void (*draw_slider)(DfAppPaint, int32_t x, int32_t y, int32_t length,
                        int32_t vertical, int32_t value, int32_t maximum);
    void (*draw_checkbox)(DfAppPaint, int32_t x, int32_t y, int32_t size, int32_t on,
                          int32_t pressed);
    void (*draw_focus)(DfAppPaint, int32_t x, int32_t y, int32_t w, int32_t h,
                       int32_t outset);
    int32_t (*slider_value)(int32_t position, int32_t length, int32_t maximum,
                            int32_t snap);
    int32_t (*mixer_get)(DfAppHandle, int32_t row, int32_t *level, int32_t *mute);
    int32_t (*mixer_set)(DfAppHandle, int32_t row, int32_t level, int32_t mute);
    int32_t (*levels_commit)(DfAppHandle);
    void (*log_line)(DfAppHandle, const char *line);
    /* ABI 1.1. Use Finder's menu bar for this owned window. */
    int32_t (*window_use_finder_menu)(DfAppHandle, DfAppWindow);
    /* ABI 1.1. Select a Finder Help topic by its HELP.ZIP filename.
     * NULL clears the association. An unknown topic leaves it unchanged. */
    int32_t (*window_set_help_topic)(DfAppHandle, DfAppWindow, const char *topic);
    /* Start a new shared Mixer controls session and clear save alert suppression. */
    void (*levels_begin)(DfAppHandle);
    /* ABI 1.1. Opt in from init. Open validates saved_state on restore. */
    int32_t (*session_enable)(DfAppHandle);
    /* Copy a local document location and printable ASCII state for a window.
     * With document 0, update state for the registered location. NULL state
     * clears the registration. */
    int32_t (*window_set_session)(DfAppHandle, DfAppWindow, DfAppDocument,
                                  const char *state);
} DfAppHostApiV1;

typedef struct DfAppApiV1 {
    uint32_t size;
    uint32_t abi_major;
    uint32_t min_host_minor;
    int32_t (*init)(const DfAppHostApiV1 *, DfAppHandle, void **);
    int32_t (*open)(void *, const DfAppOpenRequest *);
    int32_t (*event)(void *, const DfAppEvent *);
    void (*draw)(void *, DfAppWindow, DfAppPaint);
    void (*loop)(void *, const DfAppWorkEvent *);
    int32_t (*can_close)(void *, DfAppWindow, uint32_t);
    void (*closed)(void *, DfAppWindow, uint32_t);
    void (*shutdown)(void *);
} DfAppApiV1;

extern const DfAppApiV1 finder_app_v1;

#endif
