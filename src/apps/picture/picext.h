#ifndef PICEXT_H
#define PICEXT_H

/* Picture types, one list. To add a format:
 * 1. Add PIC_FMT_* and a PIC_IMAGE_EXTS row here.
 * 2. Map it to a decoder in picdxe.c. Add a format row in pic_stb.c
 *    if it uses that stb_image configuration.
 * 3. For a new decoder, wire its source into PIC_CODEC_SRCS and give
 *    its DOS module a build and release entry.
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
/* Photoshop PSD. stb_image in pic_stb.c reads the composite. */
#define PIC_FMT_PSD  10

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
    X(".PIC",  PIC_FMT_PIC) \
    X(".PSD",  PIC_FMT_PSD)

#endif
