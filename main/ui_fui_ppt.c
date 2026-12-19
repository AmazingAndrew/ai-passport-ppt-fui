// main/ui_fui_ppt.c — FUI layout for the PPT controller.
//
// One screen, three bands:
//   - top bar    : Bluetooth rune, title, battery
//   - main panel : timer (hero) + last action + state chip
//   - link panel : host link row + signal-quality row
//   - hint bar   : key legend / pairing instruction
//
// Layout math (ui_fui_ppt_home_layout / main_layout / link_layout) and the
// action/RSSI vocabularies are pure functions outside the ESP guard so
// tests/test_ui_fui_ppt_layout.c can validate bounds without LVGL. The
// real widget code is guarded by ESP_PLATFORM (always defined by the
// ESP-IDF build); the host build compiles no-op stubs instead.

#include "ui_fui_ppt.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ============================================================ */
/* Layout math — kept outside LVGL for host testing.            */
/* ============================================================ */

ui_fui_ppt_layout_t ui_fui_ppt_home_layout(void) {
    ui_fui_ppt_layout_t l = {
        .top_bar     = { .x = 0,   .y = 0,   .w = 240, .h = 44 },
        .accent_line = { .x = 0,   .y = 44,  .w = 240, .h = 2 },
        .main_panel  = { .x = 8,   .y = 50,  .w = 224, .h = 176 },
        .link_panel  = { .x = 8,   .y = 232, .w = 224, .h = 40 },
        .hint_bar    = { .x = 0,   .y = 290, .w = 240, .h = 30 },
    };
    return l;
}

ui_fui_ppt_main_layout_t ui_fui_ppt_main_layout(void) {
    ui_fui_ppt_layout_t l = ui_fui_ppt_home_layout();
    int x = l.main_panel.x, y = l.main_panel.y, w = l.main_panel.w;
    ui_fui_ppt_main_layout_t m = {
        .timer       = { x + 30,     y + 30,  164, 37 },  /* bold_32 */
        .prev_arrow  = { x + 8,      y + 30,  20,  37 },  /* bold_32 */
        .next_arrow  = { x + w - 28, y + 30,  20,  37 },
        .action      = { x + 12,     y + 82,  200, 25 },  /* bold_21 */
        .state_chip  = { x + 52,     y + 120, 120, 26 },
    };
    return m;
}

ui_fui_ppt_link_layout_t ui_fui_ppt_link_layout(void) {
    ui_fui_ppt_layout_t l = ui_fui_ppt_home_layout();
    int x = l.link_panel.x, y = l.link_panel.y;
    ui_fui_ppt_link_layout_t k = {
        .status_dot   = { x + 12,  y + 17, 6,   6 },
        .status_value = { x + 22,  y + 12, 90,  15 },  /* bold_13 */
        .signal_label = { x + 124, y + 13, 42,  13 },  /* regular_11 */
        .signal_value = { x + 172, y + 12, 48,  15 },  /* bold_13 */
    };
    return k;
}

ui_fui_ppt_link_quality_t ui_fui_ppt_link_quality(int rssi_dbm) {
    if (rssi_dbm < -100 || rssi_dbm > -1) return UI_FUI_PPT_LINK_NONE;
    if (rssi_dbm >= -55)                   return UI_FUI_PPT_LINK_STRONG;
    if (rssi_dbm >= -75)                   return UI_FUI_PPT_LINK_MEDIUM;
    return UI_FUI_PPT_LINK_WEAK;
}

const char *ui_fui_ppt_link_quality_text(ui_fui_ppt_link_quality_t q) {
    switch (q) {
        case UI_FUI_PPT_LINK_STRONG: return "STRONG";
        case UI_FUI_PPT_LINK_MEDIUM: return "MEDIUM";
        case UI_FUI_PPT_LINK_WEAK:   return "WEAK";
        case UI_FUI_PPT_LINK_NONE:
        default:                     return "--";
    }
}

uint32_t ui_fui_ppt_link_quality_color(ui_fui_ppt_link_quality_t q) {
    switch (q) {
        case UI_FUI_PPT_LINK_STRONG: return UI_FUI_PPT_TEAL;
        case UI_FUI_PPT_LINK_MEDIUM: return UI_FUI_PPT_AMBER;
        case UI_FUI_PPT_LINK_WEAK:   return UI_FUI_PPT_RED;
        case UI_FUI_PPT_LINK_NONE:
        default:                     return UI_FUI_PPT_MUTED;
    }
}

