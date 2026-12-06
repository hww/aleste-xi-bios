/* manifest.h */
#ifndef MANIFEST_H
#define MANIFEST_H
#include <stddef.h>
#include <stdint.h>
/* Returns 1 if up-to-date, 0 if rebuild needed, -1 on error. */
int msxdisk_is_up_to_date(const char *folder, const char *image_path);
int msxdisk_write_manifest(const char *folder, const char *image_path);
#endif