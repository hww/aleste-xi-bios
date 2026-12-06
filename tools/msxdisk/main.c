#include "msxdisk.h"
#include "manifest.h"
#include <errno.h>
#include <fcntl.h>
#include <getopt.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int atomic_write(const char *path, const void *buf, size_t len) {
    char tmpl[4096];
    snprintf(tmpl, sizeof tmpl, "%s.tmp.XXXXXX", path);
    int fd = mkstemp(tmpl);
    if (fd < 0) return -1;
    /* mkstemp creates the file with mode 0600: give it the usual 0666 & ~umask */
    mode_t um = umask(0); umask(um);
    fchmod(fd, 0666 & ~um);
    const uint8_t *p = buf; size_t left = len;
    while (left) {
        ssize_t w = write(fd, p, left);
        if (w <= 0) { close(fd); unlink(tmpl); return -1; }
        p += w; left -= (size_t)w;
    }
    fsync(fd); close(fd);
    if (rename(tmpl, path) != 0) { unlink(tmpl); return -1; }
    return 0;
}

int main(int argc, char **argv) {
    const char *folder = NULL, *output = NULL, *system = NULL;
    int size = 720, two = 0, quiet = 0, verbose = 0, check = 0, force = 0;
    static struct option opts[] = {
        {"output",  required_argument, 0, 'o'},
        {"size",    required_argument, 0, 's'},
        {"system",  required_argument, 0, 'S'},
        {"2drives", no_argument,       0, '2'},
        {"quiet",   no_argument,       0, 'q'},
        {"verbose", no_argument,       0, 'v'},
        {"check",   no_argument,       0, 'c'},
        {"force",   no_argument,       0, 'f'},
        {"help",    no_argument,       0, 'h'},
        {0,0,0,0}
    };
    int c;
    while ((c = getopt_long(argc, argv, "o:s:S:2qvcfh", opts, NULL)) != -1) {
        switch (c) {
        case 'o': output = optarg; break;
        case 's': size = atoi(optarg); break;
        case 'S': system = optarg; break;
        case '2': two = 1; break;
        case 'q': quiet = 1; break;
        case 'v': verbose = 1; break;
        case 'c': check = 1; break;
        case 'f': force = 1; break;
        case 'h': printf("usage: %s FOLDER -o OUT.DSK [--size 720|360] [--system DISK] [--2drives]\n"
                         "       [--quiet] [--verbose] [--check] [--force]\n", argv[0]); return 0;
        default: return 2;
        }
    }
    if (optind < argc) folder = argv[optind++];
    if (!folder || !output) {
        fprintf(stderr, "need FOLDER and -o OUTPUT\n"); return 2;
    }

    if (check) {
        if (msxdisk_is_up_to_date(folder, output)) return 0;  /* up-to-date */
        return 1;                                            /* needs rebuild */
    }

    if (!force && msxdisk_is_up_to_date(folder, output)) {
        if (!quiet) fprintf(stderr, "%s: up-to-date\n", output);
        return 0;
    }

    struct msxdisk_spec spec = { .folder=folder, .system=system,
                                 .size_kb=size, .two_drives=two };
    uint8_t *img = NULL; size_t len = 0;
    char err[512] = {0};
    if (msxdisk_build(&spec, &img, &len, err, sizeof err) != 0) {
        fprintf(stderr, "error: %s\n", err);
        return 1;
    }
    if (atomic_write(output, img, len) != 0) {
        fprintf(stderr, "error writing %s: %s\n", output, strerror(errno));
        msxdisk_free(img);
        return 1;
    }
    msxdisk_write_manifest(folder, output);
    if (verbose) fprintf(stderr, "%s: %zu bytes written\n", output, len);
    else if (!quiet) fprintf(stderr, "%s: %zu KB\n", output, len / 1024);
    msxdisk_free(img);
    return 0;
}