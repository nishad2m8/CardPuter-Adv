#include "track_viz.h"

#include <Arduino.h>
#include <vector>
#include <cmath>
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif
#include <limits.h>

#include "gnss.h"
#include "ui.h"  // for objects (image_compass)

// Internal state
static lv_obj_t* s_poly_cont = nullptr;
static lv_obj_t* s_poly_line = nullptr;
static lv_chart_series_t* s_chart_series = nullptr;
static bool s_alt_seeded = false;

// Track storage
static const int MAX_TRACK_POINTS = 1000; // 500 is too few for long trips
static int s_track_count = 0;
static double s_lat[MAX_TRACK_POINTS];
static double s_lon[MAX_TRACK_POINTS];
static lv_point_precise_t s_line_points[MAX_TRACK_POINTS];

// Altitude storage
static const int ALT_BUF = 64;
static int s_alt_count = 0;
static int s_alt_index = 0;
static float s_altitudes[ALT_BUF];
static bool s_alt_has_valid = false;
static float s_alt_last_valid = 0.0f;

// Timing
static uint32_t s_last_sample_ms = 0;
static const uint32_t SAMPLE_PERIOD_MS = 1000;
static const uint32_t UI_UPDATE_MS = 200;    // 5 Hz display refresh
static const float MIN_MOVE_METERS = 3.0f;   // unused: previously gated tiny GPS jitter
static const int MIN_PIXEL_STEP = 2;         // avoid re-drawing same pixels
static const double POS_ALPHA = 0.30;        // EMA smoothing for display

// Display smoothing state
static bool s_have_disp = false;
static double s_lat_disp = 0.0, s_lon_disp = 0.0;

// Helpers
static void update_polyline();
static void update_altitude_chart();
static void chart_fade_event_cb(lv_event_t* e);
static double compute_bearing_deg(double lat1, double lon1, double lat2, double lon2);
static void seed_altitude_demo_if_needed();
static double deg2rad(double d){ return d * 0.017453292519943295; }
static double haversine_m(double lat1,double lon1,double lat2,double lon2){
  double dlat = deg2rad(lat2-lat1), dlon = deg2rad(lon2-lon1);
  double a = sin(dlat/2)*sin(dlat/2) + cos(deg2rad(lat1))*cos(deg2rad(lat2))*sin(dlon/2)*sin(dlon/2);
  return 6371000.0 * 2.0 * atan2(sqrt(a), sqrt(1.0-a)); // meters
}

