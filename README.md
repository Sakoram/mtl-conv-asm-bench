# mtl-conv-asm-bench

Standalone benchmark + handwritten AVX-512 VBMI2 assembly implementation of
[Media-Transport-Library](https://github.com/OpenVisualCloud/Media-Transport-Library)'s
hot ST 2110-20 conversion `st20_rfc4175_422be10_to_yuv422p10le` (10-bit BE wire
format → planar YUV422P10LE — the dominant RX path consumed by FFmpeg / GStreamer).

The handwritten variant is **bit-exact** with the MTL intrinsic implementation
and runs **~1.55–1.60× faster** under cold-cache, multi-buffer conditions that
mirror real DPDK ingress.

## Files

| File | Role |
|---|---|
| `reference.c` | Scalar reference + AVX-512 VBMI2 intrinsic, copied verbatim from MTL (BSD-3-Clause) |
| `handasm.S` | **Winning hand-asm**: 4× unroll, lane-merge via `vshufi32x4`, non-temporal stores (`vmovntdq`) |
| `handasm_step_a_simple.S` | 1×-unroll baseline (cacheable stores) — used to show the gain is from B/C/D, not just from rewriting in asm |
| `handasm_step_b_unroll2.S` | Experiment: 2× unroll + merged stores, cacheable |
| `handasm_step_d_nt.S` | Experiment: 2× unroll + NT stores |
| `bench.c` | Original micro-bench: single buffer, hot cache (under-states the real-world gain) |
| `bench_real.c` | Realistic bench: rotates through 16 input/output buffer sets (~200 MB working set), forcing cold-cache loads on every call |
| `bench_only.c` | Single-variant harness for clean `perf stat` attribution |
| `Makefile` | Build + run targets |

## Requirements

- x86_64 Linux
- gcc with AVX-512 VBMI2 support (gcc ≥ 8)
- CPU with `avx512vbmi2`, `avx512dq`, `avx512bw`, `avx512vbmi` (Ice Lake / Tiger Lake / Sapphire Rapids / Granite Rapids / Emerald Rapids etc.)
- Optional: `perf` (for hardware counters)

```bash
make check-cpu    # verifies AVX-512 VBMI2 + DQ
```

## Quick start

```bash
make             # builds bench, bench_real, bench_only
./bench          # micro-bench (under-states gain)
./bench_real     # realistic multi-buffer bench  <-- USE THIS
```

## Targets

```bash
make smoke       # validate + micro-bench
make real        # realistic multi-buffer bench (1080p + 2160p)
make perf        # perf stat per variant (intrinsic vs handasm at 4K)
make compare     # rebuild + bench each .S variant
make disasm      # objdump of current ASM variant
ASM=handasm_step_a_simple.S make smoke   # swap which asm to build against
```

## What's actually different vs the MTL intrinsic

MTL's intrinsic loop (one iteration = 8 pixel groups = 16 pixels):

```
vmovdqu8 zmm0{k1}{z}, [pg]
vpermb   zmm0, zmm_perm, zmm0
vpsrlvw  zmm0, zmm0, zmm_srlv
vpandq   zmm0, zmm0, zmm_03ff
vextracti32x4 xmm1, zmm0, 0   ; lane0 -> B
vextracti32x4 xmm2, zmm0, 1   ; lane1 -> R
vextracti32x4 xmm3, zmm0, 2   ; lane2 -> Y0
vextracti32x4 xmm4, zmm0, 3   ; lane3 -> Y1
vmovdqu  [b], xmm1
vmovdqu  [r], xmm2
vmovdqu  [y], xmm3
vmovdqu  [y+16], xmm4
```

Handasm loop (one iteration = 32 pixel groups = 64 pixels) does:

1. **4× unroll** — 4 independent permute chains hide `vpermb`’s ~3-cycle latency
2. **Lane-packing via `vshufi32x4`** — 16 xmm stores collapsed into **4 zmm stores**
3. **Non-temporal stores (`vmovntdq`)** — outputs bypass cache, eliminating
   RFO (read-for-ownership) traffic on stores (the dominant memory cost at
   realistic working-set sizes)

Hardware-counter delta on Xeon Gold 6348 at 4K, 400 iters, 4-buffer rotation:

| Metric | Intrinsic | Handasm | Ratio |
|---|---:|---:|---:|
| Wall time | 1.43 s | 0.99 s | **0.69×** |
| Instructions | 3.66 G | 2.04 G | 0.56× |
| Uops issued | 3.57 G | 2.10 G | 0.59× |
| **L2 RFO** | **184 M** | **1.3 M** | **0.007× (143× fewer)** |
| L2 demand miss | 20.4 M | 0.95 M | 0.046× |
| L3 → local DRAM | 4.34 M | 5.25 M | 1.21× (NT bypasses L3) |

The 143× reduction in L2 RFO traffic is the dominant cause of the speedup.

## Baseline results — Intel Xeon Gold 6348 @ 2.60 GHz, 1S, single thread

L1d 48 KiB / L2 1.25 MiB / L3 42 MiB (per socket).

### `./bench` — original micro-bench (single buffer, hot cache)

| Resolution | Intrinsic | Handasm | Speedup |
|---|---:|---:|---:|
| 1920×1080 | 11.44 GB/s | 12.53 GB/s | 1.10× |
| 3840×2160 |  8.07 GB/s | 12.48 GB/s | 1.55× |

### `./bench_real` — realistic 16-buffer rotation (~200 MB working set)

| Resolution | Intrinsic | Handasm | Speedup |
|---|---:|---:|---:|
| 1920×1080 |  6.21 GB/s |  9.86 GB/s | **1.59×** |
| 3840×2160 |  6.33 GB/s |  9.87 GB/s | **1.56×** |

### `./bench_real --pollute` — extreme worst case (256 MB cache flush per call)

| Resolution | Intrinsic | Handasm | Speedup |
|---|---:|---:|---:|
| 1920×1080 |  0.27 GB/s |  0.28 GB/s | 1.03× |
| 3840×2160 |  0.96 GB/s |  1.02 GB/s | 1.06× |

In the `--pollute` mode the 256 MB scan dwarfs the conversion itself, so the
benchmark is dominated by the pollute scan, not the kernel. It exists as a
sanity check showing the kernel is no longer the bottleneck once memory is the
hard wall.

## Recommended workflow on the target (faster) machine

```bash
git clone <your-mirror>/mtl-conv-asm-bench
cd mtl-conv-asm-bench
make check-cpu
make
./bench           # sanity: validate=OK on both resolutions
./bench_real      # honest cold-cache numbers
make perf         # HW counters (needs sudo or perf_event_paranoid<=2)
make compare      # rebuild each .S variant and compare
```

Pin to a single physical core for stable numbers:

```bash
taskset -c 8 ./bench_real
```

If your CPU has SMT, prefer the physical core only.

## Performance counters — what to look for

`make perf` runs `perf stat` with:

- `cycles, instructions, uops_issued.any` — overall efficiency
- `l2_rqsts.all_demand_miss` — input-side memory pressure
- `l2_rqsts.all_rfo` — **the key one**: cacheable store RFOs
- `mem_load_l3_miss_retired.local_dram` — DRAM read traffic

Expected pattern: handasm should show **dramatically fewer RFOs**
(`l2_rqsts.all_rfo`) than intrinsic, and roughly equal-or-slightly-higher
DRAM-load events (NT stores skip L3 but inputs still come from DRAM).

## Caveat for upstreaming back into MTL

Non-temporal stores leave the output **not in cache** on return. If the
downstream consumer (encoder, payload writer) reads the output immediately on
the same core, it pays the cost of bringing it back from DRAM. The +55% at 4K
assumes the consumer is on a different core / not immediate. A production
patch would want to gate NT stores on `pg_cnt` size (use cacheable stores when
output ≤ L3/2, NT otherwise), or expose two flavors. The lane-merge alone
(without NT) gives a clean ~10% no-side-effect win on both sizes.

## License

Code in `reference.c` is copied from Media-Transport-Library and remains
BSD-3-Clause (Copyright 2022 Intel Corporation). The handwritten assembly and
benchmark harnesses are also BSD-3-Clause.
