// main/ble_hid.c — BLE HID Keyboard（ESP-IDF esp_hid 官方组件实现）
//
// 实现方式：使用 ESP-IDF 官方 esp_hid 组件 + Bluedroid 协议栈，
// 1:1 参考官方示例 examples/bluetooth/esp_hid_device（IDF 5.5+）。
//
// 演进历史（详见 docs/development-log.md）：
//   v1 手写 NimBLE GATT   → Windows 不识别为键盘，失败
//   v2 旧版 esp_hidd_prf  → IDF 5.5 已移除该 API，编译失败
//   v3 esp_hid 官方组件   → 当前方案
//
// 组件自动构建完整 HID GATT 服务（Report Map/协议模式/加密权限），
// 只需调用 esp_hidd_dev_input_set 发送 8 字节键盘报告。
//
// BSP-style 适配：
//   - HID Usage ID 与修饰键位图统一来自 main/ppt_keys.h。
//   - 删除任何对 bsp_battery 的引用；BLE 驱动不感知电池状态。
//   - Bluedroid 是强依赖：CONFIG_BT_BLUEDROID_ENABLED 必须为 y，
//     编译期通过 #if / _Static_assert 双重把关。
//   - 所有击键都通过内部 worker 任务串行执行：击键的按下/释放需要 vTaskDelay，
//     调用方（按键任务 / UI 任务）必须立即返回，不能阻塞在 BLE 发送上。
//
// 任务模型：
//   - 调用线程 → s_op_queue（非阻塞）→ worker 任务 → esp_hidd_dev_input_set
//   - 协议栈回调（Bluedroid 任务）只更新 volatile 状态标志，不做阻塞操作。

#include "sdkconfig.h"

#if CONFIG_BT_BLUEDROID_ENABLED
_Static_assert(CONFIG_BT_BLUEDROID_ENABLED, "PPT controller requires Bluedroid");

#include "ble_hid.h"
#include "ppt_keys.h"

#include "esp_log.h"
#include "esp_mac.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "esp_bt.h"
#include "esp_bt_main.h"
#include "esp_gap_ble_api.h"
#include "esp_gatts_api.h"
#include "esp_hidd.h"
#include "esp_hidd_gatts.h"
#include "esp_hid_common.h"
#include "nvs_flash.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *TAG = "ble_hid";

#define DEVICE_NAME             "PPT-Remote"
#define HID_KEYBOARD_REPORT_ID  1

// 击键时序（macOS 对组合键的按住时长/间隔要求比 Windows 宽松得多，
// 按住太短会被 macOS 丢弃；加大到 120ms/200ms 保证双平台可靠）
#define KEY_HOLD_MS             120   // 按下保持时长（含组合键）
#define KEY_COMBO_GAP_MS        200   // 连续组合键之间的间隔
#define RESET_VISIBLE_MS        350   // 重启前留给 UI 显示 RESETTING 的时间

// 击键请求队列深度：正常操作每次只排队一个击键，深度 8 足够吸收连按。
#define OP_QUEUE_DEPTH          8

