#ifndef PICEXT_H
#define PICEXT_H

/* Picture types, one list. To add a format:
 * 1. Add PIC_FMT_* and a PIC_IMAGE_EXTS row here.
 * 2. Add a row to g_codec in picload.c.
 * 3. If the decoder is not the stb_image copy in picload.c, add
 *    src/apps/picture/pic_<name>.c and list it in PIC_CODEC_SRCS.
 * JPEG uses two extensions and one id. Its decoder is pic_jpeg.c. */
#define PIC_FMT_BMP  1
#define PIC_FMT_PCX  2
#define PIC_FMT_JPG  3
#define PIC_FMT_PNG  4
#define PIC_FMT_GIF  5
#define PIC_FMT_TGA  6
#define PIC_FMT_PCD  7
#define PIC_FMT_TIF  8
/* Softimage PIC. The PIC_FMT_ prefix is the picture-format id. */
#define PIC_FMT_PIC  9

#define PIC_IMAGE_EXTS(X) \
    X(".BMP",  PIC_FMT_BMP) \
    X(".PCX",  PIC_FMT_PCX) \
    X(".JPG",  PIC_FMT_JPG) \
    X(".JPEG", PIC_FMT_JPG) \
    X(".PNG",  PIC_FMT_PNG) \
    X(".GIF",  PIC_FMT_GIF) \
    X(".TGA",  PIC_FMT_TGA) \
    X(".PCD",  PIC_FMT_PCD) \
    X(".TIF",  PIC_FMT_TIF) \
    X(".TIFF", PIC_FMT_TIF) \
    X(".PIC",  PIC_FMT_PIC)

#endif
