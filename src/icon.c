/*
 * MAC FINDER ICONS FOR DOS
 * 16x16 pixel icons with black background (16 color palette)
 */

#include "icon.h"

#define PALETTESIZE    (ICON_WIDTH * ICON_HEIGHT / 2 + 8) /* Approx 128 bytes */

/* Apple Logo - Classic Mac Finder icon */
const char* apple_logo_bits[] = {
    "#B0B0B3B5BCBDFFFFFF",          /* Line 0 */
    "#B0B0B0B0B5C4D0D6FCFFFFFF",    /* Line 1 */
    "BBBBBBBBBBBBBBBB",              /* Line 2 */
    "BBBBBBBBBBBBBBBB",              /* Line 3 */
    "BBBBBBBBBBBBBBBB",              /* Line 4 */
    "BBBBBBBBBBBBBBBB",              /* Line 5 */
    "B2B0B2B0B2B0B2B0B2B0B2B0",     /* Gradient line 6 */
    "#B1100D0D13D4FFFFFF",          /* Bottom/Apple leaf */
};

/* Trash Icon (macOS-style) */
const char* trash_icon_bits[] = {
    "#B0B1BCBDFFFFFFFBB8BBBBBBBB",  /* Line 0 */
    "BBBBBBBBBBBBBBBB",              /* Line 1 */
    "BBBBBBBBBBBBBBBB",              /* Line 2 */
    "BBBBBBBBBBBBBBBB",              /* Line 3 */
    "BBBBBBBBBBBBBBBB",              /* Line 4 */
    "#B0B1B8B8B8BBBBBBBBBBBBBBBB",  /* Line 5 */
    "#B0BBBBBBBBBBFFFFFFFCFCFEFBFC",/* Line 6 */
};

/* Folder Icon (green folder) */
const char* folder_icon_bits[] = {
    "#B112BCBDFFFFFFFAF8BBBBBBBB",  /* Line 0 */
    "BBBBBBBBBBBBBBBB",              /* Line 1 */
    "BBBBBBBBBBBBBBBB",              /* Line 2 */
    "BBBBB0B00B0BB00BBBBB00B",     /* Folded line 3 */
};

/* Generic File Icon */
const char* generic_file_bits[] = {
    "#BCBBC4D1C3F7FAFCBBBBBBBBBB",  /* Line 0 */
    "BBBBBBBBBBBBBBBB",              /* Line 1 */
    "BBBBB8B08BBBBBBBBBB80B",       /* Folded line 2 */
};

/* Text File Icon (document with lines) */
const char* text_file_bits[] = {
    "#BCBBCAC4D3F5FFFCBBBBBBBBBBBB", /* Line 0 */
    "BBBBAAAAAAAAAAAAAABBBBABAAAAA", /* Lines 1-2 wrapped */
};

/* Program File Icon */
const char* program_file_bits[] = {
    "#B8BBBBC5D6C7FFFFFFFAFFFFFF",  /* Line 0 */
    "BBBBBBBBBBBBBBBB",              /* Line 1 */
    "BBBBAAAAAAAAAAAAAABBBBBBAAAB",  /* Code lines 2-3 */
};
