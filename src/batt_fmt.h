/* SPDX-License-Identifier: Apache-2.0 */
/* batt_fmt.h: pure helpers of battery_temp.c (no firmware calls), kept apart so they can be
 * unit-tested on the host (tests/test_batt_fmt.c). Include after "ui.h" (needs u32/i32/put/putn). */
#ifndef BATT_FMT_H
#define BATT_FMT_H

typedef unsigned long long batt_u64;

static __attribute__((unused)) u32 read_u32_le(const u8 *p) {
    return (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24);
}

/* Pure-integer IEEE-754 binary32 -> signed scaled integer (scale = 10 or 1000), rounded to nearest.
 * No libgcc / soft-float needed. Returns 1 and writes *out on success; returns 0 for zero,
 * subnormal, Inf, NaN or a magnitude outside 2^-16 .. 2^16 (never a real battery reading). */
static __attribute__((unused)) int f32_bits_to_scaled(u32 bits, u32 scale, i32 *out) {
    u32 sign = bits >> 31;
    u32 raw_exp = (bits >> 23) & 0xffu;
    if (raw_exp == 0 || raw_exp == 0xffu) return 0;
    i32 exp = (i32)raw_exp - 127;
    if (exp < -16 || exp > 16) return 0;

    /* exp <= 16 keeps shift in -39..-7: always a right shift, and the result fits an i32
     * (< 2^17 * 1000). */
    batt_u64 mant = (batt_u64)((bits & 0x7fffffu) | 0x800000u) * (batt_u64)scale;
    u32 rshift = (u32)(23 - exp);
    i32 v = (i32)((mant + (1ULL << (rshift - 1))) >> rshift);
    *out = sign ? -v : v;
    return 1;
}

/* v / div with `frac_digits` decimals and a suffix, e.g. (360, 10, 1, " C") -> "36.0 C". */
static __attribute__((unused)) char *fmt_fixed(char *b, i32 v, u32 div, int frac_digits, const char *suffix) {
    u32 uv;
    if (v < 0) {
        *b++ = '-';
        uv = (u32)0 - (u32)v; /* no overflow on INT_MIN */
    } else {
        uv = (u32)v;
    }
    b = putn(b, uv / div, 1);
    *b++ = '.';
    b = putn(b, uv % div, frac_digits);
    return put(b, suffix);
}

/* Plausibility windows: anything outside is a bad read, shown as "--". */
#define TEMP_MIN_X10 (-400) /* -40.0 C */
#define TEMP_MAX_X10 1000   /* 100.0 C */
#define VOLT_MIN_MV  2500   /* 2.500 V */
#define VOLT_MAX_MV  5000   /* 5.000 V */

static __attribute__((unused)) int in_range(i32 v, i32 lo, i32 hi) { return v >= lo && v <= hi; }

#endif