// ================================================================
// 键盘 Report Map (Report ID = 1)
// 输入报告 8 字节: [modifier][reserved][key0..key5]
// 输出报告 1 字节: LED 状态 (NumLock/CapsLock...)
// ================================================================
static const unsigned char s_keyboard_report_map[] = {
    0x05, 0x01,        // Usage Page (Generic Desktop Ctrls)
    0x09, 0x06,        // Usage (Keyboard)
    0xA1, 0x01,        // Collection (Application)
    0x85, HID_KEYBOARD_REPORT_ID, //   Report ID (1)
    0x05, 0x07,        //   Usage Page (Kbrd/Keypad)
    0x19, 0xE0,        //   Usage Minimum (0xE0)
    0x29, 0xE7,        //   Usage Maximum (0xE7)
    0x15, 0x00,        //   Logical Minimum (0)
    0x25, 0x01,        //   Logical Maximum (1)
    0x75, 0x01,        //   Report Size (1)
    0x95, 0x08,        //   Report Count (8)
    0x81, 0x02,        //   Input (Data,Var,Abs)          ← modifier 字节
    0x95, 0x01,        //   Report Count (1)
    0x75, 0x08,        //   Report Size (8)
    0x81, 0x01,        //   Input (Const)                 ← reserved 字节
    0x95, 0x05,        //   Report Count (5)
    0x75, 0x01,        //   Report Size (1)
    0x05, 0x08,        //   Usage Page (LEDs)
    0x19, 0x01,        //   Usage Minimum (Num Lock)
    0x29, 0x05,        //   Usage Maximum (Kana)
    0x91, 0x02,        //   Output (Data,Var,Abs)         ← LED 报告
    0x95, 0x01,        //   Report Count (1)
    0x75, 0x03,        //   Report Size (3)
    0x91, 0x01,        //   Output (Const)                ← LED 填充位
    0x95, 0x06,        //   Report Count (6)
    0x75, 0x08,        //   Report Size (8)
    0x15, 0x00,        //   Logical Minimum (0)
    0x25, 0x65,        //   Logical Maximum (101)
    0x05, 0x07,        //   Usage Page (Kbrd/Keypad)
    0x19, 0x00,        //   Usage Minimum (0x00)
    0x29, 0x65,        //   Usage Maximum (0x65)
    0x81, 0x00,        //   Input (Data,Array)            ← 6 个按键槽
    0xC0,              // End Collection
};

static esp_hid_raw_report_map_t s_report_maps[] = {
    {
        .data = s_keyboard_report_map,
        .len = sizeof(s_keyboard_report_map),
    },
};

// 序列号从芯片 MAC 派生，保证每台设备的 HID 标识不同；主机按序列号区分
// 已配对设备，固定字符串会让多台遥控器在主机上互相覆盖。
static char s_serial[24];

static esp_hid_device_config_t s_hid_config = {
    .vendor_id          = 0x16C0,
    .product_id         = 0x05DF,
    .version            = 0x0100,
    .device_name        = DEVICE_NAME,
    .manufacturer_name  = "FoloToy",
    .serial_number      = s_serial,
    .report_maps        = s_report_maps,
    .report_maps_len    = 1,
};

// ================================================================
// 外部可见状态（由协议栈回调写，其它任务读）
// ================================================================
static volatile bool s_connected = false;   // HID 层已连接
static volatile bool s_auth_ok = false;     // 配对认证完成（Windows 要求加密）
static esp_bd_addr_t s_peer_bda;
static volatile bool s_peer_valid = false;
static volatile int8_t s_rssi = 127; /* 127 = no sample yet (BT spec value) */
static volatile bool s_adv_data_ready = false; /* ADV_DATA_SET_COMPLETE seen */
static volatile bool s_hidd_started = false;   /* ESP_HIDD_START_EVENT seen */
static volatile bool s_adv_pending = false;    /* pairing requested, waiting */
static volatile bool s_adv_active = false;     /* ADV_START_COMPLETE success */

// ================================================================
// 串行化击键的 worker 任务
// ================================================================
typedef enum {
    HID_OP_KEY = 0,          // 单键（可带修饰键）
    HID_OP_SLIDESHOW,        // 跨平台"开始放映"序列
    HID_OP_RESET_BONDING,    // 清绑定并重启
} hid_op_kind_t;

typedef struct {
    uint8_t kind;
    uint8_t modifier;
    uint8_t keycode;
} hid_op_t;

static QueueHandle_t s_op_queue = NULL;
static TaskHandle_t  s_op_task = NULL;
static esp_hidd_dev_t *s_hid_dev = NULL;

static void ble_hid_try_start_adv(void);
static void ble_hid_worker(void *arg);

