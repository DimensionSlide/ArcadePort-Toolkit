#ifndef ARCADEPORT_TMNT_RUN_H
#define ARCADEPORT_TMNT_RUN_H

#include <stddef.h>
#include <stdint.h>

/* Konami GX072 (The TMNT) path of the ArcadePort runtime, called from arcadeport.c. */
int tmnt_app_is_set(const char *name);
int tmnt_app_run(int argc, char **argv, const uint8_t *overlay, size_t overlay_size,
                     int overlay_id, const char *zip, const char *machine_arg,
                     int nframes, const char *framedir, const char *script, const char *wavpath,
                     const char *exe_dir, const char *ini_base);

#endif
