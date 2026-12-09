/* p3mtest.c -- Aleste LX Console Unit Test for GPU Math Shaders
 * Tests SH_MATH_SCALAR, SH_MATH_VEC3, and SH_MATH_STREAM without graphics mode.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <cpm.h>
#include "p3d_hw.h"
#include "p3d_shaders.h"
#include "pk_p3de.h"
#include "p3d_math.h"

#define ARGS_ROM_ADDR 0x0FE0

/* Выровненные пулы в памяти Z80 (не пересекают границу 16 KB окна) */
static uint8_t pkt_pool[64];
static uint8_t io_pool[512];
static uint8_t work_pool[512];

static uint8_t *io_buf;
static uint8_t *work_buf;

static uint16_t pass_cnt = 0;
static uint16_t fail_cnt = 0;

typedef struct {
    uint16_t load_words;
    uint16_t load_addr;
    uint16_t entry_addr;
    uint8_t  payload[16];
} GenericGpuPacket;

static GenericGpuPacket *call_pkt;
static uint32_t call_pkt_phys;

/* Вызов шейдера с передачей 16 байт аргументов напрямую в 0x0FE0 */
static uint8_t gpu_run_direct(uint16_t shader_id, const void *args16) {
    call_pkt->load_words = 8; /* 16 байт = 8 слов */
    call_pkt->load_addr  = ARGS_ROM_ADDR;
    call_pkt->entry_addr = shader_id;
    memcpy(call_pkt->payload, args16, 16);
    p3d_gpu_start(call_pkt_phys);
    return p3d_gpu_wait();
}

static void check_i16(const char *name, int16_t got, int16_t exp) {
    if (got == exp) {
        pass_cnt++;
        printf("  [PASS] %-24s = %d\n", name, got);
    } else {
        fail_cnt++;
        printf("  [FAIL] %-24s = %d (exp %d)\n", name, got, exp);
    }
}

static void check_i32(const char *name, int32_t got, int32_t exp) {
    if (got == exp) {
        pass_cnt++;
        printf("  [PASS] %-24s = %ld\n", name, (long)got);
    } else {
        fail_cnt++;
        printf("  [FAIL] %-24s = %ld (exp %ld)\n", name, (long)got, (long)exp);
    }
}

/* =========================================================================
 * 1. Тест SH_MATH_SCALAR
 * ========================================================================= */
