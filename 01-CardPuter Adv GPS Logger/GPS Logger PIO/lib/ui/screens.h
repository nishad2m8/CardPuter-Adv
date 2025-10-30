#ifndef EEZ_LVGL_UI_SCREENS_H
#define EEZ_LVGL_UI_SCREENS_H

#include <lvgl.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct _objects_t {
    lv_obj_t *main;
    lv_obj_t *container_polyline;
    lv_obj_t *label_lat;
    lv_obj_t *label_lon;
    lv_obj_t *label_satcount;
    lv_obj_t *label_speed;
    lv_obj_t *label_head;
    lv_obj_t *label_alt;
    lv_obj_t *image_planet;
    lv_obj_t *image_satelite;
    lv_obj_t *image_compass;
    lv_obj_t *image_speed;
    lv_obj_t *image_altitude;
    lv_obj_t *container_altitudechart;
    lv_obj_t *label_battery;
    lv_obj_t *obj0;
    lv_obj_t *panel_battery;
    lv_obj_t *chart_altitude;
} objects_t;

extern objects_t objects;

enum ScreensEnum {
    SCREEN_ID_MAIN = 1,
};

void create_screen_main();
void tick_screen_main();

void tick_screen_by_id(enum ScreensEnum screenId);
void tick_screen(int screen_index);

void create_screens();


#ifdef __cplusplus
}
#endif

#endif /*EEZ_LVGL_UI_SCREENS_H*/