unsigned ui_fui_ppt_accent_fill(unsigned width,
                                ui_fui_ppt_link_quality_t q) {
    switch (q) {
        case UI_FUI_PPT_LINK_STRONG: return width;
        case UI_FUI_PPT_LINK_MEDIUM: return (width * 2u) / 3u;
        case UI_FUI_PPT_LINK_WEAK:   return width / 3u;
        case UI_FUI_PPT_LINK_NONE:
        default:                     return 0u;
    }
}

uint32_t ui_fui_ppt_action_color(ui_fui_ppt_action_t a) {
    switch (a) {
        case UI_FUI_PPT_ACTION_PREV:
        case UI_FUI_PPT_ACTION_NEXT:   return UI_FUI_PPT_TEAL;
        case UI_FUI_PPT_ACTION_START:  return UI_FUI_PPT_ORANGE;
        case UI_FUI_PPT_ACTION_EXIT:   return UI_FUI_PPT_AMBER;
        case UI_FUI_PPT_ACTION_RESET_ARM:
        case UI_FUI_PPT_ACTION_BT_NOT_READY:
        case UI_FUI_PPT_ACTION_OK_TO_PAIR:    return UI_FUI_PPT_AMBER;
        case UI_FUI_PPT_ACTION_RESETTING:
        case UI_FUI_PPT_ACTION_BLE_INIT_FAIL: return UI_FUI_PPT_RED;
        case UI_FUI_PPT_ACTION_PAIRING:       return UI_FUI_PPT_MAGENTA;
        case UI_FUI_PPT_ACTION_READY:
        default:                              return UI_FUI_PPT_MUTED;
    }
}

const char *ui_fui_ppt_action_text(ui_fui_ppt_action_t a) {
    switch (a) {
        case UI_FUI_PPT_ACTION_PREV:           return "<< PREV";
        case UI_FUI_PPT_ACTION_NEXT:           return "NEXT >>";
        case UI_FUI_PPT_ACTION_START:          return "START SHOW";
        case UI_FUI_PPT_ACTION_EXIT:           return "EXIT SHOW";
        case UI_FUI_PPT_ACTION_RESET_ARM:      return "RESET ARM";
        case UI_FUI_PPT_ACTION_RESETTING:      return "RESETTING...";
        case UI_FUI_PPT_ACTION_BLE_INIT_FAIL:  return "BLE INIT FAIL";
        case UI_FUI_PPT_ACTION_BT_NOT_READY:   return "BT NOT READY";
        case UI_FUI_PPT_ACTION_PAIRING:        return "SEARCHING";
        case UI_FUI_PPT_ACTION_OK_TO_PAIR:     return "PRESS OK";
        case UI_FUI_PPT_ACTION_READY:
        default:                               return "STANDBY";
    }
}

#ifdef ESP_PLATFORM
/* Firmware build: LVGL is present; declare the embedded fonts. */
#include "lvgl.h"

LV_FONT_DECLARE(ui_font_kode_regular_11);
LV_FONT_DECLARE(ui_font_kode_regular_13);
LV_FONT_DECLARE(ui_font_kode_bold_13);
LV_FONT_DECLARE(ui_font_kode_bold_15);
LV_FONT_DECLARE(ui_font_kode_bold_21);
LV_FONT_DECLARE(ui_font_kode_bold_32);

struct ui_fui_ppt_s {
    lv_obj_t *screen;

    /* top bar */
    lv_obj_t *bt_glyph;           /* vector Bluetooth rune, status lamp */
    lv_obj_t *battery_pct;
    lv_obj_t *battery_segments[5];

    /* status strip under the top bar: link gauge (empty / 1/3 / 2/3 / full) */
    lv_obj_t *accent_fill;

    /* main panel */
    lv_obj_t *timer_label;        /* MM:SS or HH:MM:SS */
    lv_obj_t *prev_arrow;
    lv_obj_t *next_arrow;
    lv_obj_t *action_label;       /* last-action feedback */
    lv_obj_t *state_chip;         /* outlined chip behind the state word */
    lv_obj_t *state_label;        /* state word inside the chip */

    /* link panel */
    lv_obj_t *link_dot;
    lv_obj_t *link_value;
    lv_obj_t *signal_value;

    /* hint bar */
    lv_obj_t *hint_label;
};