// ================================================================
// BLE GAP 事件（配对认证 / 广播）
// ================================================================
static void ble_gap_event_handler(esp_gap_ble_cb_event_t event, esp_ble_gap_cb_param_t *param)
{
    switch (event) {
    case ESP_GAP_BLE_ADV_DATA_SET_COMPLETE_EVT:
        s_adv_data_ready = true;
        ble_hid_try_start_adv();
        break;

    case ESP_GAP_BLE_ADV_START_COMPLETE_EVT:
        // s_adv_active 只反映控制器真实状态：API 返回 OK 仅代表命令入队
        s_adv_active = (param->adv_start_cmpl.status == ESP_BT_STATUS_SUCCESS);
        if (!s_adv_active) {
            ESP_LOGW(TAG, "adv start failed: 0x%x", param->adv_start_cmpl.status);
        }
        break;

    case ESP_GAP_BLE_ADV_STOP_COMPLETE_EVT:
        s_adv_active = false;
        break;

    case ESP_GAP_BLE_AUTH_CMPL_EVT:
        if (!param->ble_security.auth_cmpl.success) {
            // 认证失败 HID 将无法工作
            ESP_LOGE(TAG, "BLE AUTH ERROR: 0x%x", param->ble_security.auth_cmpl.fail_reason);
            s_auth_ok = false;
            /* A failed or cancelled pairing leaves a connected-but-
             * unauthenticated link: HID never becomes usable, yet the
             * controller is no longer advertising (HID CONNECT cleared
             * s_adv_pending), so the device sits at WAITING until reboot.
             * Drop the link and keep the pairing intent so the HID
             * disconnect event restarts advertising. */
            s_adv_pending = true;
            if (s_connected) {
                esp_ble_gap_disconnect(param->ble_security.auth_cmpl.bd_addr);
            } else {
                ble_hid_try_start_adv();
            }
        } else {
            ESP_LOGI(TAG, "BLE AUTH SUCCESS");
            s_auth_ok = true;
            memcpy(s_peer_bda, param->ble_security.auth_cmpl.bd_addr, sizeof(esp_bd_addr_t));
            s_peer_valid = true;
            s_rssi = 127;
        }
        break;

    case ESP_GAP_BLE_READ_RSSI_COMPLETE_EVT:
        if (param->read_rssi_cmpl.status == ESP_BT_STATUS_SUCCESS) {
            s_rssi = param->read_rssi_cmpl.rssi;
        }
        break;

    case ESP_GAP_BLE_KEY_EVT:
        ESP_LOGI(TAG, "BLE GAP KEY type = %d", param->ble_security.ble_key.key_type);
        break;

    case ESP_GAP_BLE_NC_REQ_EVT:
        // 数字比较确认（Just Works 不会触发，保留以防对端要求）
        esp_ble_confirm_reply(param->ble_security.key_notif.bd_addr, true);
        break;

    case ESP_GAP_BLE_SEC_REQ_EVT:
        // 接受对端发起的安全请求
        esp_ble_gap_security_rsp(param->ble_security.ble_req.bd_addr, true);
        break;

    default:
        break;
    }
}

// ================================================================
// 广播参数与加密配对配置（Just Works 绑定，无需输入 PIN）
// ================================================================

bool ble_hid_has_bond(void)
{
    int num = 0;
    if (esp_ble_get_bond_device_list(&num, NULL) != ESP_OK) {
        return false;
    }
    return num > 0;
}