static void test_scalar(void) {
    ScalarMathArgs args;
    int16_t *res = (int16_t *)work_buf;
    uint32_t phys = p3d_phys(res);
    uint16_t bank = (uint16_t)(phys >> 16);
    uint16_t off  = (uint16_t)(phys & 0xFFFF);

    printf("[1] Testing SH_MATH_SCALAR...\n");
    memset(&args, 0, sizeof(args));
    args.dst_bank   = bank;
    args.dst_offset = off;

    /* ADD: -120 + 350 = 230 */
    args.op = OP_SCALAR_ADD; args.arg0 = -120; args.arg1 = 350;
    gpu_run_direct(SH_MATH_SCALAR, &args);
    check_i16("ADD(-120, 350)", res[0], 230);

    /* SUB: 100 - 250 = -150 */
    args.op = OP_SCALAR_SUB; args.arg0 = 100; args.arg1 = 250;
    gpu_run_direct(SH_MATH_SCALAR, &args);
    check_i16("SUB(100, 250)", res[0], -150);

    /* SMUL32: -1000 * 500 = -500000 */
    args.op = OP_SCALAR_SMUL32; args.arg0 = -1000; args.arg1 = 500;
    gpu_run_direct(SH_MATH_SCALAR, &args);
    check_i32("SMUL32(-1000, 500)", *(int32_t *)res, -500000L);

    /* UMUL32: 40000 * 3000 = 120000000 */
    args.op = OP_SCALAR_UMUL32; args.arg0 = (int16_t)40000U; args.arg1 = 3000;
    gpu_run_direct(SH_MATH_SCALAR, &args);
    check_i32("UMUL32(40000, 3000)", *(int32_t *)res, 120000000L);

    /* SDIV16: -107 / 10 = -10, rem = -7 */
    args.op = OP_SCALAR_SDIV16; args.arg0 = -107; args.arg1 = 10;
    gpu_run_direct(SH_MATH_SCALAR, &args);
    check_i16("SDIV16(-107, 10) quot", res[0], -10);
    check_i16("SDIV16(-107, 10) rem",  res[1], -7);

    /* FDIV16: (1 << 16) / 4 = 16384 (0.25) */
    args.op = OP_SCALAR_FDIV16; args.arg0 = 1; args.arg1 = 4;
    gpu_run_direct(SH_MATH_SCALAR, &args);
    check_i16("FDIV16(1, 4)", res[0], 16384);

    /* FIX8_MUL: 1.5 (384) * -2.0 (-512) = -3.0 (-768) */
    args.op = OP_SCALAR_FIX8_MUL; args.arg0 = 384; args.arg1 = -512;
    gpu_run_direct(SH_MATH_SCALAR, &args);
    check_i16("FIX8_MUL(1.5, -2.0)", res[0], -768);

    /* SMAC32: (-300 * 400) + 20000 = -100000 */
    args.op = OP_SCALAR_SMAC32; args.arg0 = -300; args.arg1 = 400; args.arg2 = 20000;
    gpu_run_direct(SH_MATH_SCALAR, &args);
    check_i32("SMAC32(-300, 400, 20000)", *(int32_t *)res, -100000L);


    /* ABS16 & CLAMP16 */
    args.op = OP_SCALAR_ABS16; args.arg0 = -4321;
    gpu_run_direct(SH_MATH_SCALAR, &args);
    check_i16("ABS16(-4321)", res[0], 4321);

    args.op = OP_SCALAR_CLAMP16; args.arg0 = 500; args.arg1 = -100; args.arg2 = 250;
    gpu_run_direct(SH_MATH_SCALAR, &args);
    check_i16("CLAMP16(500, -100, 250)", res[0], 250);

    /* SINCOS (Q8.8: 256 = 1.0): angle 0 -> (0, 256), angle 64 (90 deg) -> (256, 0), angle 192 (270 deg) -> (-256, 0) */
    args.op = OP_SCALAR_SINCOS; args.arg0 = 0;
    gpu_run_direct(SH_MATH_SCALAR, &args);
    check_i16("SIN(0)", res[0], 0);
    check_i16("COS(0)", res[1], 256);

    args.op = OP_SCALAR_SINCOS; args.arg0 = 64;
    gpu_run_direct(SH_MATH_SCALAR, &args);
    check_i16("SIN(64 / 90deg)", res[0], 256);
    check_i16("COS(64 / 90deg)", res[1], 0);

    args.op = OP_SCALAR_SINCOS; args.arg0 = 192;
    gpu_run_direct(SH_MATH_SCALAR, &args);
    check_i16("SIN(192 / 270deg)", res[0], -256);
    check_i16("COS(192 / 270deg)", res[1], 0);
}

/* =========================================================================
 * 2. Тест SH_MATH_VEC3
 * ========================================================================= */
static void test_vec3(void) {
    Vec3MathArgs args;
    Vec3Pair *in_v  = (Vec3Pair *)work_buf;
    Vec3Out  *out_v = (Vec3Out *)(work_buf + 64);
    uint32_t phys_in  = p3d_phys(in_v);
    uint32_t phys_out = p3d_phys(out_v);

    printf("[2] Testing SH_MATH_VEC3...\n");
    memset(&args, 0, sizeof(args));
    args.count      = 1;
    args.src_bank   = (uint16_t)(phys_in >> 16);
    args.src_offset = (uint16_t)(phys_in & 0xFFFF);
    args.dst_bank   = (uint16_t)(phys_out >> 16);
    args.dst_offset = (uint16_t)(phys_out & 0xFFFF);

    /* VEC3_ADD */
    in_v->ax = 10; in_v->ay = -20; in_v->az = 30; in_v->aw = 1;
    in_v->bx = 5;  in_v->by = 40;  in_v->bz = -10; in_v->bw = 2;
    args.op = OP_VEC3_ADD;
    gpu_run_direct(SH_MATH_VEC3, &args);
    check_i16("VEC3_ADD.x", out_v->rx, 15);
    check_i16("VEC3_ADD.y", out_v->ry, 20);
    check_i16("VEC3_ADD.z", out_v->rz, 20);

    /* VEC3_DOT: 10*5 + (-20)*40 + 30*(-10) = 50 - 800 - 300 = -1050 */
    args.op = OP_VEC3_DOT;
    gpu_run_direct(SH_MATH_VEC3, &args);
    check_i32("VEC3_DOT", *(int32_t *)out_v, -1050L);

    /* VEC3_CROSS (Q8.8): (256, 0, 0) x (0, 256, 0) = (0, 0, 256) */
    in_v->ax = 256; in_v->ay = 0;   in_v->az = 0;
    in_v->bx = 0;   in_v->by = 256; in_v->bz = 0;
    args.op = OP_VEC3_CROSS;
    gpu_run_direct(SH_MATH_VEC3, &args);
    check_i16("VEC3_CROSS.x", out_v->rx, 0);
    check_i16("VEC3_CROSS.y", out_v->ry, 0);
    check_i16("VEC3_CROSS.z", out_v->rz, 256);

    /* VEC3_LEN2: 3^2 + 4^2 + 12^2 = 9 + 16 + 144 = 169 */
    in_v->ax = 3; in_v->ay = -4; in_v->az = 12;
    args.op = OP_VEC3_LEN2;
    gpu_run_direct(SH_MATH_VEC3, &args);
    check_i32("VEC3_LEN2", *(int32_t *)out_v, 169L);

    /* VEC3_ROT3: rotate (100, 0, 0) around Z by +64 (90 deg) -> (0, 100, 0) */
    in_v->ax = 100; in_v->ay = 0; in_v->az = 0;
    in_v->bx = 0;   in_v->by = 0; in_v->bz = 64;
    args.op = OP_VEC3_ROT3;
    gpu_run_direct(SH_MATH_VEC3, &args);
    check_i16("VEC3_ROT3(Z+90).x", out_v->rx, 0);
    check_i16("VEC3_ROT3(Z+90).y", out_v->ry, 100);
    check_i16("VEC3_ROT3(Z+90).z", out_v->rz, 0);
}

