#ifndef WRP_PICFMT_H
#define WRP_PICFMT_H

/* AB8, ABM, and ABM3. No graphics library. */

enum { WRP_PIC_INDEX = 1, WRP_PIC_BITS = 2 };

typedef struct WrpPic {
    int w, h;
    int kind;
    int colors;
    unsigned char *pal;
    unsigned char *pix;
} WrpPic;

int wrp_decode_picture(const unsigned char *in, long n, WrpPic *pic);
void wrp_pic_free(WrpPic *pic);

#endif
