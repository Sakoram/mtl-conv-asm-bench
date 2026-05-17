/* Realistic multi-buffer benchmark.
 *  - Rotates through N independent input+output frame buffer sets (sized >> L3)
 *    so each call hits cold cache like real DPDK ingress.
 *  - Optional --pollute scans a 256 MB buffer between calls (extreme worst-case).
 *
 * Usage: ./bench_real [--pollute] [--sets N] [--res 1080|2160] [--secs S]
 */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <stdbool.h>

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

typedef struct { uint8_t* in; uint16_t* y; uint16_t* b; uint16_t* r; } frame_set_t;

static void* xalloc(size_t n) {
  size_t a = (n + 4095) & ~4095UL;
  void* p = aligned_alloc(64, a);
  if (!p) { perror("alloc"); exit(1); }
  return p;
}

static uint8_t* pollute_buf = NULL;
static const size_t POLLUTE_SZ = 256ULL * 1024 * 1024;

static void pollute_cache(void) {
  volatile uint64_t sink = 0;
  uint8_t* p = pollute_buf;
  for (size_t i = 0; i < POLLUTE_SZ; i += 64) sink += p[i];
  (void)sink;
}

static double bench_one(const char* name, frame_set_t* sets, int n_sets,
                        bool is_handasm, uint32_t w, uint32_t h,
                        double target_secs, bool pollute) {
  for (int i = 0; i < 4; i++) {
    int s = i % n_sets;
    if (is_handasm) st20_rfc4175_422be10_to_yuv422p10le_handasm  ((void*)sets[s].in, sets[s].y, sets[s].b, sets[s].r, w, h);
    else            st20_rfc4175_422be10_to_yuv422p10le_intrinsic((void*)sets[s].in, sets[s].y, sets[s].b, sets[s].r, w, h);
  }

  int iters = 0, rot = 0;
  double t0 = now_s(), t1 = t0;
  while (t1 - t0 < target_secs) {
    for (int batch = 0; batch < 8; batch++) {
      int s = rot % n_sets;
      if (pollute) pollute_cache();
      if (is_handasm) st20_rfc4175_422be10_to_yuv422p10le_handasm  ((void*)sets[s].in, sets[s].y, sets[s].b, sets[s].r, w, h);
      else            st20_rfc4175_422be10_to_yuv422p10le_intrinsic((void*)sets[s].in, sets[s].y, sets[s].b, sets[s].r, w, h);
      rot++; iters++;
    }
    t1 = now_s();
  }
  double per_ms = (t1 - t0) * 1000.0 / iters;
  size_t in_bytes = (size_t)w * h * 5 / 2;
  double gbps = (double)in_bytes * iters / (t1 - t0) / 1e9;
  printf("  %-9s : %.3f ms/frame  in=%5.2f GB/s  (iters=%d, sets=%d, pollute=%d)\n",
         name, per_ms, gbps, iters, n_sets, (int)pollute);
  return per_ms;
}

static void run_res(uint32_t w, uint32_t h, int n_sets, double secs, bool pollute) {
  size_t pg_cnt = (size_t)w * h / 2;
  size_t in_bytes = pg_cnt * 5;
  size_t y_bytes  = pg_cnt * 4;
  size_t br_bytes = pg_cnt * 2;
  size_t total_per_set = in_bytes + y_bytes + 2 * br_bytes;
  printf("\n== %ux%u (%d sets, %.1f MB/set, total %.1f MB%s) ==\n",
         w, h, n_sets, total_per_set / 1024.0 / 1024.0,
         (double)n_sets * total_per_set / 1024.0 / 1024.0,
         pollute ? ", +cache-pollution" : "");

  frame_set_t* sets = calloc(n_sets, sizeof(*sets));
  for (int i = 0; i < n_sets; i++) {
    sets[i].in = xalloc(in_bytes);
    sets[i].y  = xalloc(y_bytes);
    sets[i].b  = xalloc(br_bytes);
    sets[i].r  = xalloc(br_bytes);
    for (size_t k = 0; k < in_bytes; k++)
      sets[i].in[k] = (uint8_t)((k * 131u + 7u + i * 13u) & 0xff);
  }

  uint16_t* y_a = xalloc(y_bytes), *b_a = xalloc(br_bytes), *r_a = xalloc(br_bytes);
  uint16_t* y_b = xalloc(y_bytes), *b_b = xalloc(br_bytes), *r_b = xalloc(br_bytes);
  st20_rfc4175_422be10_to_yuv422p10le_intrinsic((void*)sets[0].in, y_a, b_a, r_a, w, h);
  st20_rfc4175_422be10_to_yuv422p10le_handasm  ((void*)sets[0].in, y_b, b_b, r_b, w, h);
  int ok = !memcmp(y_a, y_b, y_bytes) && !memcmp(b_a, b_b, br_bytes) && !memcmp(r_a, r_b, br_bytes);
  printf("  validate=%s\n", ok ? "OK" : "FAIL");
  free(y_a); free(b_a); free(r_a); free(y_b); free(b_b); free(r_b);

  double t_ref  = bench_one("intrinsic", sets, n_sets, false, w, h, secs, pollute);
  double t_hand = bench_one("handasm",   sets, n_sets, true,  w, h, secs, pollute);
  printf("  speedup  : %.3fx\n", t_ref / t_hand);

  for (int i = 0; i < n_sets; i++) {
    free(sets[i].in); free(sets[i].y); free(sets[i].b); free(sets[i].r);
  }
  free(sets);
}

int main(int argc, char** argv) {
  bool pollute = false;
  int n_sets = 16;
  int res = 0;
  double secs = 1.5;

  for (int i = 1; i < argc; i++) {
    if      (!strcmp(argv[i], "--pollute"))                 pollute = true;
    else if (!strcmp(argv[i], "--sets") && i + 1 < argc)    n_sets = atoi(argv[++i]);
    else if (!strcmp(argv[i], "--res")  && i + 1 < argc)    res = atoi(argv[++i]);
    else if (!strcmp(argv[i], "--secs") && i + 1 < argc)    secs = atof(argv[++i]);
  }

  pollute_buf = xalloc(POLLUTE_SZ);
  memset(pollute_buf, 0x5a, POLLUTE_SZ);

  if (res == 0 || res == 1080) run_res(1920, 1080, n_sets, secs, pollute);
  if (res == 0 || res == 2160) run_res(3840, 2160, n_sets > 4 ? 4 : n_sets, secs, pollute);

  free(pollute_buf);
  return 0;
}
