/* Bit-exact validation + simple hot-cache micro-benchmark.
 * Usage: ./bench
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

static double now_s(void) {
  struct timespec t;
  clock_gettime(CLOCK_MONOTONIC, &t);
  return t.tv_sec + t.tv_nsec * 1e-9;
}

static void run(uint32_t w, uint32_t h) {
  size_t pg_cnt = (size_t)w * h / 2;
  size_t in_bytes = pg_cnt * 5;
  uint8_t* in   = aligned_alloc(64, (in_bytes + 63) & ~63);
  uint16_t* y_a = aligned_alloc(64, (pg_cnt * 4 + 63) & ~63);
  uint16_t* b_a = aligned_alloc(64, (pg_cnt * 2 + 63) & ~63);
  uint16_t* r_a = aligned_alloc(64, (pg_cnt * 2 + 63) & ~63);
  uint16_t* y_b = aligned_alloc(64, (pg_cnt * 4 + 63) & ~63);
  uint16_t* b_b = aligned_alloc(64, (pg_cnt * 2 + 63) & ~63);
  uint16_t* r_b = aligned_alloc(64, (pg_cnt * 2 + 63) & ~63);
  for (size_t i = 0; i < in_bytes; i++) in[i] = (uint8_t)((i * 131u + 7u) & 0xff);

  st20_rfc4175_422be10_to_yuv422p10le_intrinsic((void*)in, y_a, b_a, r_a, w, h);
  st20_rfc4175_422be10_to_yuv422p10le_handasm  ((void*)in, y_b, b_b, r_b, w, h);
  int ok = !memcmp(y_a, y_b, pg_cnt * 4) && !memcmp(b_a, b_b, pg_cnt * 2)
        && !memcmp(r_a, r_b, pg_cnt * 2);
  printf("%ux%u validate=%s\n", w, h, ok ? "OK" : "FAIL");
  if (!ok) {
    for (size_t i = 0, d = 0; i < pg_cnt && d < 8; i++) {
      if (b_a[i] != b_b[i]) { printf("  B[%zu] ref=%04x hand=%04x\n", i, b_a[i], b_b[i]); d++; }
      if (r_a[i] != r_b[i]) { printf("  R[%zu] ref=%04x hand=%04x\n", i, r_a[i], r_b[i]); d++; }
    }
  }

  for (int i = 0; i < 5; i++)
    st20_rfc4175_422be10_to_yuv422p10le_intrinsic((void*)in, y_a, b_a, r_a, w, h);

  int iters = 50;
  double t0 = now_s(), t1 = t0;
  for (int i = 0; i < iters; i++)
    st20_rfc4175_422be10_to_yuv422p10le_intrinsic((void*)in, y_a, b_a, r_a, w, h);
  t1 = now_s();
  while (t1 - t0 < 1.0) {
    iters *= 2; t0 = now_s();
    for (int i = 0; i < iters; i++)
      st20_rfc4175_422be10_to_yuv422p10le_intrinsic((void*)in, y_a, b_a, r_a, w, h);
    t1 = now_s();
  }
  double t_ref = (t1 - t0) / iters;

  for (int i = 0; i < 5; i++)
    st20_rfc4175_422be10_to_yuv422p10le_handasm((void*)in, y_b, b_b, r_b, w, h);
  t0 = now_s();
  for (int i = 0; i < iters; i++)
    st20_rfc4175_422be10_to_yuv422p10le_handasm((void*)in, y_b, b_b, r_b, w, h);
  t1 = now_s();
  double t_hand = (t1 - t0) / iters;

  double gbps_ref  = (double)in_bytes / t_ref  / 1e9;
  double gbps_hand = (double)in_bytes / t_hand / 1e9;
  printf("  intrinsic: %.3f ms/frame  %.2f GB/s in\n", t_ref  * 1e3, gbps_ref);
  printf("  handasm  : %.3f ms/frame  %.2f GB/s in\n", t_hand * 1e3, gbps_hand);
  printf("  speedup  : %.3fx\n\n", t_ref / t_hand);

  free(in); free(y_a); free(b_a); free(r_a); free(y_b); free(b_b); free(r_b);
}

int main(void) {
  run(1920, 1080);
  run(3840, 2160);
  return 0;
}
