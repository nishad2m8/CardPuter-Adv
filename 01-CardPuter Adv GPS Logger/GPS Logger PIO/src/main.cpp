#include <M5Cardputer.h>
#include <lvgl.h>
#include "lvgl_setup.h"
#include "gnss.h"
#include "ui.h"
#include "battery.h"
#include "track_viz.h"

void setup() {
  Serial.begin(115200);
  Serial.println("Starting setup...");

  // M5Cardputer / M5Unified setup
  auto cfg = M5.config();
  cfg.serial_baudrate = 115200;  // set before begin
  // If auto-detection fails, force Cardputer profile (provides battery ADC mapping)
  cfg.fallback_board = m5::board_t::board_M5Cardputer;
  M5Cardputer.begin(cfg, true);  // handles M5.begin() internally for Cardputer
  M5Cardputer.Keyboard.begin();  // ensure keyboard is up
  Serial.printf("M5Cardputer initialized (via M5Cardputer.begin). board=%d pmic=%d\n", (int)M5.getBoard(), (int)M5.Power.getType());

  M5.Display.setRotation(1);  // Rotate screen for landscape orientation
  M5.Display.setBrightness(128);  // Set brightness to half
  Serial.println("Display configured - rotation: 1, brightness: 128");

  // Battery debug at startup
  {
    int16_t mv = M5.Power.getBatteryVoltage();
    float v = mv > 0 ? (mv / 1000.0f) : 0.0f;
    Serial.printf("[BAT] startup: level=%d, voltage=%.3fV, mv=%d, pmic=%d, board=%d\n",
                  (int)M5.Power.getBatteryLevel(), (double)v, (int)mv, (int)M5.Power.getType(), (int)M5.getBoard());
  }

  // LVGL setup FIRST
  lvgl_setup();
  Serial.println("LVGL setup complete");
  
  // Initialize UI from LVGL helper
  ui_init();
  Serial.println("UI initialized");

  // Initialize battery label updater
  battery_init(objects.label_battery);
  Serial.println("Battery label updater initialized");

  // Initialize GNSS visualizations (polyline + altitude chart)
  trackviz_init(objects.container_polyline);
  Serial.println("Track visualizer initialized");

  // NOW hook up the labels to the GNSS module after UI is created
  gnss_attach_ui(GnssUi{
    .label_lat     = objects.label_lat,
    .label_lon     = objects.label_lon,
    .label_satcount= objects.label_satcount,
    .label_speed   = objects.label_speed,
    .label_head    = objects.label_head,
    .label_alt     = objects.label_alt
  });
  Serial.println("GNSS UI attached");

  // Start GNSS with M5Cardputer CAP LoRa868 GPS configuration
  // Based on the demo, GPS uses:
  // - GPIO15 (RX) - ESP32 receives from GPS TX
  // - GPIO13 (TX) - ESP32 transmits to GPS RX
  // Demo uses 115200 baud rate for GPS communication
  
  // Configure GPS for M5Cardputer CAP LoRa868 module
  gnss_begin(115200, 15, 13);  // Baud=115200, RX=GPIO15, TX=GPIO13
  Serial.println("GNSS started on GPIO15(RX)/GPIO13(TX) at 115200 baud");
  Serial.println("Using CAP LoRa868 GPS configuration");
  Serial.println("GPS: Waiting for satellites (30-60s with clear sky view)");

  // Create a FreeRTOS task for handling LVGL ticks
  xTaskCreatePinnedToCore(lv_tick_task, "lv_tick_task", 4096, NULL, 5, NULL, 1);
  Serial.println("FreeRTOS task created for LVGL");

  Serial.println("Setup complete!");
}

void loop() {
  M5Cardputer.update();   // Update M5Cardputer state
  gnss_update();           // Update GPS data
  trackviz_update();       // Update GNSS visuals
  
  lv_timer_handler();      // Handle GUI updates
  delay(5);                // Small delay to control loop speed
}
