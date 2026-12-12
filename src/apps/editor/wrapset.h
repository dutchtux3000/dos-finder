#ifndef FINDER_EDITOR_WRAPSET_H
#define FINDER_EDITOR_WRAPSET_H

/* Word Wrap lives in APPDATA/EDITOR.APP/SETTINGS.INI. Migration runs from
 * prefs_load so an upgrade still happens when the editor has never opened. */
int editor_migrate_wrap(void);
/* 0 on a stored value. The Edit menu calls this after flipping the live copy. */
int editor_wrap_commit(int wrap);
/* Drop the in-memory copy so the next read uses the file. Tests use this. */
void editor_wrap_reset(void);

#endif
