#ifndef ARCADEPORT_MIDTUNIT_RUN_H
#define ARCADEPORT_MIDTUNIT_RUN_H

#include <stddef.h>
#include <stdint.h>

/* Midway T-Unit path of the ArcadePort runtime, called from arcadeport.c. */
int midtunit_app_is_set(const char *name); /* machine id for a MAME set name, 0 if not Midway T-Unit */
int midtunit_app_run(int argc, char **argv, const uint8_t *overlay, size_t overlay_size,
                     int overlay_id, const char *zip, const char *machine_arg,
                     int nframes, const char *framedir, const char *script, const char *wavpath,
                     const char *exe_dir, const char *ini_base);

#endif
