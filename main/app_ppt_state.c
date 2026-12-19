// main/app_ppt_state.c — pure presentation-remote state machine.
// See app_ppt_state.h for the module contract.
#include "app_ppt_state.h"

#include <string.h>

static bool time_reached(uint32_t now_ms, uint32_t deadline_ms) {
    return (int32_t)(now_ms - deadline_ms) >= 0;
}

static void set_transient(app_ppt_state_t *st, ui_fui_ppt_action_t action,
                          uint32_t now_ms, uint32_t duration_ms) {
    st->transient = action;
    st->transient_until_ms = now_ms + duration_ms;
}

static void expire(app_ppt_state_t *st, uint32_t now_ms) {
    if (st->reset_armed && time_reached(now_ms, st->reset_arm_until_ms)) {
        st->reset_armed = false;
        if (st->transient == UI_FUI_PPT_ACTION_RESET_ARM) {
            st->transient = UI_FUI_PPT_ACTION_READY;
        }
    }
    if (st->transient != UI_FUI_PPT_ACTION_READY &&
        time_reached(now_ms, st->transient_until_ms)) {
        st->transient = UI_FUI_PPT_ACTION_READY;
    }
    if (st->arrow_flash && time_reached(now_ms, st->arrow_until_ms)) {
        st->arrow_flash = false;
    }
}

void app_ppt_state_init(app_ppt_state_t *st, uint32_t now_ms) {
    if (!st) return;
    memset(st, 0, sizeof *st);
    st->last_ms = now_ms;
    st->link = APP_PPT_LINK_IDLE;
    st->transient = UI_FUI_PPT_ACTION_READY;
    st->blink_bright = true;
    st->blink_next_ms = now_ms + APP_PPT_BLINK_MS;
    st->rssi = APP_PPT_RSSI_INVALID;
    st->battery = -1;
    ppt_timer_init(&st->timer);
}

void app_ppt_state_tick(app_ppt_state_t *st, uint32_t now_ms) {
    if (!st) return;
    const uint32_t dt_ms = now_ms - st->last_ms;
    st->last_ms = now_ms;

    expire(st, now_ms);

    if (st->blink_next_ms == 0) {
        st->blink_next_ms = now_ms + APP_PPT_BLINK_MS;
    }
    while (time_reached(now_ms, st->blink_next_ms)) {
        st->blink_bright = !st->blink_bright;
        st->blink_next_ms += APP_PPT_BLINK_MS;
    }

    if (st->timer.running) {
        st->timer_ms += dt_ms;
        while (st->timer_ms >= 1000u) {
            st->timer_ms -= 1000u;
            ppt_timer_tick(&st->timer);
        }
    }
}

void app_ppt_state_set_link(app_ppt_state_t *st, app_ppt_link_t link) {
    if (!st) return;
    st->link = link;
    if (link == APP_PPT_LINK_CONNECTED) {
        /* The reset combo only makes sense while no host is connected; a
         * host that connects mid-window cancels the pending arm. */
        st->reset_armed = false;
        if (st->transient == UI_FUI_PPT_ACTION_RESET_ARM) {
            st->transient = UI_FUI_PPT_ACTION_READY;
        }
    }
}

void app_ppt_state_set_ble_failed(app_ppt_state_t *st, bool failed) {
    if (!st) return;
    st->ble_failed = failed;
}

void app_ppt_state_set_battery(app_ppt_state_t *st, int soc) {
    if (!st) return;
    if (soc < -1) soc = -1;
    if (soc > 100) soc = 100;
    st->battery = soc;
}

void app_ppt_state_set_rssi(app_ppt_state_t *st, int rssi_dbm) {
    if (!st) return;
    if (rssi_dbm < -128) rssi_dbm = -128;
    if (rssi_dbm > 127) rssi_dbm = 127;
    st->rssi = (int8_t)rssi_dbm;
}

void app_ppt_state_note_bt_not_ready(app_ppt_state_t *st, uint32_t now_ms) {
    if (!st || st->resetting) return;
    set_transient(st, UI_FUI_PPT_ACTION_BT_NOT_READY, now_ms,
                  APP_PPT_BT_NOT_READY_MS);
}

