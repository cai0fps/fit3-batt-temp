/* SPDX-License-Identifier: Apache-2.0 */
/* battery_temp.c v2: Native-style Battery & Internal Temperature monitor (.f3x)
 * for Samsung Galaxy Fit3 (SM-R390, R390XXU0AZA3).
 *
 * Verified live on real hardware:
 *   - power_ctrl(1, &pct, 1)      [0x2c0a9e24] -> battery % (0..100)
 *   - kvb_read(0x30, raw, 36, 0)  [0x2c0eaeec] -> store-B key 0x30:
 *       +0x13 u8    charger status (0 = discharging)
 *       +0x1c float battery temperature in °C  (e.g. 0x42100000 = 36.0 C)
 *       +0x20 float battery voltage in V       (e.g. 0x40791687 = 3.892 V)
 */
#include "ui.h"

typedef unsigned long long u64;

#define BAT_POWER_CTRL(type, out, n)     F(0x2c0a9e24, i32, (u32, u32 *, u32))(type, out, n)
#define BAT_KVB_READ(key, buf, len, idx) F(0x2c0eaeec, i32, (u32, void *, u32, u32))(key, buf, len, idx)

#define C_GOOD   0x3666 /* soft green RGB565 */
#define C_COOL   0x5d9f /* soft blue RGB565 */
#define C_HOT    0xfb06 /* warm orange-red RGB565 */
#define BAR_W    168

typedef struct {
    u32 pct;
    u32 status;
    i32 temp_x10;   /* e.g. 360 = 36.0 C */
    i32 volt_mv;    /* e.g. 3892 = 3.892 V */
    i32 ok_pct;
    i32 ok_kvb;
    lv_obj_t *l_pct, *bar_fill;
    lv_obj_t *l_temp, *l_volt, *l_status;
    lv_timer_t *timer;
    char t_pct[TXT_MAX], t_temp[TXT_MAX], t_volt[TXT_MAX], t_status[TXT_MAX];
} BattState;

static u32 read_u32_le(const u8 *p) {
    return (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24);
}

/* Pure-integer IEEE-754 binary32 -> signed scaled integer (scale = 10 or 1000).
 * No libgcc / soft-float needed. */
static i32 f32_bits_to_scaled(u32 bits, u32 scale) {
    u32 sign = bits >> 31;
    u32 raw_exp = (bits >> 23) & 0xffu;
    if (raw_exp == 0 || raw_exp == 0xffu) return 0; /* zero, subnormal, inf, NaN */
    i32 exp = (i32)raw_exp - 127;
    if (exp < -16 || exp > 16) return 0;

    u64 mant = (u64)((bits & 0x7fffffu) | 0x800000u) * (u64)scale;
    i32 shift = exp - 23;
    u64 val;
    if (shift >= 0) {
        val = mant << shift;
    } else {
        u32 rshift = (u32)(-shift);
        if (rshift >= 63) return 0;
        /* round to nearest */
        val = (mant + (1ULL << (rshift - 1))) >> rshift;
    }
    i32 out = (i32)val;
    return sign ? -out : out;
}

static char *fmt_fixed(char *b, i32 v, u32 div, int frac_digits, const char *suffix) {
    if (v < 0) {
        *b++ = '-';
        v = -v;
    }
    u32 uv = (u32)v;
    u32 whole = uv / div;
    u32 frac  = uv % div;
    b = putn(b, whole, 1);
    *b++ = '.';
    b = putn(b, frac, frac_digits);
    return put(b, suffix);
}

static void batt_sample(BattState *s) {
    u32 pct = 0;
    s->ok_pct = BAT_POWER_CTRL(1, &pct, 1);
    if (pct > 100) pct = 100;
    s->pct = pct;

    u8 raw[36];
    fill8(raw, 0, sizeof(raw));
    s->ok_kvb = BAT_KVB_READ(0x30, raw, 36, 0);
    if (s->ok_kvb >= 0) {
        s->status   = (u32)raw[0x13];
        s->temp_x10 = f32_bits_to_scaled(read_u32_le(raw + 0x1c), 10);
        s->volt_mv  = f32_bits_to_scaled(read_u32_le(raw + 0x20), 1000);
    }
}

