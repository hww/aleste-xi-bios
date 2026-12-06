#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>

typedef struct {
    uint16_t off;
    uint8_t val;
} Patch;

static int cmp_patch(const void* a, const void* b) {
    const Patch* pa = (const Patch*)a;
    const Patch* pb = (const Patch*)b;
    return (int)pa->off - (int)pb->off;
}

int main(void) {
    uint8_t src[256] = {0};
    Patch patch[256];
    int n_patch = 0;

    for (int sy = 0; sy < 16; sy++) {
        for (int sx = 0; sx < 16; sx++) {
            uint8_t v = ((sx + sy) % 3 == 0) ? 0 : (uint8_t)(0x80 | ((sy * 16 + sx) & 0x7F));
            src[sy * 16 + sx] = v;
            if (v == 0) continue;

            uint32_t b = 0x8564 + (uint32_t)sy * 320 + (uint32_t)sx;
            uint16_t off = (uint16_t)(b - 0x8000);
            if (v != (b & 0xFF)) {
                patch[n_patch].off = off;
                patch[n_patch].val = v;
                n_patch++;
            }
        }
    }

    qsort(patch, n_patch, sizeof(Patch), cmp_patch);

    FILE* f = fopen("sprite_data.inc", "w");
    if (!f) { perror("sprite_data.inc"); return 1; }

    fprintf(f, "; generado con mkspr\n; el sprite, tal como queda en 800400h-8004FFh\nspr_src:\n");
    for (int i = 0; i < 256; i += 16) {
        fprintf(f, "        db ");
        for (int j = 0; j < 16; j++) {
            fprintf(f, "0%02Xh%s", src[i + j], (j < 15) ? ", " : "");
        }
        fprintf(f, "\n");
    }

    fprintf(f, "; los bytes que cambia la GPU en el banco 2 (desplazamiento, valor), en orden\nspr_patch:\n");
    for (int i = 0; i < n_patch; i++) {
        fprintf(f, "        dw 0%04Xh\n        db 0%02Xh\n", patch[i].off, patch[i].val);
    }
    fprintf(f, "spr_patch_end:\n");
    fclose(f);

    printf("%d bytes cambiados; ultimo 0x%x\n", n_patch, n_patch ? patch[n_patch - 1].off : 0);
    return 0;
}
