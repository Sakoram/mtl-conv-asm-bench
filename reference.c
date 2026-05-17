/* SPDX-License-Identifier: BSD-3-Clause
 * Reference intrinsic implementation extracted verbatim from
 * Media-Transport-Library / lib/src/st2110/st_avx512_vbmi.c
 * Copyright(c) 2022 Intel Corporation
 *
 * Vendored here so this benchmark builds without a libmtl dependency.
 * Only the bits needed to drive the benchmark are included.
 */

#include <immintrin.h>
#include <stdint.h>
#include <string.h>

/* From include/st20_api.h (MTL_LITTLE_ENDIAN variant) */
#pragma pack(push, 1)
struct st20_rfc4175_422_10_pg2_be {
  uint8_t Cb00;
  uint8_t Y00 : 6;
  uint8_t Cb00_ : 2;
  uint8_t Cr00 : 4;
  uint8_t Y00_ : 4;
  uint8_t Y01 : 2;
  uint8_t Cr00_ : 6;
  uint8_t Y01_;
};
#pragma pack(pop)

static inline void st20_unpack_pg2be_422le10(struct st20_rfc4175_422_10_pg2_be* pg,
                                             uint16_t* cb00, uint16_t* y00,
                                             uint16_t* cr00, uint16_t* y01) {
  *cb00 = (pg->Cb00 << 2) + pg->Cb00_;
  *y00  = (pg->Y00  << 4) + pg->Y00_;
  *cr00 = (pg->Cr00 << 6) + pg->Cr00_;
  *y01  = (pg->Y01  << 8) + pg->Y01_;
}

/* ---- scalar reference ---- */
int st20_rfc4175_422be10_to_yuv422p10le_scalar(struct st20_rfc4175_422_10_pg2_be* pg,
                                               uint16_t* y, uint16_t* b, uint16_t* r,
                                               uint32_t w, uint32_t h) {
  int pg_cnt = (int)((uint64_t)w * h / 2);
  while (pg_cnt > 0) {
    st20_unpack_pg2be_422le10(pg, b, y, r, y + 1);
    b++; r++; y += 2; pg++;
    pg_cnt--;
  }
  return 0;
}

/* ---- AVX-512 VBMI2 intrinsic reference (verbatim from MTL) ---- */
static uint8_t be10_to_ple_permute_tbl_512[64] = {
    1, 0, 6, 5, 11, 10, 16, 15, 21, 20, 26, 25, 31, 30, 36, 35,
    3, 2, 8, 7, 13, 12, 18, 17, 23, 22, 28, 27, 33, 32, 38, 37,
    2, 1, 4, 3, 7, 6, 9, 8, 12, 11, 14, 13, 17, 16, 19, 18,
    22, 21, 24, 23, 27, 26, 29, 28, 32, 31, 34, 33, 37, 36, 39, 38,
};

static uint16_t be10_to_ple_srlv_tbl_512[32] = {
    6, 6, 6, 6, 6, 6, 6, 6,
    2, 2, 2, 2, 2, 2, 2, 2,
    4, 0, 4, 0, 4, 0, 4, 0,
    4, 0, 4, 0, 4, 0, 4, 0,
};

static uint16_t be10_to_ple_and_tbl_512[32] = {
    0x03ff, 0x03ff, 0x03ff, 0x03ff, 0x03ff, 0x03ff, 0x03ff, 0x03ff,
    0x03ff, 0x03ff, 0x03ff, 0x03ff, 0x03ff, 0x03ff, 0x03ff, 0x03ff,
    0x03ff, 0x03ff, 0x03ff, 0x03ff, 0x03ff, 0x03ff, 0x03ff, 0x03ff,
    0x03ff, 0x03ff, 0x03ff, 0x03ff, 0x03ff, 0x03ff, 0x03ff, 0x03ff,
};

__attribute__((target("avx512f,avx512bw,avx512vbmi,avx512vbmi2,avx512dq")))
int st20_rfc4175_422be10_to_yuv422p10le_intrinsic(
    struct st20_rfc4175_422_10_pg2_be* pg,
    uint16_t* y, uint16_t* b, uint16_t* r,
    uint32_t w, uint32_t h) {
  __m512i permute_le_mask = _mm512_loadu_si512((const void*)be10_to_ple_permute_tbl_512);
  __m512i srlv_le_mask    = _mm512_loadu_si512((const void*)be10_to_ple_srlv_tbl_512);
  __m512i srlv_and_mask   = _mm512_loadu_si512((const void*)be10_to_ple_and_tbl_512);
  __mmask64 k = 0xFFFFFFFFFFULL;

  int pg_cnt = (int)((uint64_t)w * h / 2);

  while (pg_cnt >= 8) {
    __m512i input = _mm512_maskz_loadu_epi8(k, pg);
    __m512i permute_le_result = _mm512_permutexvar_epi8(permute_le_mask, input);
    __m512i srlv_le_result = _mm512_srlv_epi16(permute_le_result, srlv_le_mask);
    __m512i stage = _mm512_and_si512(srlv_le_result, srlv_and_mask);

    pg += 8;

    __m128i result_B  = _mm512_extracti32x4_epi32(stage, 0);
    __m128i result_R  = _mm512_extracti32x4_epi32(stage, 1);
    __m128i result_Y0 = _mm512_extracti32x4_epi32(stage, 2);
    __m128i result_Y1 = _mm512_extracti32x4_epi32(stage, 3);

    _mm_storeu_si128((__m128i*)b, result_B);  b += 8;
    _mm_storeu_si128((__m128i*)r, result_R);  r += 8;
    _mm_storeu_si128((__m128i*)y, result_Y0); y += 8;
    _mm_storeu_si128((__m128i*)y, result_Y1); y += 8;

    pg_cnt -= 8;
  }

  while (pg_cnt > 0) {
    st20_unpack_pg2be_422le10(pg, b, y, r, y + 1);
    b++; r++; y += 2; pg++;
    pg_cnt--;
  }
  return 0;
}
