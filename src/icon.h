/* Mac-like Finder icons for DOS - 16 colors */
#ifndef ICON_H
#define ICON_H

#include <stdint.h>

/* Icon dimensions */
#define ICON_WIDTH    16
#define ICON_HEIGHT   16

/* Color palette (black background) */
typedef struct {
    uint8_t black;     /* B0 - Background */
    uint8_t blue;      /* B1 - Finder Blue */
    uint8_t green;     /* B2 - Folder Green */
    uint8_t brown;     /* B3 - Disk Brown */
    uint8_t purple;    /* B4 - Highlight Purple */
} IconPalette;

/* Icon definitions (bitmaps) */
extern const char* apple_logo_bits[];
extern const char* trash_icon_bits[];
extern const char* folder_icon_bits[];
extern const char* generic_file_bits[];
extern const char* text_file_bits[];
extern const char* program_file_bits[];

#endif /* ICON_H */