app_ppt_cmd_t app_ppt_state_key(app_ppt_state_t *st, app_ppt_key_t key,
                                app_ppt_press_t ev, uint32_t now_ms) {
    if (!st) return APP_PPT_CMD_NONE;
    expire(st, now_ms);
    if (st->resetting) return APP_PPT_CMD_NONE;

    const bool armed_before = st->reset_armed;
    const bool consumes_arm =
        (key == APP_PPT_KEY_DOWN && ev == APP_PPT_PRESS_LONG);
    if (!consumes_arm) {
        /* Any other key cancels the pending reset arm (spec §5). */
        st->reset_armed = false;
    }

    const bool connected = st->link == APP_PPT_LINK_CONNECTED;
    const bool advertising = st->link == APP_PPT_LINK_ADVERTISING;
    app_ppt_cmd_t cmd = APP_PPT_CMD_NONE;

    switch (key) {
    case APP_PPT_KEY_UP:
        if (ev == APP_PPT_PRESS_CLICK) {
            if (st->ble_failed) break;
            if (connected) {
                set_transient(st, UI_FUI_PPT_ACTION_PREV, now_ms,
                              APP_PPT_TRANSIENT_MS);
                st->arrow_flash = true;
                st->arrow_prev = true;
                st->arrow_until_ms = now_ms + APP_PPT_ARROW_MS;
                cmd = APP_PPT_CMD_PREV;
            } else {
                set_transient(st, advertising ? UI_FUI_PPT_ACTION_PAIRING
                                              : UI_FUI_PPT_ACTION_OK_TO_PAIR,
                              now_ms, APP_PPT_TRANSIENT_MS);
            }
        } else {
            if (!st->ble_failed) {
                st->reset_armed = true;
                st->reset_arm_until_ms = now_ms + APP_PPT_RESET_ARM_MS;
                set_transient(st, UI_FUI_PPT_ACTION_RESET_ARM, now_ms,
                              APP_PPT_TRANSIENT_MS);
            }
        }
        break;

    case APP_PPT_KEY_DOWN:
        if (ev == APP_PPT_PRESS_CLICK) {
            if (st->ble_failed) break;
            if (connected) {
                set_transient(st, UI_FUI_PPT_ACTION_NEXT, now_ms,
                              APP_PPT_TRANSIENT_MS);
                st->arrow_flash = true;
                st->arrow_prev = false;
                st->arrow_until_ms = now_ms + APP_PPT_ARROW_MS;
                cmd = APP_PPT_CMD_NEXT;
            } else {
                set_transient(st, advertising ? UI_FUI_PPT_ACTION_PAIRING
                                              : UI_FUI_PPT_ACTION_OK_TO_PAIR,
                              now_ms, APP_PPT_TRANSIENT_MS);
            }
        } else {
            if (armed_before && !st->ble_failed) {
                st->reset_armed = false;
                st->resetting = true;
                set_transient(st, UI_FUI_PPT_ACTION_RESETTING, now_ms,
                              APP_PPT_RESET_LATCH_MS);
                cmd = APP_PPT_CMD_RESET_BOND;
            }
        }
        break;

    case APP_PPT_KEY_OK:
        if (ev == APP_PPT_PRESS_CLICK) {
            if (connected) {
                if (!st->timer.running) {
                    ppt_timer_start(&st->timer);
                    st->timer_ms = 0;
                    /* The show starts now, not at the previous tick: rebase
                     * the tick accumulator so the interval since the last
                     * tick is not counted on top of the new timer. */
                    st->last_ms = now_ms;
                }
                set_transient(st, UI_FUI_PPT_ACTION_START, now_ms,
                              APP_PPT_TRANSIENT_MS);
                cmd = APP_PPT_CMD_START_SHOW;
            } else if (st->ble_failed) {
                set_transient(st, UI_FUI_PPT_ACTION_BLE_INIT_FAIL, now_ms,
                              APP_PPT_TRANSIENT_MS);
            } else {
                set_transient(st, UI_FUI_PPT_ACTION_PAIRING, now_ms,
                              APP_PPT_TRANSIENT_MS);
                cmd = APP_PPT_CMD_PAIR;
            }
        } else {
            if (connected) cmd = APP_PPT_CMD_EXIT_SHOW;
            ppt_timer_stop(&st->timer);
            st->timer_ms = 0;
            set_transient(st, UI_FUI_PPT_ACTION_EXIT, now_ms,
                          APP_PPT_TRANSIENT_MS);
        }
        break;

    default:
        break;
    }
    return cmd;
}

