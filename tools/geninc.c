#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#define MAX_SYMBOLS 2048
#define MAX_NAME_LEN 128

static char seen[MAX_SYMBOLS][MAX_NAME_LEN];
static size_t seen_count = 0;

static int is_seen(const char *sym) {
    for (size_t i = 0; i < seen_count; i++) {
        if (strcmp(seen[i], sym) == 0) return 1;
    }
    if (seen_count < MAX_SYMBOLS) {
        strncpy(seen[seen_count], sym, MAX_NAME_LEN - 1);
        seen[seen_count][MAX_NAME_LEN - 1] = '\0';
        seen_count++;
    }
    return 0;
}

static int ci_starts_with_word(const char *p, const char *word) {
    size_t len = strlen(word);
    for (size_t i = 0; i < len; i++) {
        if (tolower((unsigned char)p[i]) != tolower((unsigned char)word[i])) return 0;
    }
    return p[len] == '\0' || isspace((unsigned char)p[len]);
}

static int process_asm(const char *path, FILE *out) {
    FILE *f = fopen(path, "r");
    if (!f) {
        fprintf(stderr, "geninc: error: cannot open '%s'\n", path);
        return -1;
    }

    int count = 0;
    int header_written = 0;
    char line[1024];

    while (fgets(line, sizeof(line), f)) {
        char *comment = strchr(line, ';');
        if (comment) *comment = '\0';

        char *p = line;
        while (*p && isspace((unsigned char)*p)) p++;

        if (!ci_starts_with_word(p, "PUBLIC")) continue;
        p += 6;

        char *tok = strtok(p, " \t\r\n,");
        while (tok) {
            if (!is_seen(tok)) {
                if (!header_written) {
                    fprintf(out, "\n; --- From %s ---\n", path);
                    header_written = 1;
                }
                fprintf(out, "extern %s\n", tok);
                count++;
            }
            tok = strtok(NULL, " \t\r\n,");
        }
    }

    fclose(f);
    return count;
}

int main(int argc, char **argv) {
    if (argc < 4 || strcmp(argv[1], "-o") != 0) {
        fprintf(stderr, "Usage: %s -o <out.inc> <in1.asm> [in2.asm ...]\n", argv[0]);
        return 1;
    }

    const char *out_path = argv[2];
    FILE *out = fopen(out_path, "w");
    if (!out) {
        fprintf(stderr, "geninc: error: cannot create '%s'\n", out_path);
        return 1;
    }

    fprintf(out, "; AUTO-GENERATED FILE - DO NOT EDIT MANUALLY!\n");

    int total_syms = 0;
    for (int i = 3; i < argc; i++) {
        int n = process_asm(argv[i], out);
        if (n < 0) {
            fclose(out);
            return 1;
        }
        total_syms += n;
    }

    fclose(out);
    printf("[GENINC] %-28s <- %d file(s), %d extern symbols\n", out_path, argc - 3, total_syms);
    return 0;
}
