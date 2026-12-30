/* SPDX-License-Identifier: Apache-2.0 */
/* Host unit tests of src/batt_fmt.h:  gcc -w -I toolkit/src/watch -I src tests/test_batt_fmt.c -o /tmp/t && /tmp/t */
#include <stdio.h>
#include "ui.h"
#include "batt_fmt.h"

static int fails;
#define EXPECT(c) do { if (!(c)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static void dec(u32 bits, u32 scale, int ok, i32 want) {
    i32 v = 12345;
    int r = f32_bits_to_scaled(bits, scale, &v);
    EXPECT(r == ok);
    if (ok && r) {
        if (v != want) printf("  0x%08x x%u -> %d, want %d\n", bits, scale, v, want);
        EXPECT(v == want);
    }
}

static void fmt(i32 v, u32 div, int fd, const char *suf, const char *want) {
    char b[TXT_MAX];
    fmt_fixed(b, v, div, fd, suf);
    int same = 1;
    for (int i = 0; want[i] || b[i]; i++) if (b[i] != want[i]) { same = 0; break; }
    if (!same) printf("  fmt(%d) -> \"%s\", want \"%s\"\n", v, b, want);
    EXPECT(same);
}

int main(void) {
    dec(0x42100000, 10, 1, 360);      /* 36.0 */
    dec(0x40791687, 1000, 1, 3892);   /* 3.892 */
    dec(0xC1200000, 10, 1, -100);     /* -10.0 */
    dec(0x3F000000, 10, 1, 5);        /* 0.5 */
    dec(0x42C80000, 10, 1, 1000);     /* 100.0 */
    dec(0x00000000, 10, 0, 0);        /* zero */
    dec(0x80000000, 10, 0, 0);        /* -zero */
    dec(0x7F800000, 10, 0, 0);        /* +Inf */
    dec(0x7FC00000, 10, 0, 0);        /* NaN */
    dec(0x00000001, 10, 0, 0);        /* subnormal */
    dec(0x48C35000, 10, 0, 0);        /* 400000.0 (exponent 18: too big) */
    dec(0x477FFF00, 1000, 1, 65535000); /* 65535.0, largest exponent accepted */

    fmt(360, 10, 1, " C", "36.0 C");
    fmt(-5, 10, 1, "", "-0.5");
    fmt(3892, 1000, 3, " V", "3.892 V");
    fmt(4005, 1000, 3, "", "4.005");
    fmt(0, 10, 1, "", "0.0");

    EXPECT(in_range(360, TEMP_MIN_X10, TEMP_MAX_X10));
    EXPECT(!in_range(0, VOLT_MIN_MV, VOLT_MAX_MV));

    printf(fails ? "%d FAILED\n" : "all tests passed\n", fails);
    return fails != 0;
}
