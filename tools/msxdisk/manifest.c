/* manifest.c */
#include "manifest.h"
#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static uint64_t fnv1a(const void *p, size_t n, uint64_t h) {
    const uint8_t *b = p;
    while (n--) { h ^= *b++; h *= 0x100000001b3ULL; }
    return h;
}

static int walk(const char *folder, FILE *mf, int write) {
    DIR *d = opendir(folder);
    if (!d) return -1;
    struct dirent *de;
    int changed = 0;
    while ((de = readdir(d))) {
        if (de->d_name[0] == '.') continue;
        char path[4096]; snprintf(path, sizeof path, "%s/%s", folder, de->d_name);
        struct stat st; if (stat(path, &st) != 0 || !S_ISREG(st.st_mode)) continue;
        FILE *f = fopen(path, "rb"); if (!f) continue;
        uint64_t h = 0xcbf29ce484222325ULL; uint8_t buf[65536]; size_t r;
        while ((r = fread(buf, 1, sizeof buf, f)) > 0) h = fnv1a(buf, r, h);
        fclose(f);
        if (write) {
            fprintf(mf, "%s %zu %lld %llu\n", de->d_name, (size_t)st.st_size,
                    (long long)st.st_mtime, (unsigned long long)h);
        } else {
            char line[8192]; long pos = ftell(mf);
            if (!fgets(line, sizeof line, mf)) { changed = 1; continue; }
            char name[4096]; size_t sz; long long mt; unsigned long long hh;
            if (sscanf(line, "%4095s %zu %lld %llu", name, &sz, &mt, &hh) != 4
                || strcmp(name, de->d_name) || sz != (size_t)st.st_size
                || mt != (long long)st.st_mtime || hh != (unsigned long long)h) {
                changed = 1; fseek(mf, pos, SEEK_SET);
            }
        }
    }
        closedir(d);
    /* при проверке: если в манифесте остались строки — значит, файлы удалены */
    if (!write) {
        char line[8192];
        while (fgets(line, sizeof line, mf)) {
            if (line[0] != '\n' && line[0] != '\0') { changed = 1; break; }
        }
    }
    return changed;
}

int msxdisk_is_up_to_date(const char *folder, const char *image_path) {
    struct stat si; if (stat(image_path, &si) != 0) return 0;
    char mpath[4096]; snprintf(mpath, sizeof mpath, "%s.manifest", image_path);
    FILE *mf = fopen(mpath, "r");
    if (!mf) return 0;
    int changed = walk(folder, mf, 0);
    /* also verify image mtime is not older than manifest */
    fclose(mf);
    if (changed) return 0;
    struct stat sm; if (stat(mpath, &sm) != 0 || si.st_mtime < sm.st_mtime) return 0;
    return 1;
}

int msxdisk_write_manifest(const char *folder, const char *image_path) {
    char mpath[4096]; snprintf(mpath, sizeof mpath, "%s.manifest", image_path);
    FILE *mf = fopen(mpath, "w");
    if (!mf) return -1;
    int rc = walk(folder, mf, 1);
    fclose(mf);
    return rc;
}