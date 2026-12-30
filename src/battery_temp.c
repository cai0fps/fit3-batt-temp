/* SPDX-License-Identifier: Apache-2.0 */
/* battery_temp.c v3: Battery & Internal Temperature monitor (.f3x), One UI style,
 * for Samsung Galaxy Fit3 (SM-R390, R390XXU0AZA3).
 *
 * Verified live on real hardware:
 *   - power_ctrl(1, &pct, 1)      [0x2c0a9e24] -> battery % (0..100)
 *   - kvb_read(0x30, raw, 36, 0)  [0x2c0eaeec] -> store-B key 0x30:
 *       +0x13 u8    charger status (0 = discharging)
 *       +0x1c float battery temperature in °C  (e.g. 0x42100000 = 36.0 C)
 *       +0x20 float battery voltage in V       (e.g. 0x40791687 = 3.892 V)
 *
 * Layout (256 x 402), One UI Watch look: black page, small centred title, a hero card with the
 * big percentage, a pill progress bar and the charge state, two half-width tiles (temperature,
 * voltage) and a full-width pill button.
 */
#include "ui.h"
#include "batt_fmt.h"

#define BAT_POWER_CTRL(type, out, n)     F(0x2c0a9e24, i32, (u32, u32 *, u32))(type, out, n)
#define BAT_KVB_READ(key, buf, len, idx) F(0x2c0eaeec, i32, (u32, void *, u32, u32))(key, buf, len, idx)

#define ALIGN_RIGHT 3        /* LV_TEXT_ALIGN_RIGHT (ui.h: LEFT 0 / CENTER 2) */

#define C_GOOD   0x3666      /* soft green RGB565 */
#define C_COOL   0x5d9f      /* soft blue RGB565 */
#define C_HOT    0xfb06      /* warm orange-red RGB565 */

/* geometry */
#define PAD      6
#define CARD_W   (SCREEN_W - 2 * PAD)           /* 244 */
#define TILE_W   ((CARD_W - PAD) / 2)           /* 119 */
#define HERO_Y   38
#define HERO_H   176
#define TILE_Y   (HERO_Y + HERO_H + 8)          /* 222 */
#define TILE_H   108
#define BTN_Y    (TILE_Y + TILE_H + 12)         /* 342, pill is 52 high -> ends at 394 */
#define BAR_X    24
#define BAR_W    (CARD_W - 2 * BAR_X)           /* 196 */
#define BAR_H    12
#define RADIUS   28

#define LOW_PCT  15
#define MID_PCT  35
#define TICK_MS  2000

typedef struct {
    u32 pct;
    u32 status;
    i32 temp_x10;   /* e.g. 360 = 36.0 C */
    i32 volt_mv;    /* e.g. 3892 = 3.892 V */
    i32 ok_pct;     /* power_ctrl result (>= 0 ok) */
    i32 ok_kvb;     /* kvb_read result (>= 0 ok) */
    u8  ok_temp, ok_volt;
    lv_obj_t *l_pct, *bar_fill;
    lv_obj_t *l_temp, *l_volt, *l_status;
    lv_timer_t *timer;
    char t_pct[TXT_MAX], t_temp[TXT_MAX], t_volt[TXT_MAX], t_status[TXT_MAX];
} BattState;

static void batt_sample(BattState *s) {
    u32 pct = 0;
    s->ok_pct = BAT_POWER_CTRL(1, &pct, 1);
    if (s->ok_pct >= 0) {               /* keep the last good value on a failed read */
        if (pct > 100) pct = 100;
        s->pct = pct;
    }

    u8 raw[36];
    fill8(raw, 0, sizeof(raw));
    s->ok_kvb = BAT_KVB_READ(0x30, raw, sizeof(raw), 0);
    if (s->ok_kvb >= 0) {
        i32 v;
        s->status = (u32)raw[0x13];
        s->ok_temp = (u8)(f32_bits_to_scaled(read_u32_le(raw + 0x1c), 10, &v) &&
                          in_range(v, TEMP_MIN_X10, TEMP_MAX_X10));
        if (s->ok_temp) s->temp_x10 = v;
        s->ok_volt = (u8)(f32_bits_to_scaled(read_u32_le(raw + 0x20), 1000, &v) &&
                          in_range(v, VOLT_MIN_MV, VOLT_MAX_MV));
        if (s->ok_volt) s->volt_mv = v;
    } else {
        s->ok_temp = s->ok_volt = 0;
    }
}

static u16 temp_color(i32 t_x10) {
    return (t_x10 < 250) ? C_COOL :
           (t_x10 < 340) ? C_GOOD :
           (t_x10 < 400) ? C_SERVE : C_HOT;
}