static esp_err_t ble_hid_adv_init(void)
{
    esp_err_t ret;

    // 广播中携带 HID Service UUID (0x1812, 128-bit 编码)
    const uint8_t hidd_service_uuid128[] = {
        0xfb, 0x34, 0x9b, 0x5f, 0x80, 0x00, 0x00, 0x80,
        0x00, 0x10, 0x00, 0x00, 0x12, 0x18, 0x00, 0x00,
    };

    esp_ble_adv_data_t ble_adv_data = {
        .set_scan_rsp        = false,
        .include_name        = true,
        .include_txpower     = true,
        .min_interval        = 0x0006,
        .max_interval        = 0x0010,
        .appearance          = ESP_HID_APPEARANCE_KEYBOARD,
        .manufacturer_len    = 0,
        .p_manufacturer_data = NULL,
        .service_data_len    = 0,
        .p_service_data      = NULL,
        .service_uuid_len    = sizeof(hidd_service_uuid128),
        .p_service_uuid      = (uint8_t *)hidd_service_uuid128,
        .flag                = 0x6,
    };

    // 安全参数: Secure Connections + 绑定, Just Works（设备无输入输出能力）
    esp_ble_auth_req_t auth_req = ESP_LE_AUTH_REQ_SC_BOND;
    esp_ble_io_cap_t iocap = ESP_IO_CAP_NONE;
    uint8_t init_key = ESP_BLE_ENC_KEY_MASK | ESP_BLE_ID_KEY_MASK;
    uint8_t rsp_key = ESP_BLE_ENC_KEY_MASK | ESP_BLE_ID_KEY_MASK;
    uint8_t key_size = 16;

    if ((ret = esp_ble_gap_set_security_param(ESP_BLE_SM_AUTHEN_REQ_MODE, &auth_req, 1)) != ESP_OK) {
        ESP_LOGE(TAG, "set AUTHEN_REQ_MODE failed: %d", ret);
        return ret;
    }
    if ((ret = esp_ble_gap_set_security_param(ESP_BLE_SM_IOCAP_MODE, &iocap, 1)) != ESP_OK) {
        ESP_LOGE(TAG, "set IOCAP_MODE failed: %d", ret);
        return ret;
    }
    if ((ret = esp_ble_gap_set_security_param(ESP_BLE_SM_SET_INIT_KEY, &init_key, 1)) != ESP_OK) {
        ESP_LOGE(TAG, "set INIT_KEY failed: %d", ret);
        return ret;
    }
    if ((ret = esp_ble_gap_set_security_param(ESP_BLE_SM_SET_RSP_KEY, &rsp_key, 1)) != ESP_OK) {
        ESP_LOGE(TAG, "set RSP_KEY failed: %d", ret);
        return ret;
    }
    if ((ret = esp_ble_gap_set_security_param(ESP_BLE_SM_MAX_KEY_SIZE, &key_size, 1)) != ESP_OK) {
        ESP_LOGE(TAG, "set MAX_KEY_SIZE failed: %d", ret);
        return ret;
    }

    if ((ret = esp_ble_gap_set_device_name(DEVICE_NAME)) != ESP_OK) {
        ESP_LOGE(TAG, "set_device_name failed: %d", ret);
        return ret;
    }
    if ((ret = esp_ble_gap_config_adv_data(&ble_adv_data)) != ESP_OK) {
        ESP_LOGE(TAG, "config_adv_data failed: %d", ret);
        return ret;
    }
    return ESP_OK;
}

static esp_err_t ble_hid_adv_start(void)
{
    static esp_ble_adv_params_t adv_params = {
        .adv_int_min        = 0x20,
        .adv_int_max        = 0x30,
        .adv_type           = ADV_TYPE_IND,
        .own_addr_type      = BLE_ADDR_TYPE_PUBLIC,
        .channel_map        = ADV_CHNL_ALL,
        .adv_filter_policy  = ADV_FILTER_ALLOW_SCAN_ANY_CON_ANY,
    };
    return esp_ble_gap_start_advertising(&adv_params);
}

// 仅当 HID 服务已启动且广播数据已配置完成时才真正开广播；
// 用户过早按 OK 时 s_adv_pending 保持置位，由后续事件自动补开。
static void ble_hid_try_start_adv(void)
{
    if (!s_hidd_started || !s_adv_data_ready) {
        return;
    }
    if (s_connected || s_adv_active) {
        s_adv_pending = false;
        return;
    }
    if (ble_hid_adv_start() == ESP_OK) {
        s_adv_pending = false; /* 最终状态由 ADV_START_COMPLETE 事件确认 */
    }
}

