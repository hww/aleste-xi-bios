/* p3math.c -- Aleste LX Comprehensive Console Unit Test for GPU Math Shaders
 * Uses system BIOS GPU & DMA ABI (p3d_sys.h).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <cpm.h>
#include "p3d_sys.h"

static uint8_t work_pool[1024];
static uint8_t *work_buf;

static uint16_t pass_cnt = 0;
static uint16_t fail_cnt = 0;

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

static void test_scalar(void) {
    ScalarMathArgs args;
    int16_t *res = (int16_t *)work_buf;
    uint32_t phys = dma_phys(res);

    printf("\n[1] SH_MATH_SCALAR (opcodes 0..11):\n");
    memset(&args, 0, sizeof(args));
    args.dst_bank   = (uint16_t)(phys >> 16);
    args.dst_offset = (uint16_t)(phys & 0xFFFF);

    args.op = OP_SCALAR_ADD; args.arg0 = -120; args.arg1 = 350;
    p3d_sys_call_direct(SH_MATH_SCALAR, &args);
    check_i16("0: ADD(-120, 350)", res[0], 230);

    args.op = OP_SCALAR_SUB; args.arg0 = 100; args.arg1 = 250;
    p3d_sys_call_direct(SH_MATH_SCALAR, &args);
    check_i16("1: SUB(100, 250)", res[0], -150);

    args.op = OP_SCALAR_SMUL32; args.arg0 = -1000; args.arg1 = 500;
    p3d_sys_call_direct(SH_MATH_SCALAR, &args);
    check_i32("2: SMUL32(-1000, 500)", *(int32_t *)res, -500000L);

    args.op = OP_SCALAR_UMUL32; args.arg0 = (int16_t)40000U; args.arg1 = 3000;
    p3d_sys_call_direct(SH_MATH_SCALAR, &args);
    check_i32("3: UMUL32(40000, 3000)", *(int32_t *)res, 120000000L);

    args.op = OP_SCALAR_SDIV16; args.arg0 = -107; args.arg1 = 10;
    p3d_sys_call_direct(SH_MATH_SCALAR, &args);
    check_i16("4: SDIV16(-107, 10) q", res[0], -10);
    check_i16("4: SDIV16(-107, 10) r", res[1], -7);

    args.op = OP_SCALAR_UDIV16; args.arg0 = (int16_t)50003U; args.arg1 = 100;
    p3d_sys_call_direct(SH_MATH_SCALAR, &args);
    check_i16("5: UDIV16(50003, 100) q", res[0], 500);
    check_i16("5: UDIV16(50003, 100) r", res[1], 3);

    args.op = OP_SCALAR_FDIV16; args.arg0 = 1; args.arg1 = 4;
    p3d_sys_call_direct(SH_MATH_SCALAR, &args);
    check_i16("6: FDIV16(1, 4)", res[0], 16384);

    args.op = OP_SCALAR_FIX8_MUL; args.arg0 = 384; args.arg1 = -512;
    p3d_sys_call_direct(SH_MATH_SCALAR, &args);
    check_i16("7: FIX8_MUL(1.5, -2.0)", res[0], -768);

    args.op = OP_SCALAR_SMAC32; args.arg0 = -300; args.arg1 = 400; args.arg2 = 20000;
    p3d_sys_call_direct(SH_MATH_SCALAR, &args);
    check_i32("8: SMAC32(-300,400,20k)", *(int32_t *)res, -100000L);

    args.op = OP_SCALAR_ABS16; args.arg0 = -4321;
    p3d_sys_call_direct(SH_MATH_SCALAR, &args);
    check_i16("9: ABS16(-4321)", res[0], 4321);

    args.op = OP_SCALAR_CLAMP16; args.arg0 = 500; args.arg1 = -100; args.arg2 = 250;
    p3d_sys_call_direct(SH_MATH_SCALAR, &args);
    check_i16("10: CLAMP16(500,-100,250)", res[0], 250);

    args.op = OP_SCALAR_SINCOS; args.arg0 = 0;
    p3d_sys_call_direct(SH_MATH_SCALAR, &args);
    check_i16("11: SIN(0 deg)", res[0], 0);
    check_i16("11: COS(0 deg)", res[1], 256);

    args.op = OP_SCALAR_SINCOS; args.arg0 = 32;
    p3d_sys_call_direct(SH_MATH_SCALAR, &args);
    check_i16("11: SIN(45 deg)", res[0], 181);
    check_i16("11: COS(45 deg)", res[1], 181);

    args.op = OP_SCALAR_SINCOS; args.arg0 = 64;
    p3d_sys_call_direct(SH_MATH_SCALAR, &args);
    check_i16("11: SIN(90 deg)", res[0], 256);
    check_i16("11: COS(90 deg)", res[1], 0);

    args.op = OP_SCALAR_SINCOS; args.arg0 = 192;
    p3d_sys_call_direct(SH_MATH_SCALAR, &args);
    check_i16("11: SIN(270 deg)", res[0], -256);
    check_i16("11: COS(270 deg)", res[1], 0);
}

static void test_vec3(void) {
    Vec3MathArgs args;
    Vec3Pair *in_v  = (Vec3Pair *)work_buf;
    Vec3Out  *out_v = (Vec3Out *)(work_buf + 64);
    uint32_t phys_in  = dma_phys(in_v);
    uint32_t phys_out = dma_phys(out_v);

    printf("\n[2] SH_MATH_VEC3 (opcodes 0..7):\n");
    memset(&args, 0, sizeof(args));
    args.count      = 1;
    args.src_bank   = (uint16_t)(phys_in >> 16);
    args.src_offset = (uint16_t)(phys_in & 0xFFFF);
    args.dst_bank   = (uint16_t)(phys_out >> 16);
    args.dst_offset = (uint16_t)(phys_out & 0xFFFF);

    in_v->ax = 10; in_v->ay = -20; in_v->az = 30; in_v->aw = 1;
    in_v->bx = 5;  in_v->by = 40;  in_v->bz = -10; in_v->bw = 2;
    args.op = OP_VEC3_ADD;
    p3d_sys_call_direct(SH_MATH_VEC3, &args);
    check_i16("0: VEC3_ADD.x", out_v->rx, 15);
    check_i16("0: VEC3_ADD.y", out_v->ry, 20);
    check_i16("0: VEC3_ADD.z", out_v->rz, 20);

    args.op = OP_VEC3_SUB;
    p3d_sys_call_direct(SH_MATH_VEC3, &args);
    check_i16("1: VEC3_SUB.x", out_v->rx, 5);
    check_i16("1: VEC3_SUB.y", out_v->ry, -60);
    check_i16("1: VEC3_SUB.z", out_v->rz, 40);

    in_v->ax = 100; in_v->ay = -80; in_v->az = 60;
    in_v->bx = 128;
    args.op = OP_VEC3_SCALE;
    p3d_sys_call_direct(SH_MATH_VEC3, &args);
    check_i16("2: VEC3_SCALE.x", out_v->rx, 50);
    check_i16("2: VEC3_SCALE.y", out_v->ry, -40);
    check_i16("2: VEC3_SCALE.z", out_v->rz, 30);

    in_v->ax = 10; in_v->ay = -20; in_v->az = 30;
    in_v->bx = 5;  in_v->by = 40;  in_v->bz = -10;
    args.op = OP_VEC3_DOT;
    p3d_sys_call_direct(SH_MATH_VEC3, &args);
    check_i32("3: VEC3_DOT", *(int32_t *)out_v, -1050L);

    in_v->ax = 256; in_v->ay = 0;   in_v->az = 0;
    in_v->bx = 0;   in_v->by = 256; in_v->bz = 0;
    args.op = OP_VEC3_CROSS;
    p3d_sys_call_direct(SH_MATH_VEC3, &args);
    check_i16("4: VEC3_CROSS.z", out_v->rz, 256);

    in_v->ax = 3; in_v->ay = -4; in_v->az = 12;
    args.op = OP_VEC3_LEN2;
    p3d_sys_call_direct(SH_MATH_VEC3, &args);
    check_i32("5: VEC3_LEN2", *(int32_t *)out_v, 169L);

    in_v->ax = 64;
    args.op = OP_VEC3_SINCOS;
    p3d_sys_call_direct(SH_MATH_VEC3, &args);
    check_i16("6: VEC3_SINCOS.rx (sin)", out_v->rx, 256);
    check_i16("6: VEC3_SINCOS.ry (cos)", out_v->ry, 0);
    check_i16("6: VEC3_SINCOS.rz (-sin)", out_v->rz, -256);

    in_v->ax = 100; in_v->ay = 0; in_v->az = 0;
    in_v->bx = 0;   in_v->by = 0; in_v->bz = 64;
    args.op = OP_VEC3_ROT3;
    p3d_sys_call_direct(SH_MATH_VEC3, &args);
    check_i16("7: VEC3_ROT3(Z+90).x", out_v->rx, 0);
    check_i16("7: VEC3_ROT3(Z+90).y", out_v->ry, 100);
    check_i16("7: VEC3_ROT3(Z+90).z", out_v->rz, 0);
}

typedef struct {
    int16_t x;
    int16_t y;
    int16_t vx;
    int16_t vy;
} TestEntity;

static void test_stream(void) {
    StreamMathArgs sargs;
    MathJob *job     = (MathJob *)work_buf;
    int16_t *arr_a   = (int16_t *)(work_buf + 64);
    int16_t *arr_b   = (int16_t *)(work_buf + 96);
    int16_t *arr_dst = (int16_t *)(work_buf + 128);
    TestEntity *ents = (TestEntity *)(work_buf + 160);
    uint32_t phys_job = dma_phys(job);
    uint32_t phys_a   = dma_phys(arr_a);
    uint32_t phys_b   = dma_phys(arr_b);
    uint32_t phys_dst = dma_phys(arr_dst);
    uint32_t phys_ent = dma_phys(ents);
    uint8_t i;

    printf("\n[3] SH_MATH_STREAM (opcodes 0..10 + AoS stride):\n");
    memset(&sargs, 0, sizeof(sargs));
    sargs.job_bank   = (uint16_t)(phys_job >> 16);
    sargs.job_offset = (uint16_t)(phys_job & 0xFFFF);

    memset(job, 0, sizeof(MathJob));
    job->count      = 4;
    job->a_bank     = (uint16_t)(phys_a >> 16);   job->a_offset   = (uint16_t)(phys_a & 0xFFFF);   job->a_stride   = 2;
    job->b_bank     = (uint16_t)(phys_b >> 16);   job->b_offset   = (uint16_t)(phys_b & 0xFFFF);   job->b_stride   = 2;
    job->dst_bank   = (uint16_t)(phys_dst >> 16); job->dst_offset = (uint16_t)(phys_dst & 0xFFFF); job->dst_stride = 2;
    arr_a[0] = 10; arr_a[1] = -20; arr_a[2] = 30; arr_a[3] = -40;
    arr_b[0] = 100; arr_b[1] = 200; arr_b[2] = 300; arr_b[3] = 400;

    job->op = OP_STREAM_ADD;
    p3d_sys_call_direct(SH_MATH_STREAM, &sargs);
    check_i16("0: STREAM_ADD[0]", arr_dst[0], 110);
    check_i16("0: STREAM_ADD[3]", arr_dst[3], 360);

    job->op = OP_STREAM_SUB;
    p3d_sys_call_direct(SH_MATH_STREAM, &sargs);
    check_i16("1: STREAM_SUB[0]", arr_dst[0], -90);
    check_i16("1: STREAM_SUB[1]", arr_dst[1], -220);

    arr_a[0] = 256; arr_a[1] = 128; arr_a[2] = -512; arr_a[3] = 384;
    arr_b[0] = 512; arr_b[1] = -256; arr_b[2] = 128; arr_b[3] = 256;
    job->op = OP_STREAM_MUL_Q8;
    p3d_sys_call_direct(SH_MATH_STREAM, &sargs);
    check_i16("2: STREAM_MUL_Q8[0]", arr_dst[0], 512);
    check_i16("2: STREAM_MUL_Q8[2]", arr_dst[2], -256);

    arr_a[0] = 12; arr_a[1] = -7; arr_a[2] = 15; arr_a[3] = 25;
    arr_b[0] = 10; arr_b[1] = 8; arr_b[2] = -4; arr_b[3] = 4;
    job->op = OP_STREAM_MUL_LO;
    p3d_sys_call_direct(SH_MATH_STREAM, &sargs);
    check_i16("3: STREAM_MUL_LO[0]", arr_dst[0], 120);
    check_i16("3: STREAM_MUL_LO[1]", arr_dst[1], -56);

    arr_a[0] = 100; arr_a[1] = -90; arr_a[2] = 75; arr_a[3] = -42;
    arr_b[0] = 10; arr_b[1] = 9; arr_b[2] = -5; arr_b[3] = -6;
    job->op = OP_STREAM_DIV;
    p3d_sys_call_direct(SH_MATH_STREAM, &sargs);
    check_i16("4: STREAM_DIV[0]", arr_dst[0], 10);
    check_i16("4: STREAM_DIV[2]", arr_dst[2], -15);

    arr_a[0] = 40; arr_a[1] = -60; arr_a[2] = 100; arr_a[3] = -200;
    job->op = OP_STREAM_SCALE;
    job->scalar = 128;
    p3d_sys_call_direct(SH_MATH_STREAM, &sargs);
    check_i16("5: STREAM_SCALE[0]", arr_dst[0], 20);
    check_i16("5: STREAM_SCALE[3]", arr_dst[3], -100);

    job->op = OP_STREAM_ABS;
    p3d_sys_call_direct(SH_MATH_STREAM, &sargs);
    check_i16("7: STREAM_ABS[1]", arr_dst[1], 60);
    check_i16("7: STREAM_ABS[3]", arr_dst[3], 200);

    job->op = OP_STREAM_CLAMP;
    job->scalar = -50;
    job->scalar2 = 80;
    p3d_sys_call_direct(SH_MATH_STREAM, &sargs);
    check_i16("8: STREAM_CLAMP[1]", arr_dst[1], -50);
    check_i16("8: STREAM_CLAMP[2]", arr_dst[2], 80);
    for (i = 0; i < 4; i++) {
      arr_a[i] = (i + 1) * 10;
      arr_b[i] = (i + 1) * 100;
    }
    job->op = OP_STREAM_DOT;
    p3d_sys_call_direct(SH_MATH_STREAM, &sargs);
    check_i32("9: STREAM_DOT", *(int32_t *)arr_dst, 30000L);
    arr_b[0] = 13;
    arr_b[1] = 24;
    arr_b[2] = 30;
    arr_b[3] = 52;
    job->op = OP_STREAM_DIST2;
    p3d_sys_call_direct(SH_MATH_STREAM, &sargs);
    check_i32("10: STREAM_DIST2", *(int32_t *)arr_dst, 169L);
    for (i = 0; i < 4; i++) {
      ents[i].x = 100 + i * 10;
      ents[i].y = 999;
      ents[i].vx = 20 * (i + 1);
      ents[i].vy = -50;
    }
    arr_b[0] = 128;
    memset(job, 0, sizeof(MathJob));
    job->op = OP_STREAM_MAC;
    job->count = 4;
    job->a_bank = (uint16_t)(phys_ent >> 16);
    job->a_offset = (uint16_t)((phys_ent + 4) & 0xFFFF);
    job->a_stride = sizeof(TestEntity);
    job->b_bank = (uint16_t)(phys_b >> 16);
    job->b_offset = (uint16_t)(phys_b & 0xFFFF);
    job->b_stride = 0;
    job->c_bank = (uint16_t)(phys_ent >> 16);
    job->c_offset = (uint16_t)(phys_ent & 0xFFFF);
    job->c_stride = sizeof(TestEntity);
    job->dst_bank = (uint16_t)(phys_ent >> 16);
    job->dst_offset = (uint16_t)(phys_ent & 0xFFFF);
    job->dst_stride = sizeof(TestEntity);
    p3d_sys_call_direct(SH_MATH_STREAM, &sargs);
    check_i16("6: STREAM_MAC AoS x[0]", ents[0].x, 110);
    check_i16("6: STREAM_MAC AoS x[3]", ents[3].x, 170);
    check_i16("6: STREAM_MAC AoS y[0]", ents[0].y, 999);
}
int main(void) {
  work_buf = (uint8_t *)(((uint16_t)work_pool + 1) & ~1);
  if (((uint16_t)work_buf & 0x3FFF) + 512 > 0x4000)
    work_buf += 256;
  if (p3d_sys_init_gpu_only() != 0)
    return 1;
  test_scalar();
  printf("-- Press any key for VEC3 tests --\n");
  bdos(1, 0);
  test_vec3();
  printf("-- Press any key for STREAM tests --\n");
  bdos(1, 0);
  test_stream();
  printf("\n=== SUMMARY: %u PASSED, %u FAILED ===\n", pass_cnt, fail_cnt);
  return (fail_cnt == 0) ? 0 : 1;
}