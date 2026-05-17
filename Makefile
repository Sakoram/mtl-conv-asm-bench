CC      ?= gcc
CFLAGS  ?= -O3 -march=native -Wall -Wextra
LDFLAGS ?=
LIBS    ?=

# Pick one of: handasm.S (winner, 4x unroll + NT stores)
#              handasm_step_a_simple.S (1x baseline, cacheable stores)
#              handasm_step_b_unroll2.S (2x unroll experiment)
#              handasm_step_d_nt.S (2x unroll + NT stores experiment)
ASM ?= handasm.S

OBJ = reference.o $(ASM:.S=.o)

all: bench bench_real bench_only

%.o: %.c
	$(CC) $(CFLAGS) -c $< -o $@

%.o: %.S
	$(CC) -c $< -o $@

bench: bench.o $(OBJ)
	$(CC) $(CFLAGS) $^ -o $@ $(LDFLAGS) $(LIBS)

bench_real: bench_real.o $(OBJ)
	$(CC) $(CFLAGS) $^ -o $@ $(LDFLAGS) $(LIBS)

bench_only: bench_only.o $(OBJ)
	$(CC) $(CFLAGS) $^ -o $@ $(LDFLAGS) $(LIBS)

# Verify the host CPU has the required instruction set extensions.
# Linux /proc/cpuinfo flag names are 'avx512_vbmi2' and 'avx512dq'.
check-cpu:
	@grep -q -E '\bavx512_vbmi2\b' /proc/cpuinfo && echo "OK: AVX-512 VBMI2 present" \
		|| (echo "MISSING: AVX-512 VBMI2 not in /proc/cpuinfo flags. Required."; exit 1)
	@grep -q -E '\bavx512dq\b'     /proc/cpuinfo && echo "OK: AVX-512 DQ present"    \
		|| (echo "MISSING: AVX-512 DQ not in /proc/cpuinfo flags. Required.";    exit 1)

# Quick smoke: validate + simple bench
smoke: bench
	./bench

# Realistic bench, ~3s per resolution
real: bench_real
	./bench_real --secs 1.5

# perf stat per variant (needs perf_event_paranoid<=2 or sudo)
PERF_EVENTS = cycles,instructions,uops_issued.any,l2_rqsts.all_demand_miss,l2_rqsts.all_rfo,mem_load_l3_miss_retired.local_dram
perf: bench_only
	@echo "=== intrinsic ==="
	perf stat -e $(PERF_EVENTS) -- ./bench_only i || sudo perf stat -e $(PERF_EVENTS) -- ./bench_only i
	@echo "=== handasm ==="
	perf stat -e $(PERF_EVENTS) -- ./bench_only h || sudo perf stat -e $(PERF_EVENTS) -- ./bench_only h

# Compare different .S variants by swapping ASM=
compare:
	@for asm in handasm_step_a_simple.S handasm_step_b_unroll2.S handasm_step_d_nt.S handasm.S; do \
	  echo "=== variant: $$asm ==="; \
	  $(MAKE) clean >/dev/null; \
	  $(MAKE) ASM=$$asm bench_real >/dev/null && ./bench_real --secs 1.0; \
	done

# Inner-loop disassembly of the current ASM variant
disasm: $(ASM:.S=.o)
	objdump -d -M intel --no-show-raw-insn $< | head -80

clean:
	rm -f *.o bench bench_real bench_only

.PHONY: all clean smoke real perf compare check-cpu disasm