// ================================================================
// HID 设备事件
// ================================================================
static void hidd_event_callback(void *handler_args, esp_event_base_t base, int32_t id, void *event_data)
{
    esp_hidd_event_t event = (esp_hidd_event_t)id;
    esp_hidd_event_data_t *param = (esp_hidd_event_data_t *)event_data;

    switch (event) {
    case ESP_HIDD_START_EVENT:
        s_hidd_started = true;
        if (ble_hid_has_bond() || s_adv_pending) {
            ESP_LOGI(TAG, "HID START (bonded/pending) -> adv start");
            ble_hid_try_start_adv();
        } else {
            ESP_LOGI(TAG, "HID START: no bond -> wait for OK key to pair");
        }
        break;

    case ESP_HIDD_CONNECT_EVENT:
        ESP_LOGI(TAG, "HID CONNECT");
        s_connected = true;
        s_adv_active = false;
        s_adv_pending = false;
        break;

    case ESP_HIDD_PROTOCOL_MODE_EVENT:
        ESP_LOGI(TAG, "PROTOCOL MODE: %s", param->protocol_mode.protocol_mode ? "REPORT" : "BOOT");
        break;

    case ESP_HIDD_OUTPUT_EVENT:
        // 主机写入的 LED 输出报告（NumLock 等），仅记录
        ESP_LOGI(TAG, "OUTPUT ID:%u Len:%u", param->output.report_id, param->output.length);
        break;

    case ESP_HIDD_DISCONNECT_EVENT:
        ESP_LOGI(TAG, "HID DISCONNECT: %s",
                 esp_hid_disconnect_reason_str(esp_hidd_dev_transport_get(param->disconnect.dev),
                                               param->disconnect.reason));
        s_connected = false;
        s_auth_ok = false;
        s_adv_active = false;
        // 已有绑定记录或用户本次开机内请求过配对：重新广播；否则等待 OK 键
        if (ble_hid_has_bond() || s_adv_pending) {
            ble_hid_try_start_adv();
        }
        break;

    default:
        break;
    }
}

// ================================================================
// 控制器 + Bluedroid 底层初始化（失败时按已完成的步骤回滚）
// ================================================================
static esp_err_t init_low_level(void)
{
    esp_err_t ret;

    esp_bt_controller_config_t bt_cfg = BT_CONTROLLER_INIT_CONFIG_DEFAULT();
    // ESP32-C3 仅 BLE，释放经典蓝牙内存
    ret = esp_bt_controller_mem_release(ESP_BT_MODE_CLASSIC_BT);
    if (ret) {
        ESP_LOGE(TAG, "controller_mem_release failed: %d", ret);
        return ret;
    }

    ret = esp_bt_controller_init(&bt_cfg);
    if (ret) {
        ESP_LOGE(TAG, "controller_init failed: %d", ret);
        return ret;
    }

    ret = esp_bt_controller_enable(ESP_BT_MODE_BLE);
    if (ret) {
        ESP_LOGE(TAG, "controller_enable failed: %d", ret);
        esp_bt_controller_deinit();
        return ret;
    }

    esp_bluedroid_config_t bluedroid_cfg = BT_BLUEDROID_INIT_CONFIG_DEFAULT();
    ret = esp_bluedroid_init_with_cfg(&bluedroid_cfg);
    if (ret) {
        ESP_LOGE(TAG, "bluedroid_init failed: %d", ret);
        esp_bt_controller_disable();
        esp_bt_controller_deinit();
        return ret;
    }

    ret = esp_bluedroid_enable();
    if (ret) {
        ESP_LOGE(TAG, "bluedroid_enable failed: %d", ret);
        esp_bluedroid_deinit();
        esp_bt_controller_disable();
        esp_bt_controller_deinit();
        return ret;
    }

    ret = esp_ble_gap_register_callback(ble_gap_event_handler);
    if (ret) {
        ESP_LOGE(TAG, "gap_register_callback failed: %d", ret);
        esp_bluedroid_disable();
        esp_bluedroid_deinit();
        esp_bt_controller_disable();
        esp_bt_controller_deinit();
        return ret;
    }
    return ESP_OK;
}

static void ble_hid_init_rollback(void)
{
    if (s_hid_dev != NULL) {
        esp_hidd_dev_deinit(s_hid_dev);
        s_hid_dev = NULL;
    }
    esp_bluedroid_disable();
    esp_bluedroid_deinit();
    esp_bt_controller_disable();
    esp_bt_controller_deinit();
}

