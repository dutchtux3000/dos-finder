#ifndef KYU_PIC_H
#define KYU_PIC_H

/* AB8, ABM, and ABM3. No graphics library. */

enum { KYU_PIC_INDEX = 1, KYU_PIC_BITS = 2 };

typedef struct KyuPic {
    int w, h;
    int kind;
    int colors;
    unsigned char *pal;
    unsigned char *pix;
} KyuPic;

int kyu_decode_picture(const unsigned char *in, long n, KyuPic *pic);
void kyu_pic_free(KyuPic *pic);

#endif
