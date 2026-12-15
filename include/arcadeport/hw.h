#ifndef ARCADEPORT_HW_H
#define ARCADEPORT_HW_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Board-independent hardware layer.
   Recompiled CPU code never talks to a console SDK. It calls a board
   profile, and the profile calls this backend. A Windows SDL2 backend
   and a future PS1 / Saturn / Dreamcast backend implement the same
   function table. The core stays free of OS headers. */

typedef struct ap_frame_info {
    int width;
    int height;
    /* refresh_hz = refresh_num / refresh_den. Keep it rational so 59.637405
       and 65.955649 do not get rounded away before the scheduler sees them. */
    int refresh_num;
    int refresh_den;
} ap_frame_info;

typedef struct ap_backend ap_backend;

struct ap_backend {
    void *userdata;
    int (*init)(ap_backend *backend, const ap_frame_info *info, int scale);
    void (*shutdown)(ap_backend *backend);
    /* argb is packed 0xAARRGGBB, pitch is in pixels. The backend scales
       with an integer factor; it does not filter. */
    void (*present)(ap_backend *backend, const uint32_t *argb,
                    int width, int height, int pitch_px);
    /* Bits are board-defined. The Leland stub uses bit 0 as a quit request
       from the host window. */
    uint32_t (*poll_input)(ap_backend *backend);
    int (*should_quit)(ap_backend *backend);
};

#ifdef __cplusplus
}
#endif

#endif
