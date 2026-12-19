set(app_srcs
    "main.c"
    "app_ppt.c"
    "app_ppt_state.c"
    "ble_hid.c"
    "ppt_timer.c"
    "ui_fui_ppt.c"
    "fonts/kode_mono/ui_font_kode_regular_11.c"
    "fonts/kode_mono/ui_font_kode_regular_13.c"
    "fonts/kode_mono/ui_font_kode_bold_13.c"
    "fonts/kode_mono/ui_font_kode_bold_15.c"
    "fonts/kode_mono/ui_font_kode_bold_21.c"
    "fonts/kode_mono/ui_font_kode_bold_32.c"
)

# REQUIRES: bsp provides display/LVGL/button/battery/I2C; bt + esp_hid are the
# Bluedroid HID stack; nvs_flash persists bonds; esp_hw_support provides
# esp_read_mac (serial number derivation).
idf_component_register(
    SRCS ${app_srcs}
    INCLUDE_DIRS "."
    REQUIRES bsp bt esp_hid nvs_flash esp_hw_support
)