static void batt_render(BattState *s) {
    char b[TXT_MAX];
    char *p;

    /* Battery % */
    p = b;
    if (s->ok_pct >= 0) {
        p = putn(p, s->pct, 1);
        put(p, "%");
    } else {
        put(p, "--%");
    }
    set_txt(s->l_pct, s->t_pct, b);

    /* Charge bar */
    i32 fill_w = (s->ok_pct >= 0) ? (i32)((s->pct * BAR_W) / 100u) : 0;
    if (fill_w < 0) fill_w = 0;
    if (fill_w > BAR_W) fill_w = BAR_W;
    lv_obj_set_width(s->bar_fill, fill_w);
    u16 bar_col = (s->pct <= 15) ? C_WARN : (s->pct <= 35 ? C_SERVE : C_GOOD);
    set_bg_color(s->bar_fill, bar_col);

    if (s->ok_kvb >= 0) {
        /* Temperature (ASCII " C" to stay safe with firmware font glyphs) */
        fmt_fixed(b, s->temp_x10, 10u, 1, " C");
        set_txt(s->l_temp, s->t_temp, b);
        u16 tcol = (s->temp_x10 < 250) ? C_COOL :
                   (s->temp_x10 < 340) ? C_GOOD :
                   (s->temp_x10 < 400) ? C_SERVE : C_HOT;
        set_text_color(s->l_temp, tcol);

        /* Voltage in Volts */
        fmt_fixed(b, s->volt_mv, 1000u, 3, " V");
        set_txt(s->l_volt, s->t_volt, b);

        /* Status */
        if (s->status == 0) {
            set_txt(s->l_status, s->t_status, "Na bateria");
            set_text_color(s->l_status, C_MUTED);
        } else {
            p = put(b, "Carregando (");
            p = putn(p, s->status, 1);
            put(p, ")");
            set_txt(s->l_status, s->t_status, b);
            set_text_color(s->l_status, C_GOOD);
        }
    } else {
        set_txt(s->l_temp, s->t_temp, "--.- C");
        set_txt(s->l_volt, s->t_volt, "-.--- V");
        set_txt(s->l_status, s->t_status, "Erro leitura");
    }
}

static void batt_refresh_cb(lv_event_t *e) {
    BattState *s = (BattState *)lv_event_get_user_data(e);
    if (lv_event_get_code(e) != EV_CLICKED) return;
    motor_once(1, 1);
    batt_sample(s);
    batt_render(s);
}

static void batt_tick(lv_timer_t *t) {
    BattState *s = (BattState *)timer_user_data(t);
    batt_sample(s);
    batt_render(s);
}

static void *batt_create(lv_obj_t *root) {
    BattState *s = (BattState *)app_malloc(sizeof(BattState));
    if (!s) return 0;
    fill8(s, 0, sizeof(BattState));

    mk_text(root, 0, 6, 256, FT_SMALL, C_MUTED, ALIGN_CENTER, "Bateria & Temp");

    /* Top hero card: compact % + bar */
    lv_obj_t *top = mk_box(root, 6, 34, 244, 84, 22, C_CARD);
    s->l_pct = mk_text(top, 0, 10, 244, FT_GAMES, C_WHITE, ALIGN_CENTER, "--%");
    lv_obj_t *bar_bg = mk_box(top, 38, 58, BAR_W, 10, 5, C_LINE);
    s->bar_fill = mk_box(bar_bg, 0, 0, 0, 10, 5, C_GOOD);

    /* Temperature card (single-line label + big readout, zero overlap) */
    lv_obj_t *c_temp = mk_box(root, 6, 128, 244, 98, 22, C_CARD);
    mk_text(c_temp, 0, 10, 244, FT_SMALL, C_MUTED, ALIGN_CENTER, "Temperatura");
    s->l_temp = mk_text(c_temp, 0, 40, 244, FT_POINT, C_SERVE, ALIGN_CENTER, "--.- C");

    /* Voltage & status card (stacked & centered, zero wrap) */
    lv_obj_t *c_vol = mk_box(root, 6, 236, 244, 96, 22, C_CARD);
    s->l_volt = mk_text(c_vol, 0, 12, 244, FT_GAMES, C_WHITE, ALIGN_CENTER, "-.--- V");
    s->l_status = mk_text(c_vol, 0, 56, 244, FT_SMALL, C_MUTED, ALIGN_CENTER, "");

    /* Refresh button */
    mk_pill(root, 6, 342, 244, "Atualizar", 0, batt_refresh_cb, s);

    batt_sample(s);
    batt_render(s);
    s->timer = lv_timer_create(batt_tick, 2000, s);
    return s;
}

static int batt_back(void *st) {
    (void)st;
    return 0;
}

static void batt_destroy(void *st) {
    BattState *s = (BattState *)st;
    if (s->timer) {
        lv_timer_del(s->timer);
        s->timer = 0;
    }
    app_free(s);
}

APP_EXPORT(battery_temp, "BattTemp", 0, batt_create, batt_back, batt_destroy)
