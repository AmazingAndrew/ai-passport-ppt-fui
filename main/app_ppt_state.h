// main/app_ppt_state.h — pure presentation-remote state machine.
//
// No LVGL, no ESP-IDF, no BSP types: all time-based behaviour (timer,
// transient action feedback, reset-combo window, arrow flash, pairing
// blink) and the render model (state word, link word, hint, action) live
// here so tests/test_app_ppt_state.c can drive every transition with fake
// timestamps on the host.
//
// Concurrency contract: app_ppt.c owns one app_ppt_state_t and mutates it
// from a single input task; the LVGL render timer copies it under a
// critical section and calls app_ppt_state_render() on the copy.
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "ppt_timer.h"
#include "ui_fui_ppt.h"

/* UI timing (milliseconds). */
#define APP_PPT_TRANSIENT_MS     4000u  /* action feedback stays on screen */
#define APP_PPT_BT_NOT_READY_MS  1500u  /* "BT NOT READY" notice */
#define APP_PPT_RESET_ARM_MS     3000u  /* UP-long arms reset for 3 s */
#define APP_PPT_ARROW_MS          800u  /* arrow highlight after prev/next */
#define APP_PPT_BLINK_MS          500u  /* pairing blink half-period */
#define APP_PPT_RESET_LATCH_MS  60000u  /* RESETTING stays until restart */
#define APP_PPT_RSSI_INVALID      127   /* BT spec "no sample" value */

typedef enum {
    APP_PPT_KEY_UP = 0,
    APP_PPT_KEY_DOWN,
    APP_PPT_KEY_OK,
} app_ppt_key_t;

typedef enum {
    APP_PPT_PRESS_CLICK = 0,
    APP_PPT_PRESS_LONG,
} app_ppt_press_t;

typedef enum {
    APP_PPT_CMD_NONE = 0,
    APP_PPT_CMD_PREV,        /* send Left Arrow */
    APP_PPT_CMD_NEXT,        /* send Right Arrow */
    APP_PPT_CMD_START_SHOW,  /* send start-slideshow sequence */
    APP_PPT_CMD_EXIT_SHOW,   /* send Escape */
    APP_PPT_CMD_PAIR,        /* start advertising for pairing */
    APP_PPT_CMD_RESET_BOND,  /* clear pairing and restart */
} app_ppt_cmd_t;

typedef enum {
    APP_PPT_LINK_IDLE = 0,      /* radio idle, not bonded, waiting for OK */
    APP_PPT_LINK_ADVERTISING,   /* advertising for a host */
    APP_PPT_LINK_CONNECTED,     /* HID link up and authenticated */
} app_ppt_link_t;

typedef struct {
    uint32_t last_ms;           /* timestamp of the last tick */
    app_ppt_link_t link;
    bool ble_failed;            /* ble_hid_init() failed; sticky */
    bool reset_armed;           /* UP-long seen, DOWN-long within window */
    uint32_t reset_arm_until_ms;
    bool resetting;             /* RESET_BOND issued; sticky until restart */
    ui_fui_ppt_action_t transient;      /* UI_FUI_PPT_ACTION_READY = none */
    uint32_t transient_until_ms;
    bool arrow_flash;
    bool arrow_prev;            /* true = prev arrow, false = next arrow */
    uint32_t arrow_until_ms;
    bool blink_bright;
    uint32_t blink_next_ms;
    ppt_timer_t timer;
    uint32_t timer_ms;          /* sub-second accumulator */
    int8_t rssi;                /* APP_PPT_RSSI_INVALID when no sample */
    int battery;                /* -1 when unknown */
} app_ppt_state_t;

/* What the UI should show at one point in time. All text pointers are
 * string literals (static storage) so callers can compare by pointer. */
typedef struct {
    const char *state_text;
    uint32_t state_color;
    ui_fui_ppt_action_t action;
    const char *link_text;
    uint32_t link_color;
    const char *hint;
    bool blink_bright;
    bool arrow_prev_active;
    bool arrow_next_active;
    int battery;
    int rssi;
    char timer_text[16];
    /* Status strip under the top bar: link gauge fill width and colour
     * (derived here so the host state test pins every state). */
    unsigned accent_fill_px;
    uint32_t accent_color;
} app_ppt_render_t;

void app_ppt_state_init(app_ppt_state_t *st, uint32_t now_ms);

/* Advance all time-based state to now_ms (elapsed timer, expiry of
 * transient feedback / reset arm / arrow flash, pairing blink phase). */
void app_ppt_state_tick(app_ppt_state_t *st, uint32_t now_ms);

void app_ppt_state_set_link(app_ppt_state_t *st, app_ppt_link_t link);
void app_ppt_state_set_ble_failed(app_ppt_state_t *st, bool failed);
void app_ppt_state_set_battery(app_ppt_state_t *st, int soc);
void app_ppt_state_set_rssi(app_ppt_state_t *st, int rssi_dbm);

/* Handle one key press; returns the command the app layer must execute. */
app_ppt_cmd_t app_ppt_state_key(app_ppt_state_t *st, app_ppt_key_t key,
                                app_ppt_press_t ev, uint32_t now_ms);

/* HID command was dropped because the link was not ready. */
void app_ppt_state_note_bt_not_ready(app_ppt_state_t *st, uint32_t now_ms);

/* Derive the UI render model; pure (const state, uses st->last_ms). */
void app_ppt_state_render(const app_ppt_state_t *st, app_ppt_render_t *out);
