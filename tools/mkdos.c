#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>

#define CRT_WINDOW_SIZE  0x0100      // 256 байт под crt0_dos (0x0000..0x00FF)
#define MAX_FILE_SIZE    45056       // 44 КБ максимум для загрузчика ROM
#define MAX_RAM_END      0xC000      // fin de la ventana 2: la pila del LX-DOS va en DOS_TOP (ventana 3, memmap.inc)

static int find_map_symbol(const char *map_path, const char *sym_name, uint32_t *out_addr) {
    FILE *f = fopen(map_path, "r");
    if (!f) {
        fprintf(stderr, "mkdos: error: cannot open '%s'\n", map_path);
        return -1;
    }

    char line[1024];
    size_t sym_len = strlen(sym_name);
    int found = 0;

    while (fgets(line, sizeof(line), f)) {
        char *p = line;
        while (*p == ' ' || *p == '\t') p++;

        if (strncmp(p, sym_name, sym_len) == 0 && (p[sym_len] == ' ' || p[sym_len] == '\t' || p[sym_len] == '=')) {
            char *dollar = strchr(p + sym_len, '$');
            if (dollar) {
                *out_addr = (uint32_t)strtoul(dollar + 1, NULL, 16);
                found = 1;
                break;
            }
        }
    }

    fclose(f);
    if (!found) {
        fprintf(stderr, "mkdos: error: symbol '%s' not found in '%s'\n", sym_name, map_path);
        return -1;
    }
    return 0;
}