/* =========================================================================
 * 3. Тест SH_MATH_STREAM (непрерывные массивы и AoS со stride)
 * ========================================================================= */
typedef struct {
    int16_t x;
    int16_t y;
    int16_t vx;
    int16_t vy;
} TestEntity;

static void test_stream(void) {
    StreamMathArgs sargs;
    MathJob *job = (MathJob *)work_buf;
    int16_t *arr_a   = (int16_t *)(work_buf + 64);
    int16_t *arr_b   = (int16_t *)(work_buf + 96);
    int16_t *arr_dst = (int16_t *)(work_buf + 128);
    TestEntity *ents = (TestEntity *)(work_buf + 160);
    uint32_t phys_job = p3d_phys(job);
    uint32_t phys_a   = p3d_phys(arr_a);
    uint32_t phys_b   = p3d_phys(arr_b);
    uint32_t phys_dst = p3d_phys(arr_dst);
    uint32_t phys_ent = p3d_phys(ents);
    uint8_t i;

    printf("[3] Testing SH_MATH_STREAM...\n");
    memset(&sargs, 0, sizeof(sargs));
    sargs.job_bank   = (uint16_t)(phys_job >> 16);
    sargs.job_offset = (uint16_t)(phys_job & 0xFFFF);

    /* 3a. Непрерывное сложение 4 элементов: arr_dst[i] = arr_a[i] + arr_b[i] */
    for (i = 0; i < 4; i++) {
        arr_a[i] = (i + 1) * 10;   /* 10, 20, 30, 40 */
        arr_b[i] = (i + 1) * 100;  /* 100, 200, 300, 400 */
    }
    memset(job, 0, sizeof(MathJob));
    job->op = OP_STREAM_ADD;
    job->count = 4;
    job->a_bank = (uint16_t)(phys_a >> 16);   job->a_offset = (uint16_t)(phys_a & 0xFFFF);   job->a_stride = 2;
    job->b_bank = (uint16_t)(phys_b >> 16);   job->b_offset = (uint16_t)(phys_b & 0xFFFF);   job->b_stride = 2;
    job->dst_bank = (uint16_t)(phys_dst >> 16); job->dst_offset = (uint16_t)(phys_dst & 0xFFFF); job->dst_stride = 2;
    gpu_run_direct(SH_MATH_STREAM, &sargs);
    check_i16("STREAM_ADD[0]", arr_dst[0], 110);
    check_i16("STREAM_ADD[3]", arr_dst[3], 440);

    /* 3b. Редукция VEC_DOT: 10*100 + 20*200 + 30*300 + 40*400 = 30000 */
    job->op = OP_STREAM_DOT;
    gpu_run_direct(SH_MATH_STREAM, &sargs);
    check_i32("STREAM_DOT", *(int32_t *)arr_dst, 30000L);

    /* 3c. AoS со stride = sizeof(TestEntity) (8 байт):
     * Обновляем только поле .x прямо на месте (in-place): ents[i].x = (ents[i].vx * dt) >> 8 + ents[i].x
     * Пусть dt = 128 (0.5 в Q8.8).
     */
    for (i = 0; i < 4; i++) {
        ents[i].x  = 100 + i * 10;  /* 100, 110, 120, 130 */
        ents[i].y  = 999;           /* не должно измениться! */
        ents[i].vx = 20 * (i + 1);  /* 20, 40, 60, 80 -> * 0.5 = 10, 20, 30, 40 */
        ents[i].vy = -50;
    }
    arr_b[0] = 128; /* константа dt = 0.5 (Q8.8) с шагом b_stride = 0! */

    memset(job, 0, sizeof(MathJob));

    job->op = OP_STREAM_MAC;
    job->count = 4;
    /* A = &ents[0].vx (смещение +4 байта), шаг 8 байт */
    job->a_bank = (uint16_t)(phys_ent >> 16);
    job->a_offset = (uint16_t)((phys_ent + 4) & 0xFFFF);
    job->a_stride = sizeof(TestEntity);
    /* B = &arr_b[0] (dt = 128), шаг 0 байт (читаем одну и ту же константу!) */
    job->b_bank = (uint16_t)(phys_b >> 16);
    job->b_offset = (uint16_t)(phys_b & 0xFFFF);
    job->b_stride = 0;
    /* C = &ents[0].x (смещение +0 байт), шаг 8 байт */
    job->c_bank = (uint16_t)(phys_ent >> 16);
    job->c_offset = (uint16_t)(phys_ent & 0xFFFF);
    job->c_stride = sizeof(TestEntity);
    /* DST = &ents[0].x (in-place!), шаг 8 байт */
    job->dst_bank = (uint16_t)(phys_ent >> 16);
    job->dst_offset = (uint16_t)(phys_ent & 0xFFFF);
    job->dst_stride = sizeof(TestEntity);
    gpu_run_direct(SH_MATH_STREAM, &sargs);
    check_i16("STREAM_MAC AoS ents[0].x", ents[0].x, 110);
    check_i16("STREAM_MAC AoS ents[1].x", ents[1].x, 130);
    check_i16("STREAM_MAC AoS ents[2].x", ents[2].x, 150);
    check_i16("STREAM_MAC AoS ents[3].x", ents[3].x, 170);
    check_i16("STREAM_MAC AoS ents[0].y intact", ents[0].y, 999);
}
int main(void)
{
    uint16_t total_words, rom_addr, entry, sent;
    const uint16_t *code;
    uint8_t st;
    p3d_port_out(PORT_MMIO_PAGE, 0);
    io_buf = (uint8_t *)(((uint16_t)io_pool + 1) & ~1);
    if (((uint16_t)io_buf & 0x3FFF) + 512 > 0x4000)
        io_buf += 256;
    work_buf = (uint8_t *)(((uint16_t)work_pool + 1) & ~1);
    if (((uint16_t)work_buf & 0x3FFF) + 512 > 0x4000)
        work_buf += 256;
    call_pkt = (GenericGpuPacket *)(((uint16_t)pkt_pool + 1) & ~1);
    call_pkt_phys = p3d_phys(call_pkt);
    printf("Loading GPU firmware...\n");
    total_words = pk_p3de[0];
    rom_addr = pk_p3de[1];
    entry = pk_p3de[2];
    code = &pk_p3de[3];
    sent = 0;
    while (sent < total_words)
    {
        uint16_t chunk = total_words - sent;
        uint16_t *pkt = (uint16_t *)io_buf;
        if (chunk > 240)
            chunk = 240;
        pkt[0] = chunk;
        pkt[1] = rom_addr + (sent >> 1);
        pkt[2] = (sent + chunk >= total_words) ? entry : 0xFFFF;
        memcpy(&pkt[3], code + sent, chunk * 2);
        p3d_gpu_start(p3d_phys(io_buf));
        st = p3d_gpu_wait();
        if (st & 0x7F)
        {
            printf("GPU firmware load error: 0x%02X\n", st);
            return 1;
        }
        sent += chunk;
    }
    test_scalar();

    printf("Press any key for VEC3 tests...\n");
    bdos(1, 0);

    test_vec3();
    printf("Press any key for STREAM tests...\n");
    bdos(1, 0);

    test_stream();
    printf("\n=== SUMMARY: %u PASSED, %u FAILED ===\n", pass_cnt, fail_cnt);
    return (fail_cnt == 0) ? 0 : 1;
}
