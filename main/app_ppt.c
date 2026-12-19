// main/app_ppt.c — glue layer wiring BSP, BLE HID, slide timer, and FUI UI.
//
// Task model (single writer per piece of state):
//   - button callback (esp_timer task) only enqueues events into s_input_queue
//   - input_task is the sole writer of s_state (pure state machine module
//     app_ppt_state.c): it handles key events, polls battery/RSSI at a low
//     rate, mirrors the BLE link flags, advances the slide timer, and issues
//     HID commands (queued, non-blocking, into ble_hid's worker)
//   - the 200 ms LVGL timer runs in the LVGL task: it copies s_state under a
//     critical section, derives the render model and applies only what
//     actually changed to the widgets
//
// Lifecycle:
//   1. NVS init (erase-and-retry)
//   2. BSP i2c + battery (graceful fail) + display + LVGL + backlight
//   3. FUI UI creation + first render (before BLE init, so no stale text)
//   4. input task + button callback registration
//   5. BLE HID init; on failure latch ble_failed into the state (persistent
//      "BLE ERROR" screen state)
#include "app_ppt.h"

#include "app_ppt_state.h"
#include "ble_hid.h"
#include "bsp_battery.h"
#include "bsp_button.h"
#include "bsp_display.h"
#include "bsp_i2c.h"
#include "ppt_keys.h"
#include "ui_fui_ppt.h"

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "nvs_flash.h"
#include "lvgl.h"

#include <stdio.h>
#include <string.h>

static const char *TAG = "app_ppt";

#define INPUT_QUEUE_DEPTH   16
#define INPUT_POLL_MS       100
#define RENDER_PERIOD_MS    200
#define BATTERY_POLL_MS     5000
#define RSSI_POLL_MS        1500

_Static_assert((int)BSP_BTN_UP == (int)APP_PPT_KEY_UP &&
               (int)BSP_BTN_DOWN == (int)APP_PPT_KEY_DOWN &&
               (int)BSP_BTN_OK == (int)APP_PPT_KEY_OK,
               "BSP button order must match app_ppt_key_t");

typedef struct {
    uint8_t btn;
    uint8_t ev;
} input_event_t;

static ui_fui_ppt_t *s_ui = NULL;
static lv_timer_t   *s_status_timer = NULL;
static QueueHandle_t s_input_queue = NULL;
static TaskHandle_t  s_input_task = NULL;

static app_ppt_state_t s_state;
static portMUX_TYPE s_state_mux = portMUX_INITIALIZER_UNLOCKED;

/* Last values pushed to the widgets; lets render_apply() skip no-op LVGL
 * writes (labels, colours, opacity) so idle ticks do not redraw. */
typedef struct {
    const char *state_text;
    uint32_t state_color;
    int action;
    const char *link_text;
    uint32_t link_color;
    const char *hint;
    int blink;
    int arrows;          /* bit 0 = prev active, bit 1 = next active */
    int battery;
    int rssi;
    char timer_text[16];
    int accent_fill;
    uint32_t accent_color;
} render_cache_t;

static render_cache_t s_cache = {
    .action = -1,
    .blink = -1,
    .battery = -999,
    .rssi = 999,
    .accent_fill = -1,
};

static uint32_t now_ms(void) {
    return (uint32_t)(xTaskGetTickCount() * portTICK_PERIOD_MS);
}

/* ============================================================ */
/* Render (runs in the LVGL task, or under bsp_lvgl_lock)       */
/* ============================================================ */