static void batt_render(BattState *s) {
    char b[TXT_MAX];
    int have_pct = s->ok_pct >= 0;

    /* Battery % (FT_HUGE: digits and '-' only; the '%' sign is its own label) */
    if (have_pct) putn(b, s->pct, 1);
    else put(b, "--");
    set_txt(s->l_pct, s->t_pct, b);

    /* Charge bar */
    i32 fill_w = have_pct ? (i32)((s->pct * (u32)BAR_W) / 100u) : 0;
    if (fill_w > 0 && fill_w < BAR_H) fill_w = BAR_H;   /* keep the rounded cap visible */
    lv_obj_set_width(s->bar_fill, fill_w);
    u16 bar_col = !have_pct ? C_LINE :
                  (s->pct <= LOW_PCT) ? C_WARN :
                  (s->pct <= MID_PCT) ? C_SERVE : C_GOOD;
    set_bg_color(s->bar_fill, bar_col);

    /* Temperature tile (ASCII only: unit lives in the caption) */
    if (s->ok_temp) {
        fmt_fixed(b, s->temp_x10, 10u, 1, "");
        set_txt(s->l_temp, s->t_temp, b);
        set_text_color(s->l_temp, temp_color(s->temp_x10));
    } else {
        set_txt(s->l_temp, s->t_temp, "--.-");
        set_text_color(s->l_temp, C_MUTED);
    }

    /* Voltage tile */
    if (s->ok_volt) {
        fmt_fixed(b, s->volt_mv, 1000u, 3, "");
        set_txt(s->l_volt, s->t_volt, b);
        set_text_color(s->l_volt, C_WHITE);
    } else {
        set_txt(s->l_volt, s->t_volt, "-.---");
        set_text_color(s->l_volt, C_MUTED);
    }

    /* Charge state */
    const char *st;
    u16 st_col;
    if (s->ok_kvb < 0) {
        st = "Erro de leitura";  st_col = C_WARN;
    } else if (s->status != 0) {
        if (have_pct && s->pct >= 100) { st = "Carregada";  st_col = C_GOOD; }
        else                           { st = "Carregando"; st_col = C_GOOD; }
    } else if (have_pct && s->pct <= LOW_PCT) {
        st = "Bateria fraca";    st_col = C_WARN;
    } else {
        st = "Na bateria";       st_col = C_MUTED;
    }
    set_txt(s->l_status, s->t_status, st);
    set_text_color(s->l_status, st_col);
}

static void batt_update(BattState *s) {
    batt_sample(s);
    batt_render(s);
}

static void batt_refresh_cb(lv_event_t *e) {
    if (lv_event_get_code(e) != EV_CLICKED) return;
    BattState *s = (BattState *)lv_event_get_user_data(e);
    motor_once(1, 1);
    batt_update(s);
}

static void batt_tick(lv_timer_t *t) {
    batt_update((BattState *)timer_user_data(t));
}

static lv_obj_t *mk_tile(lv_obj_t *root, i32 x, const char *caption) {
    lv_obj_t *t = mk_box(root, x, TILE_Y, TILE_W, TILE_H, RADIUS, C_CARD);
    mk_text(t, 0, 16, TILE_W, FT_SMALL, C_MUTED, ALIGN_CENTER, caption);
    return t;
}

static void *batt_create(lv_obj_t *root) {
    BattState *s = (BattState *)app_malloc(sizeof(BattState));
    if (!s) return 0;
    fill8(s, 0, sizeof(BattState));
    s->ok_pct = s->ok_kvb = -1;

    mk_text(root, 0, 6, SCREEN_W, FT_SMALL, C_MUTED, ALIGN_CENTER, "Bateria");

    /* Hero card: big %, pill bar, charge state */
    lv_obj_t *hero = mk_box(root, PAD, HERO_Y, CARD_W, HERO_H, RADIUS, C_CARD);
    s->l_pct = mk_text(hero, 0, 6, 158, FT_HUGE, C_WHITE, ALIGN_RIGHT, "--");
    mk_text(hero, 162, 50, 60, FT_GAMES, C_MUTED, ALIGN_LEFT, "%");
    lv_obj_t *bar_bg = mk_box(hero, BAR_X, 116, BAR_W, BAR_H, BAR_H / 2, C_LINE);
    s->bar_fill = mk_box(bar_bg, 0, 0, 0, BAR_H, BAR_H / 2, C_GOOD);
    s->l_status = mk_text(hero, 0, 138, CARD_W, FT_SMALL, C_MUTED, ALIGN_CENTER, "");

    /* Two tiles: temperature and voltage */
    lv_obj_t *t_temp = mk_tile(root, PAD, "Temp C");
    s->l_temp = mk_text(t_temp, 0, 54, TILE_W, FT_NAME, C_MUTED, ALIGN_CENTER, "--.-");
    lv_obj_t *t_volt = mk_tile(root, PAD + TILE_W + PAD, "Volts");
    s->l_volt = mk_text(t_volt, 0, 54, TILE_W, FT_NAME, C_MUTED, ALIGN_CENTER, "-.---");

    /* Refresh button */
    mk_pill(root, PAD, BTN_Y, CARD_W, "Atualizar", 0, batt_refresh_cb, s);

    batt_update(s);
    s->timer = lv_timer_create(batt_tick, TICK_MS, s);
    return s;
}

static int batt_back(void *st) {
    (void)st;
    return 0;
}

static void batt_destroy(void *st) {
    BattState *s = (BattState *)st;
    if (!s) return;                     /* create() failed to allocate */
    if (s->timer) {
        lv_timer_del(s->timer);
        s->timer = 0;
    }
    app_free(s);
}

APP_EXPORT(battery_temp, "BattTemp", 0, batt_create, batt_back, batt_destroy)