void trackviz_init(lv_obj_t* container_polyline) {
  s_poly_cont = container_polyline;

  // Create the polyline object inside the container
  if (s_poly_cont && !s_poly_line) {
    s_poly_line = lv_line_create(s_poly_cont);
    lv_obj_set_pos(s_poly_line, 0, 0);
    // Fill the container
    int32_t w = lv_obj_get_content_width(s_poly_cont);
    int32_t h = lv_obj_get_content_height(s_poly_cont);
    if (w <= 0) w = lv_obj_get_width(s_poly_cont);
    if (h <= 0) h = lv_obj_get_height(s_poly_cont);
    lv_obj_set_size(s_poly_line, w, h);
    // Style
    lv_obj_set_style_line_color(s_poly_line, lv_color_hex(0x7ad3d7), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_line_width(s_poly_line, 2, LV_PART_MAIN | LV_STATE_DEFAULT);
    // Hide initially to avoid any default line artifacts before we have 2 points
    lv_obj_add_flag(s_poly_line, LV_OBJ_FLAG_HIDDEN);
  }

  // Initialize the altitude chart using the existing UI chart
  if (objects.chart_altitude) {
    // Configure chart - use LINE chart with area mode for faded effect
    lv_chart_set_type(objects.chart_altitude, LV_CHART_TYPE_LINE);
    lv_chart_set_point_count(objects.chart_altitude, ALT_BUF);
    // Initial range; will auto-adjust
    lv_chart_set_range(objects.chart_altitude, LV_CHART_AXIS_PRIMARY_Y, 0, 100);
    lv_chart_set_div_line_count(objects.chart_altitude, 0, 0); // no division lines
    
    // Add series with golden yellow color
    s_chart_series = lv_chart_add_series(objects.chart_altitude, lv_color_hex(0xefc75f), LV_CHART_AXIS_PRIMARY_Y);

    // Note: Area mode would be set with lv_chart_set_series_area() in some LVGL versions
    // For LVGL 9.1, we'll style it manually
    
    // Style for faded area chart look
    lv_obj_set_style_line_width(objects.chart_altitude, 2, LV_PART_ITEMS | LV_STATE_DEFAULT);
    
    // Set line color
    lv_obj_set_style_line_color(objects.chart_altitude, lv_color_hex(0xefc75f), LV_PART_ITEMS | LV_STATE_DEFAULT);
    
    // Try to create a faded area effect with available styling
    // Note: LVGL 9.1 may have limited gradient support for charts
    lv_obj_set_style_line_opa(objects.chart_altitude, LV_OPA_COVER, LV_PART_ITEMS | LV_STATE_DEFAULT);
    
    // Hide point indicators
    lv_obj_set_style_size(objects.chart_altitude, 0, 0, LV_PART_INDICATOR | LV_STATE_DEFAULT);
    
    // Initialize all points to zero
    if (s_chart_series) {
      for (int i = 0; i < ALT_BUF; ++i) {
        s_chart_series->y_points[i] = 0;
      }
    }
    
    // For LVGL 9, we need to refresh the chart after adding series
    lv_chart_refresh(objects.chart_altitude);
  }

  trackviz_reset();

  // Don't seed demo values - start with zeros for clean look
  // seed_altitude_demo_if_needed();
  // update_altitude_chart();
}

void trackviz_reset() {
  s_track_count = 0;
  s_alt_count = 0;
  s_alt_index = 0;
  s_last_sample_ms = 0;
  s_alt_seeded = false; // Reset seeded flag

  if (s_poly_line) {
    // Clear any line points
    static lv_point_precise_t dummy[1] = { {0,0} };
    lv_line_set_points(s_poly_line, dummy, 1);
    // Keep the polyline hidden until we have at least 2 points
    lv_obj_add_flag(s_poly_line, LV_OBJ_FLAG_HIDDEN);
  }

  if (objects.chart_altitude && s_chart_series) {
    // Reset all chart values to zero
    for (int i = 0; i < ALT_BUF; ++i) {
      s_altitudes[i] = 0.0f;
      s_chart_series->y_points[i] = 0;
    }
    // Set initial range
    lv_chart_set_range(objects.chart_altitude, LV_CHART_AXIS_PRIMARY_Y, 0, 100);
    lv_chart_refresh(objects.chart_altitude);
  }
}

void trackviz_update() {
  uint32_t now = millis();
  if (now - s_last_sample_ms < UI_UPDATE_MS) return;
  s_last_sample_ms = now;

  // Pull from GNSS module
  double lat = gnssModule.getLatitude();
  double lon = gnssModule.getLongitude();
  double alt = gnssModule.getAltitude();

  // For the VIEW: light EMA smoothing
  if (!s_have_disp) { s_lat_disp = lat; s_lon_disp = lon; s_have_disp = true; }
  s_lat_disp = (1.0 - POS_ALPHA) * s_lat_disp + POS_ALPHA * lat;
  s_lon_disp = (1.0 - POS_ALPHA) * s_lon_disp + POS_ALPHA * lon;

  // Accept a new point every update (when GNSS is valid)
  static double last_lat_added = 0.0, last_lon_added = 0.0;
  static bool have_last_added = false;
  bool accept = gnssModule.isValid();
  if (accept) {
    last_lat_added = s_lat_disp; last_lon_added = s_lon_disp; have_last_added = true;
    if (s_track_count < MAX_TRACK_POINTS) {
      s_lat[s_track_count] = s_lat_disp;
      s_lon[s_track_count] = s_lon_disp;
      s_track_count++;
    } else {
      // Shift left
      memmove(&s_lat[0], &s_lat[1], sizeof(s_lat[0]) * (MAX_TRACK_POINTS - 1));
      memmove(&s_lon[0], &s_lon[1], sizeof(s_lon[0]) * (MAX_TRACK_POINTS - 1));
      s_lat[MAX_TRACK_POINTS - 1] = s_lat_disp;
      s_lon[MAX_TRACK_POINTS - 1] = s_lon_disp;
    }
  }

  // Store altitude in ring buffer (use last valid if current is 0 and we already had valid)
  float alt_f = (float)alt;
  if (alt_f > -10000.0f && alt_f < 100000.0f) { // basic sanity
    if (alt_f != 0.0f) {
      s_alt_last_valid = alt_f;
      s_alt_has_valid = true;
    }
  }
  s_altitudes[s_alt_index] = (alt_f != 0.0f) ? alt_f : (s_alt_has_valid ? s_alt_last_valid : 0.0f);
  s_alt_index = (s_alt_index + 1) % ALT_BUF;
  if (s_alt_count < ALT_BUF) s_alt_count++;

  update_polyline();
  update_altitude_chart();

  // Rotate compass image according to heading (degrees -> 0.1 deg units)
  int heading_deg = (int)std::lround(gnssModule.getCourse());
  if ((heading_deg <= 0 || heading_deg > 360) && s_track_count >= 2) {
    // Fallback: compute bearing from last 2 points
    double lat1 = s_lat[s_track_count - 2];
    double lon1 = s_lon[s_track_count - 2];
    double lat2 = s_lat[s_track_count - 1];
    double lon2 = s_lon[s_track_count - 1];
    heading_deg = (int)std::lround(compute_bearing_deg(lat1, lon1, lat2, lon2));
  }
  if (objects.image_compass) {
    lv_image_set_rotation(objects.image_compass, heading_deg * 10);
  }
}

static void update_polyline() {
  if (!s_poly_line || s_track_count <= 0) return;

  // Get drawable area
  int32_t w = lv_obj_get_width(s_poly_line);
  int32_t h = lv_obj_get_height(s_poly_line);
  if (w <= 1) w = 98;
  if (h <= 1) h = 98;

  // If fewer than 2 track points, keep the line hidden to prevent any
  // initial artifact or default line from being shown
  if (s_track_count < 2) {
    lv_obj_add_flag(s_poly_line, LV_OBJ_FLAG_HIDDEN);
    return;
  }

  // Compute bounds
  double minLat = s_lat[0], maxLat = s_lat[0];
  double minLon = s_lon[0], maxLon = s_lon[0];
  for (int i = 1; i < s_track_count; ++i) {
    if (s_lat[i] < minLat) minLat = s_lat[i];
    if (s_lat[i] > maxLat) maxLat = s_lat[i];
    if (s_lon[i] < minLon) minLon = s_lon[i];
    if (s_lon[i] > maxLon) maxLon = s_lon[i];
  }

  double dLat = maxLat - minLat;
  double dLon = maxLon - minLon;
  if (dLat < 1e-9) dLat = 1.0; // avoid div by zero
  if (dLon < 1e-9) dLon = 1.0;

  // Keep aspect ratio; map to square area with margins
  // Determine scaling based on larger relative extent
  double scaleX = (w - 4) / dLon; // 2px margin each side
  double scaleY = (h - 4) / dLat;
  double scale = std::min(scaleX, scaleY);

  // Centering offsets
  double usedW = dLon * scale;
  double usedH = dLat * scale;
  double offX = (w - usedW) * 0.5;
  double offY = (h - usedH) * 0.5;

  for (int i = 0; i < s_track_count; ++i) {
    double x = (s_lon[i] - minLon) * scale + offX;
    double y = (maxLat - s_lat[i]) * scale + offY; // invert Y so north is up
    if (x < 0) x = 0; if (x > w - 1) x = w - 1;
    if (y < 0) y = 0; if (y > h - 1) y = h - 1;
    lv_coord_t px = (lv_coord_t)std::lround(x);
    lv_coord_t py = (lv_coord_t)std::lround(y);
    // Skip adding pixels that land on same spot as previous to reduce jaggies
    if (i > 0) {
      if (std::abs(px - s_line_points[i-1].x) < MIN_PIXEL_STEP &&
          std::abs(py - s_line_points[i-1].y) < MIN_PIXEL_STEP) {
        // Reuse previous pixel to keep line smooth
        px = s_line_points[i-1].x;
        py = s_line_points[i-1].y;
      }
    }
    s_line_points[i].x = px;
    s_line_points[i].y = py;
  }

  lv_line_set_points(s_poly_line, s_line_points, s_track_count);
  // Ensure the polyline is visible once we have at least 2 points
  lv_obj_clear_flag(s_poly_line, LV_OBJ_FLAG_HIDDEN);
}

static void update_altitude_chart() {
  if (!objects.chart_altitude || !s_chart_series) return;

  // Build a linearized view from the ring buffer
  int32_t maxY = INT32_MIN;
  
  // Determine start index (oldest)
  int start = (s_alt_count < ALT_BUF) ? 0 : s_alt_index;
  int count = (s_alt_count < ALT_BUF) ? s_alt_count : ALT_BUF;
  
  // Use simpler approach: directly set values to series
  for (int i = 0; i < count; ++i) {
    int idx = (start + i) % ALT_BUF;
    int32_t v = (int32_t)std::lround(s_altitudes[idx]);
    if (v > maxY) maxY = v;
    // Direct indexing into series data
    s_chart_series->y_points[i] = v;
  }
  
  // Fill remaining with zeros
  for (int i = count; i < ALT_BUF; ++i) {
    s_chart_series->y_points[i] = 0;
  }

  // Auto zoom with bottom fixed at 0
  if (maxY < 1) maxY = 1; // avoid zero range
  int32_t pad = LV_MAX(2, maxY / 10);
  lv_chart_set_range(objects.chart_altitude, LV_CHART_AXIS_PRIMARY_Y, 0, maxY + pad);
  
  // Force chart refresh
  lv_chart_refresh(objects.chart_altitude);
}

// Event callback to draw faded area under the line segments (no grid lines)
static void chart_fade_event_cb(lv_event_t* e) {
  // Disabled for LVGL 9 - drawing API has changed significantly
  // The chart will still display as a line chart
  return;
}

static double deg_to_rad(double d) { return d * (M_PI / 180.0); }
static double rad_to_deg(double r) { return r * (180.0 / M_PI); }
static double compute_bearing_deg(double lat1, double lon1, double lat2, double lon2) {
  double lat1r = deg_to_rad(lat1);
  double lat2r = deg_to_rad(lat2);
  double dlon  = deg_to_rad(lon2 - lon1);
  double y = sin(dlon) * cos(lat2r);
  double x = cos(lat1r) * sin(lat2r) - sin(lat1r) * cos(lat2r) * cos(dlon);
  double theta = atan2(y, x);
  double brng = fmod((rad_to_deg(theta) + 360.0), 360.0);
  return brng;
}

// Seed initial altitude samples so the chart shows a visible faded line on first boot
static void seed_altitude_demo_if_needed() {
  if (s_alt_seeded || !objects.chart_altitude || !s_chart_series) return;
  // Only seed if we have no samples yet
  if (s_alt_count > 0) { s_alt_seeded = true; return; }

  const int n = 20; // number of seeded points
  int base = 10;    // base altitude
  for (int i = 0; i < n && i < ALT_BUF; ++i) {
    s_altitudes[i] = (float)(base + i * 2); // simple gentle ramp
  }
  s_alt_last_valid = s_altitudes[n - 1];
  s_alt_has_valid = true;
  s_alt_count = n;
  s_alt_index = n % ALT_BUF;
  s_alt_seeded = true;
}
