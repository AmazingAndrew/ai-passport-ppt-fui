// main/main.c — PPT controller entry point.
//
// This branch ships a single-purpose BLE HID presentation remote, so the
// baseline hardware-test demo menu is gone (see docs/superpowers/specs/).
// All application logic lives in app_ppt.c.
#include "app_ppt.h"

void app_main(void) {
    app_main_ppt();
}