static void render_apply(const app_ppt_render_t *r) {
    if (!s_ui) return;

    if (r->state_text != s_cache.state_text ||
        r->state_color != s_cache.state_color) {
        s_cache.state_text = r->state_text;
        s_cache.state_color = r->state_color;
        ui_fui_ppt_set_state(s_ui, r->state_text, r->state_color);
    }
    if ((int)r->action != s_cache.action) {
        s_cache.action = (int)r->action;
        ui_fui_ppt_set_action(s_ui, r->action);
    }
    if (r->link_text != s_cache.link_text ||
        r->link_color != s_cache.link_color) {
        s_cache.link_text = r->link_text;
        s_cache.link_color = r->link_color;
        ui_fui_ppt_set_link(s_ui, r->link_text, r->link_color);
    }
    if (strcmp(r->timer_text, s_cache.timer_text) != 0) {
        snprintf(s_cache.timer_text, sizeof s_cache.timer_text, "%s",
                 r->timer_text);
        ui_fui_ppt_set_timer(s_ui, r->timer_text);
    }
    if (r->battery != s_cache.battery) {
        s_cache.battery = r->battery;
        ui_fui_ppt_set_battery(s_ui, r->battery);
    }
    if (r->rssi != s_cache.rssi) {
        s_cache.rssi = r->rssi;
        ui_fui_ppt_set_rssi(s_ui, r->rssi);
    }
    if ((int)r->accent_fill_px != s_cache.accent_fill ||
        r->accent_color != s_cache.accent_color) {
        s_cache.accent_fill = (int)r->accent_fill_px;
        s_cache.accent_color = r->accent_color;
        ui_fui_ppt_set_accent(s_ui, r->accent_fill_px, r->accent_color);
    }
    if (r->hint != s_cache.hint) {
        s_cache.hint = r->hint;
        ui_fui_ppt_set_hint(s_ui, r->hint);
    }
    const int blink = r->blink_bright ? 1 : 0;
    if (blink != s_cache.blink) {
        s_cache.blink = blink;
        ui_fui_ppt_set_pairing_blink(s_ui, r->blink_bright);
    }
    const int arrows = (r->arrow_prev_active ? 1 : 0) |
                       (r->arrow_next_active ? 2 : 0);
    if (arrows != s_cache.arrows) {
        if ((arrows & 1) != (s_cache.arrows & 1)) {
            ui_fui_ppt_set_arrow(s_ui, true, (arrows & 1) != 0);
        }
        if ((arrows & 2) != (s_cache.arrows & 2)) {
            ui_fui_ppt_set_arrow(s_ui, false, (arrows & 2) != 0);
        }
        s_cache.arrows = arrows;
    }
}

/* LVGL timer callback: runs inside the LVGL task, so the ui_fui_ppt_* calls
 * below need no lock. Only the state copy takes the critical section. */
static void status_tick(lv_timer_t *t) {
    (void)t;
    if (!s_ui) return;
    app_ppt_state_t snap;
    taskENTER_CRITICAL(&s_state_mux);
    snap = s_state;
    taskEXIT_CRITICAL(&s_state_mux);

    app_ppt_render_t r;
    app_ppt_state_render(&snap, &r);
    render_apply(&r);
}

/* ============================================================ */
/* Input task: sole writer of s_state                            */
/* ============================================================ */

static void execute_cmd(app_ppt_cmd_t cmd) {
    switch (cmd) {
    case APP_PPT_CMD_PREV:
        ble_hid_key_press(HID_KEY_LEFT_ARROW);
        break;
    case APP_PPT_CMD_NEXT:
        ble_hid_key_press(HID_KEY_RIGHT_ARROW);
        break;
    case APP_PPT_CMD_START_SHOW:
        ble_hid_press_start_slideshow();
        break;
    case APP_PPT_CMD_EXIT_SHOW:
        ble_hid_key_press(HID_KEY_ESCAPE);
        break;
    case APP_PPT_CMD_PAIR:
        if (!ble_hid_start_pairing()) {
            taskENTER_CRITICAL(&s_state_mux);
            app_ppt_state_note_bt_not_ready(&s_state, now_ms());
            taskEXIT_CRITICAL(&s_state_mux);
        }
        break;
    case APP_PPT_CMD_RESET_BOND:
        ble_hid_reset_bonding();
        break;
    case APP_PPT_CMD_NONE:
    default:
        break;
    }
}

static void handle_key(const input_event_t *e) {
    const app_ppt_key_t key = (app_ppt_key_t)e->btn;
    const app_ppt_press_t press = (e->ev == (uint8_t)BSP_BTN_LONG)
        ? APP_PPT_PRESS_LONG : APP_PPT_PRESS_CLICK;
    const uint32_t t = now_ms();

    taskENTER_CRITICAL(&s_state_mux);
    const app_ppt_cmd_t cmd = app_ppt_state_key(&s_state, key, press, t);
    taskEXIT_CRITICAL(&s_state_mux);

    execute_cmd(cmd);
}