static void ble_hid_make_serial(void)
{
    uint8_t mac[6] = { 0 };
    if (esp_read_mac(mac, ESP_MAC_BT) == ESP_OK) {
        snprintf(s_serial, sizeof(s_serial), "PPTFUI-%02X%02X%02X%02X%02X%02X",
                 mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    } else {
        snprintf(s_serial, sizeof(s_serial), "PPTFUI-UNKNOWN");
    }
}

// ================================================================
// 对外接口
// ================================================================
esp_err_t ble_hid_init(void)
{
    s_serial[0] = '\0';
    ble_hid_make_serial();

    esp_err_t ret = init_low_level();
    if (ret != ESP_OK) {
        return ret;
    }

    ret = ble_hid_adv_init();
    if (ret != ESP_OK) {
        ble_hid_init_rollback();
        return ret;
    }

    // HID 组件需要挂接 GATTS 回调
    ret = esp_ble_gatts_register_callback(esp_hidd_gatts_event_handler);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "GATTS register callback failed: %d", ret);
        ble_hid_init_rollback();
        return ret;
    }

    ESP_LOGI(TAG, "init esp_hid BLE keyboard: %s", DEVICE_NAME);
    ret = esp_hidd_dev_init(&s_hid_config, ESP_HID_TRANSPORT_BLE, hidd_event_callback, &s_hid_dev);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "esp_hidd_dev_init failed: %d", ret);
        ble_hid_init_rollback();
        return ret;
    }

    s_op_queue = xQueueCreate(OP_QUEUE_DEPTH, sizeof(hid_op_t));
    if (s_op_queue == NULL) {
        ESP_LOGE(TAG, "hid op queue alloc failed");
        ble_hid_init_rollback();
        return ESP_ERR_NO_MEM;
    }
    if (xTaskCreate(ble_hid_worker, "hid_worker", 3072, NULL, 5, &s_op_task) != pdPASS) {
        ESP_LOGE(TAG, "hid worker task create failed");
        vQueueDelete(s_op_queue);
        s_op_queue = NULL;
        ble_hid_init_rollback();
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}

// ================================================================
// worker 内部实现（串行执行，允许阻塞延时）
// ================================================================
static void send_key_press(uint8_t modifier, uint8_t keycode)
{
    if (s_hid_dev == NULL || !s_connected || !s_auth_ok) {
        ESP_LOGW(TAG, "Key 0x%02X ignored: not connected/authenticated", keycode);
        return;
    }

    // 8 字节报告: [modifier][reserved][key0..key5]
    uint8_t report[8] = {0};
    report[0] = modifier;
    report[2] = keycode;  // 按下

    esp_err_t err = esp_hidd_dev_input_set(s_hid_dev, 0, HID_KEYBOARD_REPORT_ID, report, sizeof(report));
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "input_set (press) failed: %d", err);
        return;
    }

    vTaskDelay(pdMS_TO_TICKS(KEY_HOLD_MS));

    memset(report, 0, sizeof(report));  // 释放
    err = esp_hidd_dev_input_set(s_hid_dev, 0, HID_KEYBOARD_REPORT_ID, report, sizeof(report));
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "input_set (release) failed: %d", err);
    }
}

static void press_start_slideshow_sequence(void)
{
    // 依次发送三套快捷键，覆盖主流演示软件（未命中的组合在对应平台上无绑定，无副作用）：
    //   1. F5           → Windows PowerPoint / WPS / LibreOffice Impress
    //   2. Cmd+Shift+Return → macOS PowerPoint
    //   3. Alt+Cmd+P    → macOS Keynote
    send_key_press(0, HID_KEY_F5);
    vTaskDelay(pdMS_TO_TICKS(KEY_COMBO_GAP_MS));
    send_key_press(HID_MOD_LEFT_GUI | HID_MOD_LEFT_SHIFT, HID_KEY_RETURN);
    vTaskDelay(pdMS_TO_TICKS(KEY_COMBO_GAP_MS));
    send_key_press(HID_MOD_LEFT_GUI | HID_MOD_LEFT_ALT, HID_KEY_P);
}

