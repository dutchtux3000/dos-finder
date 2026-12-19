#ifndef FINDER_ASSOC_H
#define FINDER_ASSOC_H

#include "shell/prefs.h"

/* One declared extension, without the dot. Twelve characters fit JPEG. */
#define APP_EXT_MAX 16
#define APP_ICON_N 16
#define APP_CLAIM_MAX 192

enum { ASSOC_OPEN = 0, ASSOC_CHOOSE, ASSOC_MISSING, ASSOC_NONE, ASSOC_TEXT };

typedef struct AssocClaim {
    char app[APP_ID_N];
    char ext[APP_EXT_N];
    char icon[APP_ICON_N];
} AssocClaim;

typedef struct AssocDecision {
    int kind;
    char app[APP_ID_N];
    char icon[APP_ICON_N];
    int declares;
} AssocDecision;

typedef struct AssocCandidate {
    char id[APP_ID_N];
    char label[80];
    int declares;
    int missing;
} AssocCandidate;

typedef struct AssocChoose {
    const char *title;
    const char *const *labels;
    int count;
    int selected;
    int hilite;
    const char *check;
    int check_on;
    int (*row_check)(void *ctx, int row);
    void *row_ctx;
    const char *ok_label;
    int allow_clear;
} AssocChoose;

/* Pure. saved_app NULL or empty means no user override. */
void assoc_decide(const AssocClaim *claims, int n, const char *ext,
                  const char *saved_app, AssocDecision *out);
/* 1 when the effective default names an icon. 0 keeps the built-in icon. */
int assoc_icon_of(const AssocClaim *claims, int n, const char *filename,
                  const char *saved_app, char *icon, int cap);
/* Suffix after the last dot of the file name. Empty when it is not a claim. */
void assoc_ext_of(const char *filename, char *ext, int cap);
int assoc_parse_extension_list(const char *list, char exts[][APP_EXT_N], int max);
int assoc_icon_name_ok(const char *name);
int assoc_factory(const char *ext, char *app, int app_n, char *icon, int icon_n);
int assoc_factory_count(void);
void assoc_factory_row(int index, char *ext, int ext_n, char *app, int app_n,
                       char *icon, int icon_n);
const char *assoc_resident_name(const char *id);

/* Filled by the manifest scan. The Linux build also supplies linked claims. */
void assoc_cache_reset(void);
void assoc_parse_begin(const char *id);
int assoc_parse_extensions(const char *list);
void assoc_parse_icon(const char *ext, const char *icon);
int assoc_parse_dropped(void);
void assoc_parse_commit(void);
void assoc_parse_abort(void);
int assoc_collect(AssocClaim *out, int cap);
/* Whether Finder can use Text Editor for files with no declared handler. */
int assoc_text_available(void);
int assoc_viewer_available(void);

/* Live prefs and the in-memory catalog. The decision tests do not call these. */
void assoc_saved(const char *ext, char *app, int app_n);
int assoc_store(const char *ext, const char *app);
int assoc_app_declares(const char *id, const char *ext);
void assoc_decide_live(const char *filename, AssocDecision *out);
int assoc_icon_name(const char *filename, char *icon, int n);

/* -1 cancel, -2 Use Finder Default, otherwise the chosen row. */
int assoc_choose(AssocChoose *choice);
int assoc_prompt_open(const char *logical, const char *title);
int assoc_edit_overrides(FinderPrefs *draft);
/* Sorted extension rows for the Settings list. Returns how many were stored. */
#define ASSOC_LABEL_N 80
int assoc_extension_rows(const FinderPrefs *draft, char exts[][APP_EXT_N],
                         char labels[][ASSOC_LABEL_N], int cap);
/* Claimant chooser for one extension. 1 when the draft changes. */
int assoc_edit_extension(FinderPrefs *draft, const char *ext);
/* One file in the focused folder, Search or desktop. The optional size
 * comes from the folder listing for remote transfer progress. */
int app_selected_file(char *path, int path_n, unsigned long *size);
int app_open_with_enabled(void);
void app_open_with(void);

#endif