static void input_task(void *arg) {
    (void)arg;
    uint32_t next_battery_ms = 0;
    uint32_t next_rssi_ms = 0;

    for (;;) {
        input_event_t e;
        if (xQueueReceive(s_input_queue, &e,
                          pdMS_TO_TICKS(INPUT_POLL_MS)) == pdTRUE) {
            handle_key(&e);
        }

        const uint32_t t = now_ms();
        const bool connected = ble_hid_is_connected();
        const bool advertising = ble_hid_is_advertising();
        const app_ppt_link_t link = connected ? APP_PPT_LINK_CONNECTED
                                    : advertising ? APP_PPT_LINK_ADVERTISING
                                                  : APP_PPT_LINK_IDLE;

        /* Battery: slow poll (I2C read), cached in state. */
        int soc = -2;
        if ((int32_t)(t - next_battery_ms) >= 0) {
            soc = bsp_battery_soc();
            next_battery_ms = t + BATTERY_POLL_MS;
        }

        /* RSSI: only while connected, and slower than the tick rate. */
        bool have_rssi = false;
        int rssi_sample = APP_PPT_RSSI_INVALID;
        if (connected && (int32_t)(t - next_rssi_ms) >= 0) {
            int8_t sample = 0;
            rssi_sample = ble_hid_poll_rssi(&sample)
                ? (int)sample : APP_PPT_RSSI_INVALID;
            have_rssi = true;
            next_rssi_ms = t + RSSI_POLL_MS;
        }

        taskENTER_CRITICAL(&s_state_mux);
        app_ppt_state_set_link(&s_state, link);
        if (!connected) {
            app_ppt_state_set_rssi(&s_state, APP_PPT_RSSI_INVALID);
        } else if (have_rssi) {
            app_ppt_state_set_rssi(&s_state, rssi_sample);
        }
        if (soc != -2) {
            app_ppt_state_set_battery(&s_state, soc);
        }
        app_ppt_state_tick(&s_state, t);
        taskEXIT_CRITICAL(&s_state_mux);
    }
}

/* Button callback: runs on the shared esp_timer task. Enqueue only. */
static void on_key(bsp_btn_t btn, bsp_btn_ev_t ev, void *user) {
    (void)user;
    /* iot_button merges two quick taps into BSP_BTN_DOUBLE and does not emit
     * SINGLE_CLICK for them (see docs/reference/shinku-chen/
     * three-key-reader-interaction.md). Dropping DOUBLE makes rapid
     * next/prev taps vanish, so a double click is just a click here. */
    if (ev == BSP_BTN_DOUBLE) ev = BSP_BTN_CLICK;
    if (ev != BSP_BTN_CLICK && ev != BSP_BTN_LONG) return;
    if (!s_input_queue) return;
    const input_event_t e = { .btn = (uint8_t)btn, .ev = (uint8_t)ev };
    (void)xQueueSend(s_input_queue, &e, 0);
}

/* ============================================================ */
/* Entry                                                         */
/* ============================================================ */

void app_main_ppt(void) {
    ESP_LOGI(TAG, "AI Passport PPT controller (FUI edition)");

    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES ||
        err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(err);

    app_ppt_state_init(&s_state, now_ms());

    bsp_i2c_init();
    bsp_i2c_scan();
    (void)bsp_battery_init(); /* graceful fail: battery shows "--%" */

    if (bsp_display_init() != ESP_OK || !bsp_lvgl_init()) {
        ESP_LOGE(TAG, "display/LVGL init failed");
        return;
    }
    bsp_display_backlight(100);

    if (bsp_lvgl_lock(1000)) {
        s_ui = ui_fui_ppt_create();
        if (s_ui) {
            app_ppt_render_t r;
            app_ppt_state_render(&s_state, &r);
            render_apply(&r);   /* paint truthful idle UI before BLE init */
            s_status_timer = lv_timer_create(status_tick,
                                             RENDER_PERIOD_MS, NULL);
        }
        bsp_lvgl_unlock();
    }
    if (!s_ui) {
        ESP_LOGE(TAG, "ui_fui_ppt_create failed");
        return;
    }

    s_input_queue = xQueueCreate(INPUT_QUEUE_DEPTH, sizeof(input_event_t));
    if (!s_input_queue) {
        ESP_LOGE(TAG, "input queue alloc failed");
        return;
    }
    if (xTaskCreate(input_task, "ppt_input", 3072, NULL, 6,
                    &s_input_task) != pdPASS) {
        ESP_LOGE(TAG, "input task create failed");
        return;
    }

    if (bsp_button_init(on_key, NULL) != ESP_OK) {
        ESP_LOGE(TAG, "button init failed");
        return;
    }

    err = ble_hid_init();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "BLE HID init failed: %s", esp_err_to_name(err));
        taskENTER_CRITICAL(&s_state_mux);
        app_ppt_state_set_ble_failed(&s_state, true);
        app_ppt_state_tick(&s_state, now_ms());
        taskEXIT_CRITICAL(&s_state_mux);
    } else {
        ESP_LOGI(TAG, "ready: press OK to advertise as 'PPT-Remote'");
    }
}