void app_ppt_state_render(const app_ppt_state_t *st, app_ppt_render_t *out) {
    if (!st || !out) return;
    memset(out, 0, sizeof *out);

    const bool connected = st->link == APP_PPT_LINK_CONNECTED;
    const bool advertising = st->link == APP_PPT_LINK_ADVERTISING;

    out->battery = st->battery;
    out->rssi = connected ? (int)st->rssi : APP_PPT_RSSI_INVALID;
    if (!ppt_timer_format(&st->timer, out->timer_text,
                          sizeof out->timer_text)) {
        out->timer_text[0] = '\0';
    }

    if (st->ble_failed) {
        out->state_text = "BLE ERROR";
        out->state_color = UI_FUI_PPT_RED;
        out->action = UI_FUI_PPT_ACTION_BLE_INIT_FAIL;
        out->link_text = "OFFLINE";
        out->link_color = UI_FUI_PPT_RED;
        out->hint = "RESTART DEVICE";
        out->blink_bright = true;
    } else if (st->resetting) {
        out->state_text = "RESET";
        out->state_color = UI_FUI_PPT_RED;
        out->action = UI_FUI_PPT_ACTION_RESETTING;
        out->link_text = "OFFLINE";
        out->link_color = UI_FUI_PPT_RED;
        out->hint = "DEVICE WILL RESTART";
        out->blink_bright = true;
    } else {
        if (st->reset_armed) {
            out->state_text = "HOLD DOWN";
            out->state_color = UI_FUI_PPT_AMBER;
        } else if (connected) {
            out->state_text = st->timer.running ? "LIVE" : "READY";
            out->state_color = st->timer.running ? UI_FUI_PPT_GREEN
                                                 : UI_FUI_PPT_TEAL;
        } else if (advertising) {
            out->state_text = "PAIRING";
            out->state_color = UI_FUI_PPT_MAGENTA;
        } else {
            out->state_text = "NO PAIR";
            out->state_color = UI_FUI_PPT_MUTED;
        }

        if (connected) {
            out->link_text = "CONNECTED";
            out->link_color = UI_FUI_PPT_TEAL;
        } else if (advertising) {
            out->link_text = "PAIRING";
            out->link_color = UI_FUI_PPT_MAGENTA;
        } else {
            out->link_text = "WAITING";
            out->link_color = UI_FUI_PPT_MUTED;
        }

        ui_fui_ppt_action_t action = st->transient;
        /* A "pairing" transient ends the moment the link comes up. */
        if (action == UI_FUI_PPT_ACTION_PAIRING && connected) {
            action = UI_FUI_PPT_ACTION_READY;
        }
        if (action == UI_FUI_PPT_ACTION_RESET_ARM && !st->reset_armed) {
            action = UI_FUI_PPT_ACTION_READY;
        }
        if (action == UI_FUI_PPT_ACTION_READY) {
            action = advertising ? UI_FUI_PPT_ACTION_PAIRING
                                 : UI_FUI_PPT_ACTION_READY;
        }
        out->action = action;

        out->hint = st->reset_armed ? "HOLD DOWN TO RESET BOND"
                   : connected ? "UP PREV | DOWN NEXT | OK START"
                   : advertising ? "SEARCH \"PPT-Remote\" ON PC"
                                 : "PRESS OK TO PAIR";
        out->blink_bright = (advertising && !connected && !st->reset_armed)
                            ? st->blink_bright : true;
    }

    /* Status strip: empty when there is no live link, a blinking magenta
     * third while advertising, and the quality colour/fill once connected. */
    if (!st->ble_failed && !st->resetting && connected) {
        const ui_fui_ppt_link_quality_t q =
            ui_fui_ppt_link_quality(out->rssi);
        out->accent_fill_px = ui_fui_ppt_accent_fill(240u, q);
        out->accent_color = (q == UI_FUI_PPT_LINK_NONE)
            ? UI_FUI_PPT_MUTED
            : ui_fui_ppt_link_quality_color(q);
    } else if (!st->ble_failed && !st->resetting && advertising) {
        out->accent_fill_px = ui_fui_ppt_accent_fill(
            240u, UI_FUI_PPT_LINK_WEAK);   /* one third: searching */
        out->accent_color = UI_FUI_PPT_MAGENTA;
    } else {
        out->accent_fill_px = 0u;
        out->accent_color = UI_FUI_PPT_MUTED;
    }

    out->arrow_prev_active = st->arrow_flash && st->arrow_prev;
    out->arrow_next_active = st->arrow_flash && !st->arrow_prev;
}
