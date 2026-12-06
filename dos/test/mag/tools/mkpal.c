#include <stdio.h>
#include <stdint.h>
#include <math.h>

static uint16_t rgb12(double r, double g, double b) {
    int ir = (int)lround(r); if (ir > 15) ir = 15; if (ir < 0) ir = 0;
    int ig = (int)lround(g); if (ig > 15) ig = 15; if (ig < 0) ig = 0;
    int ib = (int)lround(b); if (ib > 15) ib = 15; if (ib < 0) ib = 0;
    return (uint16_t)((ir << 8) | (ig << 4) | ib);
}

static void hsv_to_rgb(double h, double s, double v, double* r, double* g, double* b) {
    int i = (int)(h * 6.0);
    double f = h * 6.0 - i;
    double p = v * (1.0 - s);
    double q = v * (1.0 - f * s);
    double t = v * (1.0 - (1.0 - f) * s);
    switch (i % 6) {
        case 0: *r = v; *g = t; *b = p; break;
        case 1: *r = q; *g = v; *b = p; break;
        case 2: *r = p; *g = v; *b = t; break;
        case 3: *r = p; *g = q; *b = v; break;
        case 4: *r = t; *g = p; *b = v; break;
        default: *r = v; *g = p; *b = q; break;
    }
}

static void write_dw(FILE* f, const char* name, const uint16_t* v, int len) {
    fprintf(f, "%s:\n", name);
    for (int i = 0; i < len; i += 8) {
        fprintf(f, "        dw ");
        for (int j = 0; j < 8 && (i + j) < len; j++) {
            fprintf(f, "0%03Xh%s", v[i + j], (j < 7 && (i + j + 1) < len) ? ", " : "");
        }
        fprintf(f, "\n");
    }
}

int main(void) {
    uint16_t pal[256] = {0};
    uint16_t grad[32] = {0};

    const int fixed[10][3] = {
        {0,0,0}, {15,15,15}, {0,0,0}, {15,8,0}, {15,4,3},
        {15,9,10}, {15,12,0}, {12,5,15}, {11,11,12}, {6,13,15}
    };
    for (int i = 0; i < 10; i++) pal[i] = rgb12(fixed[i][0], fixed[i][1], fixed[i][2]);

    const int title_c[4][3] = {{5,5,8}, {8,8,11}, {11,12,15}, {15,15,15}};
    for (int i = 0; i < 4; i++) pal[32 + i] = rgb12(title_c[i][0], title_c[i][1], title_c[i][2]);

    for (int i = 0; i < 64; i++) {
        double t = (double)i / 63.0;
        double r = (t < 0.6) ? (15.0 * t / 0.6) : 15.0;
        double g = (t < 0.6) ? 15.0 : (15.0 * (1.0 - (t - 0.6) / 0.4));
        pal[64 + i] = rgb12(r, g, 1.0);
    }

    for (int i = 0; i < 32; i++) {
        double r, g, b;
        hsv_to_rgb((double)i / 32.0, 0.75, 1.0, &r, &g, &b);
        grad[i] = rgb12(15.0 * r, 15.0 * g, 15.0 * b);
    }
    for (int i = 0; i < 16; i++) pal[16 + i] = grad[i];

    FILE* f = fopen("pal.inc", "w");
    if (!f) { perror("pal.inc"); return 1; }
    fprintf(f, "; generado con mkpal\n");
    write_dw(f, "pal", pal, 256);
    write_dw(f, "grad", grad, 32);
    fclose(f);
    return 0;
}
