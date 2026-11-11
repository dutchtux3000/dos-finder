#include "fileui/fileui.h"
#include "res/resources.h"
#ifndef FINDER_INSTALL
#include "fs/fs.h"

const UiIcon *
icon_for_name(int is_dir, const char *name)
{
    if (is_dir) {
        return icon_folder();
    }
    if (fs_is_app_name(name)) {
        return icon_program();
    }
    if (fs_is_image_name(name)) {
        return icon_image();
    }
    if (fs_is_midi_name(name)) {
        return icon_midi();
    }
    if (fs_is_sound_name(name)) {
        return icon_sound();
    }
    if (fs_is_zip_name(name)) {
        return icon_zip();
    }
    if (fs_is_text_name(name)) {
        return icon_document();
    }
    return icon_file();
}
#endif
