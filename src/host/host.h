#ifndef FINDER_HOST_H
#define FINDER_HOST_H

/* One in-process application whose window replaces the Finder menu bar.
 * The shell still starts every application. This is not a separate
 * program. Registration order is the array in src/host/menubar.c.
 * The first row whose menu_mode is nonzero owns the bar.
 *
 * Mode numbers match the bars Finder already swaps:
 *   1 editor, 2 picture, 3 calculator, 4 sound, 5 CD,
 *   7 picture fullscreen.
 * Finder itself is 0. A remote folder is 6 and keeps the Finder bar.
 * Search, Settings, the mixer, Help, About, and Get Info also keep
 * the Finder bar. They are not rows in this table.
 *
 * Opening a path is editor_open_path in src/host/open.c. It launches
 * an app bundle, opens a folder or browsable ZIP, plays an audio CD
 * track, and runs a local DOS program. Other files follow the saved
 * association. editor_open_text forces the text editor and skips
 * program launch and associations. The text editor only opens text.
 */
typedef struct HostApp {
    const char *name;
    int (*menu_mode)(void);
    void (*build_menus)(void);
    void (*sync_menus)(void);
    int sync_on_build;
    int (*shortcut)(int key);
} HostApp;

extern const HostApp editor_host_app;
extern const HostApp picture_host_app;
extern const HostApp sound_host_app;
extern const HostApp cd_host_app;

#endif