int main(int argc, char **argv) {
    if (argc != 3) {
        fprintf(stderr, "Usage: %s <build_prefix> <output.sys>\n", argv[0]);
        return 1;
    }

    const char *prefix   = argv[1];
    const char *out_path = argv[2];

    char crt_path[512], code_path[512], map_path[512];
    snprintf(crt_path,  sizeof(crt_path),  "%s_code_crt_start.bin", prefix);
    snprintf(code_path, sizeof(code_path), "%s_code_compiler.bin",  prefix);
    snprintf(map_path,  sizeof(map_path),  "%s.map",                prefix);

    uint32_t bss_start = 0, bss_end = 0;
    if (find_map_symbol(map_path, "__bss_compiler_head", &bss_start) < 0) return 1;
    if (find_map_symbol(map_path, "__BSS_END_tail",      &bss_end)   < 0) return 1;

    FILE *f_crt = fopen(crt_path, "rb");
    if (!f_crt) { fprintf(stderr, "mkdos: error: cannot open '%s'\n", crt_path); return 1; }
    fseek(f_crt, 0, SEEK_END);
    long crt_size = ftell(f_crt);
    fseek(f_crt, 0, SEEK_SET);

    FILE *f_code = fopen(code_path, "rb");
    if (!f_code) { fprintf(stderr, "mkdos: error: cannot open '%s'\n", code_path); fclose(f_crt); return 1; }
    fseek(f_code, 0, SEEK_END);
    long code_bin_size = ftell(f_code);
    fseek(f_code, 0, SEEK_SET);

    int has_error = 0;
    uint32_t payload_size = (bss_start > CRT_WINDOW_SIZE) ? (bss_start - CRT_WINDOW_SIZE) : 0;
    uint32_t total_file_size = CRT_WINDOW_SIZE + payload_size;
    uint32_t bss_size = (bss_end >= bss_start) ? (bss_end - bss_start) : 0;

    printf("===========================================================================\n");
    printf(" %-12s | %-13s | %8s | %8s | %s\n", "SEGMENT", "RANGE", "SIZE", "LIMIT", "STATUS");
    printf("--------------+---------------+----------+----------+----------------------\n");

    // 1. Проверка CRT_START (0x0000..0x00FF)
    if (crt_size > CRT_WINDOW_SIZE) {
        has_error = 1;
        printf(" %-12s | 0000..%04lX*   | %5ld B  | %5u B  | OVERFLOW (+%ld B)\n",
               "CRT_START", crt_size - 1, crt_size, CRT_WINDOW_SIZE, crt_size - CRT_WINDOW_SIZE);
    } else {
        printf(" %-12s | 0000..%04lX    | %5ld B  | %5u B  | OK (pad: %ld B)\n",
               "CRT_START", (crt_size > 0 ? crt_size - 1 : 0), crt_size, CRT_WINDOW_SIZE, CRT_WINDOW_SIZE - crt_size);
    }

    // 2. Проверка CODE + DATA (0x0100..bss_start) и лимита 44 КБ
    if (bss_start < CRT_WINDOW_SIZE || (long)payload_size > code_bin_size) {
        has_error = 1;
        printf(" %-12s | 0100..%04X*   | %5u B  | %5ld B  | INVALID MAP RANGE\n",
               "CODE+DATA", bss_start, payload_size, code_bin_size);
    } else if (total_file_size > MAX_FILE_SIZE) {
        has_error = 1;
        uint32_t over = total_file_size - MAX_FILE_SIZE;
        printf(" %-12s | 0100..%04X*   | %5u B  | %5u B  | FILE OVERFLOW (+%u B)\n",
               "CODE+DATA", bss_start - 1, payload_size, MAX_FILE_SIZE - CRT_WINDOW_SIZE, over);
    } else {
        uint32_t free_disk = MAX_FILE_SIZE - total_file_size;
        printf(" %-12s | 0100..%04X    | %5u B  | %5u B  | OK (disk free: %.2f KB)\n",
               "CODE+DATA", bss_start - 1, payload_size, MAX_FILE_SIZE - CRT_WINDOW_SIZE, free_disk / 1024.0);
    }

    // 3. Проверка BSS (до 0xC000; стек в DOS_TOP)
    if (bss_end > MAX_RAM_END) {
        has_error = 1;
        uint32_t over = bss_end - MAX_RAM_END;
        printf(" %-12s | %04X..%04X*   | %5u B  | <%04Xh  | RAM OVERFLOW (+%u B)\n",
               "BSS (RAM)", bss_start, bss_end, bss_size, MAX_RAM_END, over);
    } else {
        uint32_t free_ram = MAX_RAM_END - bss_end;
        printf(" %-12s | %04X..%04X    | %5u B  | <%04Xh  | OK (RAM free: %.2f KB)\n",
               "BSS (RAM)", bss_start, bss_end, bss_size, MAX_RAM_END, free_ram / 1024.0);
    }

    printf("===========================================================================\n");

    if (has_error) {
        fprintf(stderr, "[BUILD FAILED] LXDOS.SYS memory/size constraints violated!\n");
        fclose(f_crt);
        fclose(f_code);
        return 1;
    }

    uint8_t *out_buf = calloc(1, total_file_size);
    if (!out_buf) { fclose(f_crt); fclose(f_code); return 1; }

    if (crt_size > 0 && fread(out_buf, 1, (size_t)crt_size, f_crt) != (size_t)crt_size) {
        fprintf(stderr, "mkdos: error: failed reading '%s'\n", crt_path);
        free(out_buf); fclose(f_crt); fclose(f_code); return 1;
    }
    if (payload_size > 0 && fread(out_buf + CRT_WINDOW_SIZE, 1, payload_size, f_code) != payload_size) {
        fprintf(stderr, "mkdos: error: failed reading '%s'\n", code_path);
        free(out_buf); fclose(f_crt); fclose(f_code); return 1;
    }

    fclose(f_crt);
    fclose(f_code);

    FILE *f_out = fopen(out_path, "wb");
    if (!f_out) {
        fprintf(stderr, "mkdos: error: cannot create '%s'\n", out_path);
        free(out_buf);
        return 1;
    }
    fwrite(out_buf, 1, total_file_size, f_out);
    fclose(f_out);
    free(out_buf);

    printf(" Output SYS  : %s (%u bytes / %.2f KB)\n\n", out_path, total_file_size, total_file_size / 1024.0);
    return 0;
}
