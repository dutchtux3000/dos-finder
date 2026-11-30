#ifndef FINDER_EDITOR_VIEW_H
#define FINDER_EDITOR_VIEW_H

#include "apps/editor/editor.h"

#define ED_CHW 8
#define ED_CHH 14

unsigned editor_index_from_xy(EditorDoc *d, UiWindow *w, int mx, int my);
void editor_update_content_size(EditorDoc *d, UiWindow *w);
void editor_scroll_to_caret(EditorDoc *d, UiWindow *w);

#endif
