// tests/test_app_ppt_state.c — host tests for the pure presentation-remote
// state machine (main/app_ppt_state.c). Fake timestamps, no ESP-IDF/LVGL.
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "../main/app_ppt_state.h"

static app_ppt_render_t render_of(const app_ppt_state_t *st) {
    app_ppt_render_t r;
    app_ppt_state_render(st, &r);
    return r;
}

static void assert_text(const char *got, const char *want) {
    if (strcmp(got, want) != 0) {
        fprintf(stderr, "expected '%s', got '%s'\n", want, got);
        assert(0);
    }
}

static void step(app_ppt_state_t *st, uint32_t now_ms) {
    app_ppt_state_tick(st, now_ms);
}

int main(void) {
    app_ppt_state_t st;
    app_ppt_render_t r;

    /* ---- initial idle state ---- */
    app_ppt_state_init(&st, 1000);
    r = render_of(&st);
    assert_text(r.state_text, "NO PAIR");
    assert(r.state_color == UI_FUI_PPT_MUTED);
    assert(r.action == UI_FUI_PPT_ACTION_READY);
    assert_text(r.link_text, "WAITING");
    assert(r.link_color == UI_FUI_PPT_MUTED);
    assert_text(r.hint, "PRESS OK TO PAIR");
    assert_text(r.timer_text, "00:00");
    assert(r.battery == -1);
    assert(ui_fui_ppt_link_quality(r.rssi) == UI_FUI_PPT_LINK_NONE);
    assert(r.accent_fill_px == 0u);             /* strip empty while idle */
    assert(r.accent_color == UI_FUI_PPT_MUTED);
    assert(!r.arrow_prev_active && !r.arrow_next_active);
    assert(r.blink_bright);

    /* ---- OK in idle requests pairing and shows SEARCHING ---- */
    assert(app_ppt_state_key(&st, APP_PPT_KEY_OK, APP_PPT_PRESS_CLICK, 1100)
           == APP_PPT_CMD_PAIR);
    r = render_of(&st);
    assert(r.action == UI_FUI_PPT_ACTION_PAIRING);
    assert_text(ui_fui_ppt_action_text(r.action), "SEARCHING");
    assert_text(r.state_text, "NO PAIR"); /* advertising not confirmed yet */

    /* advertising confirmed: state word becomes PAIRING and the link row
     * blinks with the 500 ms phase */
    app_ppt_state_set_link(&st, APP_PPT_LINK_ADVERTISING);
    r = render_of(&st);
    assert_text(r.state_text, "PAIRING");
    assert(r.state_color == UI_FUI_PPT_MAGENTA);
    assert_text(r.link_text, "PAIRING");
    assert_text(r.hint, "SEARCH \"PPT-Remote\" ON PC");
    assert(r.action == UI_FUI_PPT_ACTION_PAIRING);
    assert(r.accent_fill_px == 80u);            /* one third, searching */
    assert(r.accent_color == UI_FUI_PPT_MAGENTA);
    bool blink0 = r.blink_bright;
    step(&st, 1600); /* +500 ms */
    r = render_of(&st);
    assert(r.blink_bright != blink0);
    step(&st, 2100);
    r = render_of(&st);
    assert(r.blink_bright == blink0);

    /* the transient expires but the phase keeps SEARCHING while live */
    step(&st, 6000);
    r = render_of(&st);
    assert(r.action == UI_FUI_PPT_ACTION_PAIRING);
    /* UP/DOWN while advertising never emit a HID command */
    assert(app_ppt_state_key(&st, APP_PPT_KEY_UP, APP_PPT_PRESS_CLICK, 6100)
           == APP_PPT_CMD_NONE);
    r = render_of(&st);
    assert(r.action == UI_FUI_PPT_ACTION_PAIRING);

    /* ---- link comes up: pairing transient ends immediately ---- */
    assert(app_ppt_state_key(&st, APP_PPT_KEY_OK, APP_PPT_PRESS_CLICK, 6200)
           == APP_PPT_CMD_PAIR); /* shows transient PAIRING */
    app_ppt_state_set_link(&st, APP_PPT_LINK_CONNECTED);
    r = render_of(&st);
    assert_text(r.state_text, "READY");
    assert(r.state_color == UI_FUI_PPT_TEAL);
    assert_text(r.link_text, "CONNECTED");
    assert(r.link_color == UI_FUI_PPT_TEAL);
    assert(r.action == UI_FUI_PPT_ACTION_READY);
    assert_text(r.hint, "UP PREV | DOWN NEXT | OK START");
    assert(r.blink_bright);
    assert(r.accent_fill_px == 0u);             /* no RSSI sample yet */

    /* ---- prev / next: command, action feedback, arrow flash ---- */
    assert(app_ppt_state_key(&st, APP_PPT_KEY_UP, APP_PPT_PRESS_CLICK, 7000)
           == APP_PPT_CMD_PREV);
    r = render_of(&st);
    assert(r.action == UI_FUI_PPT_ACTION_PREV);
    assert(r.arrow_prev_active && !r.arrow_next_active);
    step(&st, 7500);
    r = render_of(&st);
    assert(r.arrow_prev_active);   /* 800 ms flash still on */
    assert(r.action == UI_FUI_PPT_ACTION_PREV);
    step(&st, 7900);
    r = render_of(&st);
    assert(!r.arrow_prev_active);  /* expired */
    assert(r.action == UI_FUI_PPT_ACTION_PREV); /* transient still on */
    step(&st, 11500);
    r = render_of(&st);
    assert(r.action == UI_FUI_PPT_ACTION_READY); /* transient expired */

    assert(app_ppt_state_key(&st, APP_PPT_KEY_DOWN, APP_PPT_PRESS_CLICK, 12000)
           == APP_PPT_CMD_NEXT);
    r = render_of(&st);
    assert(r.action == UI_FUI_PPT_ACTION_NEXT);
    assert(r.arrow_next_active && !r.arrow_prev_active);

    /* ---- RSSI / battery reach the render model ---- */
    app_ppt_state_set_rssi(&st, -60);
    app_ppt_state_set_battery(&st, 80);
    r = render_of(&st);
    assert(r.rssi == -60);
    assert(ui_fui_ppt_link_quality(r.rssi) == UI_FUI_PPT_LINK_MEDIUM);
    assert(r.accent_fill_px == 160u);           /* two thirds */
    assert(r.accent_color == UI_FUI_PPT_AMBER);
    app_ppt_state_set_rssi(&st, -40);
    r = render_of(&st);
    assert(r.accent_fill_px == 240u);           /* full bar, strong */
    assert(r.accent_color == UI_FUI_PPT_TEAL);
    app_ppt_state_set_rssi(&st, -90);
    r = render_of(&st);
    assert(r.accent_fill_px == 80u);            /* one third, weak */
    assert(r.accent_color == UI_FUI_PPT_RED);
    app_ppt_state_set_rssi(&st, -60);
    r = render_of(&st);
    assert(r.accent_fill_px == 160u);
    assert(r.battery == 80);
    app_ppt_state_set_battery(&st, 200);
    r = render_of(&st);
    assert(r.battery == 100);
    app_ppt_state_set_battery(&st, -5);
    r = render_of(&st);
    assert(r.battery == -1);

    /* ---- OK starts the show and the timer runs at 1 Hz ---- */
    uint32_t t = 13000;
    assert(app_ppt_state_key(&st, APP_PPT_KEY_OK, APP_PPT_PRESS_CLICK, t)
           == APP_PPT_CMD_START_SHOW);
    r = render_of(&st);
    assert(r.action == UI_FUI_PPT_ACTION_START);
    assert_text(r.state_text, "LIVE");
    assert(r.state_color == UI_FUI_PPT_GREEN);
    assert_text(r.timer_text, "00:00");
    step(&st, t + 999);
    assert_text(render_of(&st).timer_text, "00:00");
    step(&st, t + 1000);
    assert_text(render_of(&st).timer_text, "00:01");
    step(&st, t + 4000);
    assert_text(render_of(&st).timer_text, "00:04");

    /* a second OK click keeps the running timer (no reset) */
    assert(app_ppt_state_key(&st, APP_PPT_KEY_OK, APP_PPT_PRESS_CLICK,
                             t + 4500) == APP_PPT_CMD_START_SHOW);
    step(&st, t + 5000);
    assert_text(render_of(&st).timer_text, "00:05");

    /* ---- OK long exits: Escape command, timer stops and resets ---- */
    assert(app_ppt_state_key(&st, APP_PPT_KEY_OK, APP_PPT_PRESS_LONG, t + 6000)
           == APP_PPT_CMD_EXIT_SHOW);
    r = render_of(&st);
    assert(r.action == UI_FUI_PPT_ACTION_EXIT);
    assert_text(r.state_text, "READY");
    assert_text(r.timer_text, "00:00");
    step(&st, t + 9000);
    assert_text(render_of(&st).timer_text, "00:00"); /* not running */

    /* ---- reset combo: UP long arms for 3 s, DOWN long consumes ---- */
    assert(app_ppt_state_key(&st, APP_PPT_KEY_UP, APP_PPT_PRESS_LONG, 20000)
           == APP_PPT_CMD_NONE);
    r = render_of(&st);
    assert(st.reset_armed);
    assert_text(r.state_text, "HOLD DOWN");
    assert(r.state_color == UI_FUI_PPT_AMBER);
    assert(r.action == UI_FUI_PPT_ACTION_RESET_ARM);
    assert_text(r.hint, "HOLD DOWN TO RESET BOND");

    /* any other key cancels the arm */
    assert(app_ppt_state_key(&st, APP_PPT_KEY_DOWN, APP_PPT_PRESS_CLICK, 20500)
           == APP_PPT_CMD_NEXT);
    assert(!st.reset_armed);
    assert(app_ppt_state_key(&st, APP_PPT_KEY_DOWN, APP_PPT_PRESS_LONG, 21000)
           == APP_PPT_CMD_NONE);
    assert(!st.resetting);

    /* arm expires after 3 s */
    assert(app_ppt_state_key(&st, APP_PPT_KEY_UP, APP_PPT_PRESS_LONG, 22000)
           == APP_PPT_CMD_NONE);
    assert(st.reset_armed);
    step(&st, 25100);
    assert(!st.reset_armed);
    assert(render_of(&st).action == UI_FUI_PPT_ACTION_READY);
    assert_text(render_of(&st).hint, "UP PREV | DOWN NEXT | OK START");
    assert(app_ppt_state_key(&st, APP_PPT_KEY_DOWN, APP_PPT_PRESS_LONG, 25200)
           == APP_PPT_CMD_NONE);
    assert(!st.resetting);

    /* arm + DOWN long within the window triggers reset and latches */
    assert(app_ppt_state_key(&st, APP_PPT_KEY_UP, APP_PPT_PRESS_LONG, 30000)
           == APP_PPT_CMD_NONE);
    assert(app_ppt_state_key(&st, APP_PPT_KEY_DOWN, APP_PPT_PRESS_LONG, 31500)
           == APP_PPT_CMD_RESET_BOND);
    r = render_of(&st);
    assert(st.resetting);
    assert(r.action == UI_FUI_PPT_ACTION_RESETTING);
    assert_text(r.state_text, "RESET");
    assert(r.state_color == UI_FUI_PPT_RED);
    assert_text(r.hint, "DEVICE WILL RESTART");
    /* latched: no further commands, no state churn */
    assert(app_ppt_state_key(&st, APP_PPT_KEY_OK, APP_PPT_PRESS_CLICK, 32000)
           == APP_PPT_CMD_NONE);
    assert(app_ppt_state_key(&st, APP_PPT_KEY_UP, APP_PPT_PRESS_CLICK, 32100)
           == APP_PPT_CMD_NONE);
    step(&st, 35000);
    assert(render_of(&st).action == UI_FUI_PPT_ACTION_RESETTING);

    /* ---- BLE init failure is sticky and overrides every action ---- */
    app_ppt_state_init(&st, 100);
    app_ppt_state_set_ble_failed(&st, true);
    r = render_of(&st);
    assert_text(r.state_text, "BLE ERROR");
    assert(r.state_color == UI_FUI_PPT_RED);
    assert_text(r.link_text, "OFFLINE");
    assert(r.link_color == UI_FUI_PPT_RED);
    assert(r.action == UI_FUI_PPT_ACTION_BLE_INIT_FAIL);
    assert_text(r.hint, "RESTART DEVICE");
    assert(app_ppt_state_key(&st, APP_PPT_KEY_UP, APP_PPT_PRESS_CLICK, 200)
           == APP_PPT_CMD_NONE);
    assert(app_ppt_state_key(&st, APP_PPT_KEY_DOWN, APP_PPT_PRESS_CLICK, 300)
           == APP_PPT_CMD_NONE);
    assert(app_ppt_state_key(&st, APP_PPT_KEY_OK, APP_PPT_PRESS_CLICK, 400)
           == APP_PPT_CMD_NONE);
    assert(app_ppt_state_key(&st, APP_PPT_KEY_UP, APP_PPT_PRESS_LONG, 500)
           == APP_PPT_CMD_NONE);
    assert(!st.reset_armed);
    assert(render_of(&st).action == UI_FUI_PPT_ACTION_BLE_INIT_FAIL);

    /* ---- BT NOT READY notice lasts 1.5 s ---- */
    app_ppt_state_init(&st, 0);
    app_ppt_state_note_bt_not_ready(&st, 1000);
    r = render_of(&st);
    assert(r.action == UI_FUI_PPT_ACTION_BT_NOT_READY);
    step(&st, 2499);
    assert(render_of(&st).action == UI_FUI_PPT_ACTION_BT_NOT_READY);
    step(&st, 2500);
    assert(render_of(&st).action == UI_FUI_PPT_ACTION_READY);

    /* ---- disconnect clears the link-quality sample ---- */
    app_ppt_state_init(&st, 0);
    app_ppt_state_set_link(&st, APP_PPT_LINK_CONNECTED);
    app_ppt_state_set_rssi(&st, -50);
    assert(render_of(&st).rssi == -50);
    app_ppt_state_set_link(&st, APP_PPT_LINK_IDLE);
    r = render_of(&st);
    assert(ui_fui_ppt_link_quality(r.rssi) == UI_FUI_PPT_LINK_NONE);
    assert_text(r.state_text, "NO PAIR");
    assert_text(r.hint, "PRESS OK TO PAIR");

    /* ---- connecting cancels a pending reset arm ---- */
    app_ppt_state_init(&st, 0);
    assert(app_ppt_state_key(&st, APP_PPT_KEY_UP, APP_PPT_PRESS_LONG, 100)
           == APP_PPT_CMD_NONE);
    assert(st.reset_armed);
    app_ppt_state_set_link(&st, APP_PPT_LINK_CONNECTED);
    assert(!st.reset_armed);
    assert(render_of(&st).action == UI_FUI_PPT_ACTION_READY);

    printf("test_app_ppt_state: PASS\n");
    return 0;
}
