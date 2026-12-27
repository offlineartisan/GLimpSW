/* SPDX-License-Identifier: MIT */
#ifndef GLIMPSW_RATTLE_H
#define GLIMPSW_RATTLE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Scalar R11G11B10f bit-pattern kernels (IEEE-754 binary32 bits passed as uint32_t). */
uint32_t glimpsw_pack_f11_scalar(uint32_t x);
uint32_t glimpsw_pack_f10_scalar(uint32_t x);
uint32_t glimpsw_unpack_f11_scalar(uint32_t c);
uint32_t glimpsw_unpack_f10_scalar(uint32_t c);
uint32_t glimpsw_pack_r11g11b10f_scalar(uint32_t r, uint32_t g, uint32_t b);

/*
 * Batch pack kernels (scalar base and 8-lane SIMD opt).
 * Preconditions:
 *   - r_ptr, g_ptr, b_ptr, dst_ptr are non-NULL and non-aliasing.
 *   - r_len >= n, g_len >= n, b_len >= n, dst_len >= n.
 */
void glimpsw_pack_r11g11b10f_batch_base(
    const uint32_t* r_ptr, size_t r_len,
    const uint32_t* g_ptr, size_t g_len,
    const uint32_t* b_ptr, size_t b_len,
    uint32_t* dst_ptr, size_t dst_len,
    size_t n);

void glimpsw_pack_r11g11b10f_batch_opt(
    const uint32_t* r_ptr, size_t r_len,
    const uint32_t* g_ptr, size_t g_len,
    const uint32_t* b_ptr, size_t b_len,
    uint32_t* dst_ptr, size_t dst_len,
    size_t n);

/*
 * Batch unpack kernels (scalar base and 8-lane SIMD opt).
 * Preconditions:
 *   - src_ptr, r_ptr, g_ptr, b_ptr are non-NULL and non-aliasing.
 *   - src_len >= n, r_len >= n, g_len >= n, b_len >= n.
 */
void glimpsw_unpack_r11g11b10f_batch_base(
    const uint32_t* src_ptr, size_t src_len,
    uint32_t* r_ptr, size_t r_len,
    uint32_t* g_ptr, size_t g_len,
    uint32_t* b_ptr, size_t b_len,
    size_t n);

void glimpsw_unpack_r11g11b10f_batch_opt(
    const uint32_t* src_ptr, size_t src_len,
    uint32_t* r_ptr, size_t r_len,
    uint32_t* g_ptr, size_t g_len,
    uint32_t* b_ptr, size_t b_len,
    size_t n);

#ifdef __cplusplus
}
#endif

#endif /* GLIMPSW_RATTLE_H */