// 只删除绑定记录，不动 NVS 的其它内容；删除后若仍有残留（例如协议栈拒绝
// 删除），再退回整片擦除 NVS，保证设备回到未配对状态。
static void reset_bonding_and_restart(void)
{
    ESP_LOGW(TAG, "Reset BLE bonding: removing bonded peers, then restart");
    s_connected = false;
    s_auth_ok = false;
    s_adv_active = false;
    s_adv_pending = false;
    esp_ble_gap_stop_advertising();

    int count = esp_ble_get_bond_device_num();
    if (count > 0) {
        if (count > 8) count = 8;
        esp_ble_bond_dev_t *devs = calloc((size_t)count, sizeof(*devs));
        if (devs != NULL) {
            int n = count;
            if (esp_ble_get_bond_device_list(&n, devs) == ESP_OK) {
                for (int i = 0; i < n; i++) {
                    esp_err_t err = esp_ble_remove_bond_device(devs[i].bd_addr);
                    if (err != ESP_OK) {
                        ESP_LOGW(TAG, "remove_bond_device failed: %d", err);
                    }
                }
            }
            free(devs);
        }
        vTaskDelay(pdMS_TO_TICKS(150));
    }
    if (ble_hid_has_bond()) {
        ESP_LOGW(TAG, "bond still present; erasing NVS partition");
        esp_err_t err = nvs_flash_erase();
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "nvs_flash_erase failed: %d", err);
        }
    }
    vTaskDelay(pdMS_TO_TICKS(RESET_VISIBLE_MS));
    esp_restart();
}

static void ble_hid_worker(void *arg)
{
    (void)arg;
    hid_op_t op;
    for (;;) {
        if (xQueueReceive(s_op_queue, &op, portMAX_DELAY) != pdTRUE) {
            continue;
        }
        switch ((hid_op_kind_t)op.kind) {
        case HID_OP_KEY:
            send_key_press(op.modifier, op.keycode);
            break;
        case HID_OP_SLIDESHOW:
            press_start_slideshow_sequence();
            break;
        case HID_OP_RESET_BONDING:
            reset_bonding_and_restart();
            break;
        default:
            break;
        }
    }
}

static bool enqueue_op(hid_op_kind_t kind, uint8_t modifier, uint8_t keycode)
{
    if (s_op_queue == NULL) {
        return false;
    }
    const hid_op_t op = {
        .kind = (uint8_t)kind,
        .modifier = modifier,
        .keycode = keycode,
    };
    if (xQueueSend(s_op_queue, &op, 0) != pdTRUE) {
        ESP_LOGW(TAG, "hid op queue full; dropping op %u", (unsigned)kind);
        return false;
    }
    return true;
}

void ble_hid_key_press(uint8_t keycode)
{
    (void)enqueue_op(HID_OP_KEY, 0, keycode);
}

void ble_hid_key_press_mod(uint8_t modifier, uint8_t keycode)
{
    (void)enqueue_op(HID_OP_KEY, modifier, keycode);
}

void ble_hid_press_start_slideshow(void)
{
    (void)enqueue_op(HID_OP_SLIDESHOW, 0, 0);
}

bool ble_hid_is_connected(void)
{
    return s_connected && s_auth_ok;
}

bool ble_hid_is_advertising(void)
{
    return s_adv_active;
}

bool ble_hid_start_pairing(void)
{
    if (s_hid_dev == NULL) {
        return false;
    }
    s_adv_pending = true;
    ble_hid_try_start_adv();
    return true;
}

bool ble_hid_poll_rssi(int8_t *rssi_out)
{
    if (!ble_hid_is_connected() || !s_peer_valid || rssi_out == NULL) {
        return false;
    }
    esp_err_t err = esp_ble_gap_read_rssi(s_peer_bda);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "read_rssi failed: %s", esp_err_to_name(err));
        return false;
    }
    int8_t sample = s_rssi;
    *rssi_out = sample;
    return sample != 127 && sample != 0;
}

void ble_hid_reset_bonding(void)
{
    // 实际清绑定与重启由 worker 执行：调用方（按键处理任务）立即返回，
    // UI 有机会先画出 RESETTING...，重启前也不会卡住其它任务。
    if (!enqueue_op(HID_OP_RESET_BONDING, 0, 0)) {
        ESP_LOGE(TAG, "cannot queue reset bonding");
    }
}

void ble_hid_stop(void)
{
    esp_ble_gap_stop_advertising();
    s_adv_active = false;
}

#else  /* CONFIG_BT_BLUEDROID_ENABLED */
#error "CONFIG_BT_BLUEDROID_ENABLED must be y. The PPT controller uses ESP-IDF esp_hid + Bluedroid to present itself as a HID Keyboard; NimBLE or other stacks are not supported."
#endif /* CONFIG_BT_BLUEDROID_ENABLED */
