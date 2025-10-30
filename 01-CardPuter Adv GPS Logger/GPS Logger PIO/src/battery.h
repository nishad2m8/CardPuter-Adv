#ifndef BATTERY_H
#define BATTERY_H

#include <lvgl.h>

// Initialize battery updater with the target LVGL label.
// Creates an LVGL timer to refresh every few seconds.
void battery_init(lv_obj_t* label);

// Perform a single battery label update (optional manual call).
void battery_update_once();

// Return battery percentage [0..100], or -1 if unavailable.
int battery_get_level();

#endif // BATTERY_H

