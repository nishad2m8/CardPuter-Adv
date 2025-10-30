#ifndef TRACK_VIZ_H
#define TRACK_VIZ_H

#include <lvgl.h>

// Initialize GNSS track polyline inside given container.
// container_polyline: 98x98 area to render lat/lon path (lv_line inside)
// The altitude chart uses the existing objects.chart_altitude from UI
void trackviz_init(lv_obj_t* container_polyline);

// Clear stored samples and redraw empty visuals.
void trackviz_reset();

// Poll GNSS data and update visuals. Call from loop.
void trackviz_update();

#endif // TRACK_VIZ_H