/* ============================================================ */
/* Helpers                                                       */
/* ============================================================ */

static lv_obj_t *mk_box(lv_obj_t *parent, int x, int y, int w, int h,
                        uint32_t bg, lv_opa_t opa) {
    lv_obj_t *o = lv_obj_create(parent);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_pos(o, x, y);
    lv_obj_set_size(o, w, h);
    lv_obj_set_style_pad_all(o, 0, 0);
    lv_obj_set_style_radius(o, 0, 0);
    lv_obj_set_style_border_width(o, 0, 0);
    lv_obj_set_style_bg_color(o, lv_color_hex(bg), 0);
    lv_obj_set_style_bg_opa(o, opa, 0);
    return o;
}

static lv_obj_t *mk_label(lv_obj_t *parent, const char *txt, int x, int y,
                          const lv_font_t *font, uint32_t color) {
    lv_obj_t *o = lv_label_create(parent);
    lv_label_set_text(o, txt);
    lv_obj_set_pos(o, x, y);
    lv_obj_set_style_text_font(o, font, 0);
    lv_obj_set_style_text_color(o, lv_color_hex(color), 0);
    return o;
}

/* ============================================================ */
/* Construction                                                  */
/* ============================================================ */

ui_fui_ppt_t *ui_fui_ppt_create(void) {
    ui_fui_ppt_t *ui = calloc(1, sizeof *ui);
    if (!ui) return NULL;

    ui->screen = lv_obj_create(NULL);
    lv_obj_remove_flag(ui->screen, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_pad_all(ui->screen, 0, 0);
    lv_obj_set_style_border_width(ui->screen, 0, 0);
    lv_obj_set_style_bg_color(ui->screen, lv_color_hex(UI_FUI_PPT_BG), 0);

    ui_fui_ppt_layout_t l = ui_fui_ppt_home_layout();
    ui_fui_ppt_main_layout_t m = ui_fui_ppt_main_layout();
    ui_fui_ppt_link_layout_t k = ui_fui_ppt_link_layout();

    /* ---- top bar ---- */
    mk_box(ui->screen, l.top_bar.x, l.top_bar.y,
           l.top_bar.w, l.top_bar.h, UI_FUI_PPT_PANEL, LV_OPA_COVER);

    /* Status strip under the top bar: a full-width dim track plus a fill
     * that shows the BLE link gauge — empty when idle/offline, one third
     * (magenta, blinking) while advertising for pairing, and one third /
     * two thirds / full in the quality colour (weak / medium / strong) once
     * connected. It replaces the old two-tone decoration, which meant
     * nothing and never changed. */
    mk_box(ui->screen, l.accent_line.x, l.accent_line.y,
           l.accent_line.w, l.accent_line.h,
           UI_FUI_PPT_RUST, LV_OPA_60);
    ui->accent_fill = mk_box(ui->screen, l.accent_line.x, l.accent_line.y,
                             0, l.accent_line.h,
                             UI_FUI_PPT_MUTED, LV_OPA_COVER);
    lv_obj_add_flag(ui->accent_fill, LV_OBJ_FLAG_HIDDEN);

    /* Bluetooth rune drawn as one polyline: Kode Mono has no rune glyph,
     * and a vector stroke matches the FUI wireframe style. */
    static lv_point_precise_t bt_pts[] = {
        { 1, 6 }, { 11, 14 }, { 6, 18 }, { 6, 2 }, { 11, 6 }, { 1, 14 },
    };
    ui->bt_glyph = lv_line_create(ui->screen);
    lv_line_set_points(ui->bt_glyph, bt_pts, 6);
    lv_obj_set_pos(ui->bt_glyph, 12, 13);
    lv_obj_set_style_line_width(ui->bt_glyph, 2, 0);
    lv_obj_set_style_line_rounded(ui->bt_glyph, true, 0);
    lv_obj_set_style_line_color(ui->bt_glyph,
                                lv_color_hex(UI_FUI_PPT_MUTED), 0);

    /* Title only: the old "BLE HID REMOTE" subtitle ran 9 px past the
     * battery separator (x=132), so the bar now keeps one label and centres
     * it in the 44 px band. */
    mk_label(ui->screen, "PPT CTRL", 48, 13,
             &ui_font_kode_bold_15, UI_FUI_PPT_TEXT);

    /* battery: percent text + 5 segment cells, right-aligned in top bar */
    const int batt_total_w = 5 * 9 + 4 * 3;   /* 57 */
    const int seg_x = 240 - 8 - batt_total_w; /* 175 */
    const int pct_x = seg_x - 6 - 30;         /* 139 */
    mk_box(ui->screen, pct_x - 7, 12, 1, 20, UI_FUI_PPT_RUST, LV_OPA_60);
    ui->battery_pct = mk_label(ui->screen, "--%", pct_x, 15,
                               &ui_font_kode_regular_11, UI_FUI_PPT_TEXT);
    lv_obj_set_width(ui->battery_pct, 30);
    lv_obj_set_style_text_align(ui->battery_pct, LV_TEXT_ALIGN_RIGHT, 0);
    for (unsigned i = 0; i < 5; i++) {
        ui->battery_segments[i] = mk_box(ui->screen,
                                          seg_x + (int)i * (9 + 3), 17, 9, 9,
                                          UI_FUI_PPT_MUTED, LV_OPA_40);
    }

    /* ---- main panel ---- */
    mk_box(ui->screen, l.main_panel.x, l.main_panel.y,
           l.main_panel.w, l.main_panel.h,
           UI_FUI_PPT_PANEL, LV_OPA_COVER);

    ui->timer_label = mk_label(ui->screen, "00:00", m.timer.x, m.timer.y,
                               &ui_font_kode_bold_32, UI_FUI_PPT_TEAL);
    lv_obj_set_width(ui->timer_label, m.timer.w);
    lv_obj_set_style_text_align(ui->timer_label, LV_TEXT_ALIGN_CENTER, 0);

    ui->prev_arrow = mk_label(ui->screen, "<", m.prev_arrow.x, m.prev_arrow.y,
                              &ui_font_kode_bold_32, UI_FUI_PPT_ORANGE);
    lv_obj_set_width(ui->prev_arrow, m.prev_arrow.w);
    lv_obj_set_style_text_align(ui->prev_arrow, LV_TEXT_ALIGN_CENTER, 0);
    ui->next_arrow = mk_label(ui->screen, ">", m.next_arrow.x, m.next_arrow.y,
                              &ui_font_kode_bold_32, UI_FUI_PPT_ORANGE);
    lv_obj_set_width(ui->next_arrow, m.next_arrow.w);
    lv_obj_set_style_text_align(ui->next_arrow, LV_TEXT_ALIGN_CENTER, 0);

    ui->action_label = mk_label(ui->screen, "STANDBY",
                                m.action.x, m.action.y,
                                &ui_font_kode_bold_21, UI_FUI_PPT_MUTED);
    lv_obj_set_width(ui->action_label, m.action.w);
    lv_obj_set_style_text_align(ui->action_label, LV_TEXT_ALIGN_CENTER, 0);

    ui->state_chip = mk_box(ui->screen, m.state_chip.x, m.state_chip.y,
                            m.state_chip.w, m.state_chip.h,
                            UI_FUI_PPT_PANEL, LV_OPA_COVER);
    lv_obj_set_style_border_width(ui->state_chip, 1, 0);
    lv_obj_set_style_border_color(ui->state_chip,
                                  lv_color_hex(UI_FUI_PPT_MUTED), 0);
    ui->state_label = mk_label(ui->screen, "NO PAIR",
                               m.state_chip.x, m.state_chip.y + 5,
                               &ui_font_kode_bold_13, UI_FUI_PPT_MUTED);
    lv_obj_set_width(ui->state_label, m.state_chip.w);
    lv_obj_set_style_text_align(ui->state_label, LV_TEXT_ALIGN_CENTER, 0);

    /* ---- link panel ---- */
    mk_box(ui->screen, l.link_panel.x, l.link_panel.y,
           l.link_panel.w, l.link_panel.h,
           UI_FUI_PPT_PANEL_ALT, LV_OPA_COVER);
    /* One compact row: status dot + link word on the left, signal quality on
     * the right. The numbered section headers were removed after device
     * feedback: they cost two rows and read as decoration. */
    ui->link_dot = mk_box(ui->screen, k.status_dot.x, k.status_dot.y,
                          k.status_dot.w, k.status_dot.h,
                          UI_FUI_PPT_MUTED, LV_OPA_COVER);
    lv_obj_set_style_radius(ui->link_dot, LV_RADIUS_CIRCLE, 0);
    ui->link_value = mk_label(ui->screen, "WAITING",
                              k.status_value.x, k.status_value.y,
                              &ui_font_kode_bold_13, UI_FUI_PPT_MUTED);
    mk_label(ui->screen, "SIGNAL", k.signal_label.x, k.signal_label.y,
             &ui_font_kode_regular_11, UI_FUI_PPT_MUTED);
    ui->signal_value = mk_label(ui->screen, "--",
                                k.signal_value.x, k.signal_value.y,
                                &ui_font_kode_bold_13, UI_FUI_PPT_MUTED);

    /* ---- hint bar ---- */
    mk_box(ui->screen, l.hint_bar.x, l.hint_bar.y,
           l.hint_bar.w, 1, UI_FUI_PPT_RUST, LV_OPA_80);
    ui->hint_label = mk_label(ui->screen, "PRESS OK TO PAIR",
                              0, l.hint_bar.y + 8,
                              &ui_font_kode_regular_11, UI_FUI_PPT_MUTED);
    lv_obj_set_width(ui->hint_label, 240);
    lv_obj_set_style_text_align(ui->hint_label, LV_TEXT_ALIGN_CENTER, 0);

    lv_screen_load(ui->screen);
    return ui;
}

void ui_fui_ppt_destroy(ui_fui_ppt_t *ui) {
    if (!ui) return;
    if (ui->screen) lv_obj_delete(ui->screen);
    free(ui);
}

/* ============================================================ */
/* Setters                                                       */
/* ============================================================ */

void ui_fui_ppt_set_action(ui_fui_ppt_t *ui, ui_fui_ppt_action_t action) {
    if (!ui || !ui->action_label) return;
    lv_label_set_text(ui->action_label, ui_fui_ppt_action_text(action));
    lv_obj_set_style_text_color(ui->action_label,
                                lv_color_hex(ui_fui_ppt_action_color(action)), 0);
}

void ui_fui_ppt_set_state(ui_fui_ppt_t *ui, const char *state, uint32_t color) {
    if (!ui || !ui->state_label || !state) return;
    lv_label_set_text(ui->state_label, state);
    lv_obj_set_style_text_color(ui->state_label, lv_color_hex(color), 0);
    if (ui->state_chip) {
        lv_obj_set_style_border_color(ui->state_chip, lv_color_hex(color), 0);
    }
}

void ui_fui_ppt_set_timer(ui_fui_ppt_t *ui, const char *timer) {
    if (!ui || !ui->timer_label || !timer) return;
    lv_label_set_text(ui->timer_label, timer);
}

void ui_fui_ppt_set_link(ui_fui_ppt_t *ui, const char *text, uint32_t color) {
    if (!ui || !ui->link_value || !text) return;
    lv_label_set_text(ui->link_value, text);
    lv_obj_set_style_text_color(ui->link_value, lv_color_hex(color), 0);
    if (ui->link_dot) {
        lv_obj_set_style_bg_color(ui->link_dot, lv_color_hex(color), 0);
    }
    if (ui->bt_glyph) {
        lv_obj_set_style_line_color(ui->bt_glyph, lv_color_hex(color), 0);
    }
}

void ui_fui_ppt_set_battery(ui_fui_ppt_t *ui, int soc) {
    if (!ui) return;
    if (ui->battery_pct) {
        char pct[8];
        if (soc < 0 || soc > 100) snprintf(pct, sizeof(pct), "--%%");
        else                       snprintf(pct, sizeof(pct), "%d%%", soc);
        lv_label_set_text(ui->battery_pct, pct);
    }
    if (soc < 0 || soc > 100) {
        for (unsigned i = 0; i < 5; i++) {
            lv_obj_set_style_bg_color(ui->battery_segments[i],
                                      lv_color_hex(UI_FUI_PPT_MUTED), 0);
            lv_obj_set_style_bg_opa(ui->battery_segments[i], LV_OPA_40, 0);
        }
        return;
    }
    uint32_t color = (soc < 10) ? UI_FUI_PPT_RED
                    : (soc < 20) ? UI_FUI_PPT_AMBER
                                 : UI_FUI_PPT_TEAL;
    unsigned filled = soc > 0
        ? ((unsigned)soc * 5u + 99u) / 100u : 1u;
    for (unsigned i = 0; i < 5; i++) {
        bool on = i < filled;
        lv_obj_set_style_bg_color(ui->battery_segments[i],
            lv_color_hex(on ? color : UI_FUI_PPT_RUST), 0);
        lv_obj_set_style_bg_opa(ui->battery_segments[i],
            on ? LV_OPA_COVER : LV_OPA_40, 0);
    }
}

void ui_fui_ppt_set_rssi(ui_fui_ppt_t *ui, int rssi_dbm) {
    if (!ui || !ui->signal_value) return;
    ui_fui_ppt_link_quality_t q = ui_fui_ppt_link_quality(rssi_dbm);
    lv_label_set_text(ui->signal_value, ui_fui_ppt_link_quality_text(q));
    lv_obj_set_style_text_color(ui->signal_value,
        lv_color_hex(ui_fui_ppt_link_quality_color(q)), 0);
}

void ui_fui_ppt_set_hint(ui_fui_ppt_t *ui, const char *text) {
    if (!ui || !ui->hint_label || !text) return;
    lv_label_set_text(ui->hint_label, text);
}

void ui_fui_ppt_set_accent(ui_fui_ppt_t *ui, unsigned fill_px,
                           uint32_t color) {
    if (!ui || !ui->accent_fill) return;
    unsigned max_w = (unsigned)ui_fui_ppt_home_layout().accent_line.w;
    if (fill_px > max_w) fill_px = max_w;
    if (fill_px == 0u) {
        lv_obj_add_flag(ui->accent_fill, LV_OBJ_FLAG_HIDDEN);
        return;
    }
    lv_obj_remove_flag(ui->accent_fill, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_width(ui->accent_fill, (int32_t)fill_px);
    lv_obj_set_style_bg_color(ui->accent_fill, lv_color_hex(color), 0);
}

void ui_fui_ppt_set_pairing_blink(ui_fui_ppt_t *ui, bool bright) {
    if (!ui) return;
    lv_opa_t opa = bright ? LV_OPA_COVER : LV_OPA_30;
    if (ui->bt_glyph)
        lv_obj_set_style_line_opa(ui->bt_glyph, opa, 0);
    if (ui->link_dot)
        lv_obj_set_style_bg_opa(ui->link_dot, opa, 0);
    if (ui->link_value)
        lv_obj_set_style_text_opa(ui->link_value, opa, 0);
    if (ui->accent_fill)
        lv_obj_set_style_bg_opa(ui->accent_fill, opa, 0);
}

void ui_fui_ppt_set_arrow(ui_fui_ppt_t *ui, bool prev, bool active) {
    if (!ui) return;
    lv_obj_t *arrow = prev ? ui->prev_arrow : ui->next_arrow;
    if (!arrow) return;
    lv_obj_set_style_text_color(arrow, lv_color_hex(
        active ? UI_FUI_PPT_CREAM : UI_FUI_PPT_ORANGE), 0);
}

#else
/* ============================================================ */
/* Host stubs so the test compiles without LVGL.                 */
/* ============================================================ */

ui_fui_ppt_t *ui_fui_ppt_create(void) { return NULL; }
void           ui_fui_ppt_destroy(ui_fui_ppt_t *ui) { (void)ui; }
void           ui_fui_ppt_set_action(ui_fui_ppt_t *ui, ui_fui_ppt_action_t a) { (void)ui; (void)a; }
void           ui_fui_ppt_set_state(ui_fui_ppt_t *ui, const char *s, uint32_t c) { (void)ui; (void)s; (void)c; }
void           ui_fui_ppt_set_timer(ui_fui_ppt_t *ui, const char *s) { (void)ui; (void)s; }
void           ui_fui_ppt_set_link(ui_fui_ppt_t *ui, const char *s, uint32_t c) { (void)ui; (void)s; (void)c; }
void           ui_fui_ppt_set_battery(ui_fui_ppt_t *ui, int s) { (void)ui; (void)s; }
void           ui_fui_ppt_set_rssi(ui_fui_ppt_t *ui, int r) { (void)ui; (void)r; }
void           ui_fui_ppt_set_accent(ui_fui_ppt_t *ui, unsigned f, uint32_t c) { (void)ui; (void)f; (void)c; }
void           ui_fui_ppt_set_hint(ui_fui_ppt_t *ui, const char *s) { (void)ui; (void)s; }
void           ui_fui_ppt_set_pairing_blink(ui_fui_ppt_t *ui, bool b) { (void)ui; (void)b; }
void           ui_fui_ppt_set_arrow(ui_fui_ppt_t *ui, bool p, bool a) { (void)ui; (void)p; (void)a; }
#endif
