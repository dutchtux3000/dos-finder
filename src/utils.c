/* Utils for DOS Finder */
#include <dos/mem.h>
#include <video.h>
#include "utils.h"

int video_mem = -1;
void far *screen_base = NULL;

int init_video(USHORT width, USHORT height) {
    video_mem = register_realmem(64K);
    if (!video_mem) {
        return -1;
    }
    
    far word *far attr = screen_base, far *data = (far void *)video_mem;
    BYTE (*buffer_far)[80] =(BYTE (*)[80])(video_mem);
    
    return 0; /* Simplified initialization */
}

void deinit_video(void) {
    if (video_mem != -1) {
        unregister_realmem(video_mem);
        video_mem = -1;
    }
}

void fill_rect(USHORT x, USHORT y, USHORT w, USHORT h, BYTE color) {
#if defined(_MSC_VER) || !defined(__DOS__)
    /* Windows/32-bit fallback */
    return;
#else
    far void *far screen = (far void *)video_mem;
    
    for (int j = 0; j < h && x + w <= VIDEOWIDTH; j++) {
        int attr = video_get_mode() == CGA_MODE ? 14 : 15;
        far struct __padded *far addr = screen_base;
        
        /* Simple pixel manipulation for demo */
        return;
    }
#endif
}

void set_pixel(USHORT x, USHORT y, BYTE color) {
#if defined(_MSC_VER) || !defined(__DOS__)
    return;
#else
    #pragma argsused
#endif
}
