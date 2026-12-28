/* inc2h.c - Convert assembly .inc constants (equ / defc) to C #define header */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

static int is_ident_char(char c) {
    return isalnum((unsigned char)c) || c == '_';
}

static void convert_expr(const char *src, char *dst, size_t dst_sz) {
    size_t di = 0;
    const char *p = src;
    while (*p && di + 8 < dst_sz) {
        if (isspace((unsigned char)*p)) {
            dst[di++] = *p++;
            continue;
        }
        /* $HEX -> 0xHEX */
        if (*p == '$' && isxdigit((unsigned char)p[1])) {
            dst[di++] = '0';
            dst[di++] = 'x';
            p++;
            while (isxdigit((unsigned char)*p) && di + 2 < dst_sz) {
                dst[di++] = *p++;
            }
            continue;
        }
        /* 0xHEX */
        if (p[0] == '0' && (p[1] == 'x' || p[1] == 'X')) {
            dst[di++] = *p++;
            dst[di++] = *p++;
            while (isxdigit((unsigned char)*p) && di + 2 < dst_sz) {
                dst[di++] = *p++;
            }
            continue;
        }
        /* Number ending in 'h'/'H' or 'b'/'B' */
        if (isdigit((unsigned char)*p)) {
            const char *q = p;
            while (isxdigit((unsigned char)*q)) q++;
            if ((*q == 'h' || *q == 'H') && !is_ident_char(q[1])) {
                dst[di++] = '0';
                dst[di++] = 'x';
                while (p < q && di + 2 < dst_sz) dst[di++] = *p++;
                p++; /* skip 'h' */
                continue;
            }
            if ((*q == 'b' || *q == 'B') && !is_ident_char(q[1])) {
                int all_bin = 1;
                for (const char *t = p; t < q; t++) {
                    if (*t != '0' && *t != '1') { all_bin = 0; break; }
                }
                if (all_bin) {
                    dst[di++] = '0';
                    dst[di++] = 'b';
                    while (p < q && di + 2 < dst_sz) dst[di++] = *p++;
                    p++; /* skip 'b' */
                    continue;
                }
            }
            while (p < q && di + 2 < dst_sz) dst[di++] = *p++;
            continue;
        }
        /* Identifier or operator */
        if (is_ident_char(*p)) {
            while (is_ident_char(*p) && di + 2 < dst_sz) dst[di++] = *p++;
            continue;
        }
        dst[di++] = *p++;
    }
    while (di > 0 && isspace((unsigned char)dst[di - 1])) di--;
    dst[di] = '\0';
}

int main(int argc, char **argv) {
    if (argc != 4 || strcmp(argv[1], "-o") != 0) {
        fprintf(stderr, "Usage: %s -o <out.h> <in.inc>\n", argv[0]);
        return 1;
    }
    const char *out_path = argv[2];
    const char *in_path = argv[3];

    FILE *fin = fopen(in_path, "r");
    if (!fin) { perror(in_path); return 1; }
    FILE *fout = fopen(out_path, "w");
    if (!fout) { perror(out_path); fclose(fin); return 1; }

    char guard[256];
    const char *base = strrchr(out_path, '/');
    base = base ? base + 1 : out_path;
    size_t gi = 0;
    guard[gi++] = '_'; guard[gi++] = '_';
    for (const char *p = base; *p && gi + 4 < sizeof(guard); p++) {
        guard[gi++] = isalnum((unsigned char)*p) ? (char)toupper((unsigned char)*p) : '_';
    }
    guard[gi++] = '_'; guard[gi++] = '_'; guard[gi] = '\0';

    fprintf(fout, "/* Auto-generated from %s by inc2h - DO NOT EDIT */\n", in_path);
    fprintf(fout, "#ifndef %s\n#define %s\n\n", guard, guard);

    char line[1024];
    while (fgets(line, sizeof(line), fin)) {
        char *comment = strchr(line, ';');
        char cmt_buf[512] = {0};
        if (comment) {
            char *cp = comment + 1;
            while (*cp == ' ' || *cp == '\t' || *cp == ';') cp++;
            size_t cl = strlen(cp);
            while (cl > 0 && (cp[cl - 1] == '\r' || cp[cl - 1] == '\n' || isspace((unsigned char)cp[cl - 1]))) cl--;
            if (cl > 0 && cl < sizeof(cmt_buf) - 1) {
                memcpy(cmt_buf, cp, cl);
                cmt_buf[cl] = '\0';
                /* sanitize */
                for (size_t k = 0; k + 1 < cl; k++) {
                    if (cmt_buf[k] == '*' && cmt_buf[k + 1] == '/') cmt_buf[k + 1] = '|';
                }
            }
            *comment = '\0';
        }

        char *p = line;
        while (isspace((unsigned char)*p)) p++;
        if (!*p) continue;

        char name[128] = {0};
        const char *expr_start = NULL;

        if (strncmp(p, "defc", 4) == 0 && isspace((unsigned char)p[4])) {
            p += 4;
            while (isspace((unsigned char)*p)) p++;
            size_t ni = 0;
            while (is_ident_char(*p) && ni + 1 < sizeof(name)) name[ni++] = *p++;
            name[ni] = '\0';
            while (isspace((unsigned char)*p)) p++;
            if (*p == '=') {
                p++;
                while (isspace((unsigned char)*p)) p++;
                expr_start = p;
            }
        } else {
            size_t ni = 0;
            while (is_ident_char(*p) && ni + 1 < sizeof(name)) name[ni++] = *p++;
            name[ni] = '\0';
            if (ni > 0 && isspace((unsigned char)*p)) {
                while (isspace((unsigned char)*p)) p++;
                if ((strncmp(p, "equ", 3) == 0 || strncmp(p, "EQU", 3) == 0) && isspace((unsigned char)p[3])) {
                    p += 3;
                    while (isspace((unsigned char)*p)) p++;
                    expr_start = p;
                }
            }
        }

        if (name[0] && expr_start && *expr_start) {
            char expr[512];
            convert_expr(expr_start, expr, sizeof(expr));
            if (expr[0]) {
                fprintf(fout, "#ifndef %s\n", name);
                if (cmt_buf[0]) {
                    fprintf(fout, "#define %-28s (%s) /* %s */\n", name, expr, cmt_buf);
                } else {
                    fprintf(fout, "#define %-28s (%s)\n", name, expr);
                }
                fprintf(fout, "#endif\n");
            }
        }
    }

    fprintf(fout, "\n#endif /* %s */\n", guard);
    fclose(fin);
    fclose(fout);
    return 0;
}
