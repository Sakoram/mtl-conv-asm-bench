/* Single-variant harness for clean perf-stat attribution.
 * Usage: ./bench_only {i|h}   (i=intrinsic, h=handasm)
 * Defaults: 3840x2160, 4 buffer rotation, 400 iters.
 * Override with env: RES_W, RES_H, N_SETS, ITERS.
 */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

struct st20_rfc4175_422_10_pg2_be;
extern int st20_rfc4175_422be10_to_yuv422p10le_intrinsic(
    struct st20_rfc4175_422_10_pg2_be* pg, uint16_t* y, uint16_t* b, uint16_t* r,
    uint32_t w, uint32_t h);
extern int st20_rfc4175_422be10_to_yuv422p10le_handasm(
    void* pg, uint16_t* y, uint16_t* b, uint16_t* r, uint32_t w, uint32_t h);

static double now(void) {
  struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t);
  return t.tv_sec + t.tv_nsec * 1e-9;
}

int main(int argc, char** argv) {
  int hand = (argc > 1 && argv[1][0] == 'h');
  uint32_t w = getenv("RES_W") ? (uint32_t)atoi(getenv("RES_W")) : 3840;
  uint32_t h = getenv("RES_H") ? (uint32_t)atoi(getenv("RES_H")) : 2160;
  int n_sets = getenv("N_SETS") ? atoi(getenv("N_SETS")) : 4;
  int iters  = getenv("ITERS")  ? atoi(getenv("ITERS"))  : 400;
  if (n_sets < 1) n_sets = 1;
  if (n_sets > 16) n_sets = 16;

  size_t pg = (size_t)w * h / 2, in = pg * 5, ys = pg * 4, bs = pg * 2;
  uint8_t* ins[16]; uint16_t* yy[16]; uint16_t* bb[16]; uint16_t* rr[16];
  for (int i = 0; i < n_sets; i++) {
    ins[i] = aligned_alloc(64, (in + 63) & ~63);
    yy[i]  = aligned_alloc(64, (ys + 63) & ~63);
    bb[i]  = aligned_alloc(64, (bs + 63) & ~63);
    rr[i]  = aligned_alloc(64, (bs + 63) & ~63);
    for (size_t k = 0; k < in; k++) ins[i][k] = (uint8_t)(k * 131u + 7u + i);
  }

  for (int i = 0; i < 4; i++) {
    int s = i % n_sets;
    if (hand) st20_rfc4175_422be10_to_yuv422p10le_handasm  ((void*)ins[s], yy[s], bb[s], rr[s], w, h);
    else      st20_rfc4175_422be10_to_yuv422p10le_intrinsic((void*)ins[s], yy[s], bb[s], rr[s], w, h);
  }

  double t0 = now();
  for (int i = 0; i < iters; i++) {
    int s = i % n_sets;
    if (hand) st20_rfc4175_422be10_to_yuv422p10le_handasm  ((void*)ins[s], yy[s], bb[s], rr[s], w, h);
    else      st20_rfc4175_422be10_to_yuv422p10le_intrinsic((void*)ins[s], yy[s], bb[s], rr[s], w, h);
  }
  double t1 = now();

  fprintf(stderr, "variant=%s res=%ux%u sets=%d iters=%d %.3f ms/frame  %.2f GB/s in\n",
          hand ? "handasm" : "intrinsic", w, h, n_sets, iters,
          (t1 - t0) * 1000 / iters,
          (double)in * iters / (t1 - t0) / 1e9);
  return 0;
}
