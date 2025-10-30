#include "battery.h"

#include <M5Cardputer.h>
#include <Arduino.h>
#include <cstdio>

// Static state
static lv_obj_t* s_battery_label = nullptr;
static lv_timer_t* s_battery_timer = nullptr;
static bool s_axp2101_tried = false;
static bool s_axp2101_ok = false;
static bool s_adc_used = false;

// Forward
static void battery_timer_cb(lv_timer_t* /*timer*/);
static void try_init_axp2101();
static int16_t read_battery_mv_via_adc();

// Map voltage to percentage as a fallback if level is unavailable
static int estimate_level_from_voltage(float v) {
    // Typical LiPo: 3.3V (0%) .. 4.2V (100%)
    if (v <= 0) return -1;
    const float v_min = 3.30f;
    const float v_max = 4.20f;
    float pct = (v - v_min) * 100.0f / (v_max - v_min);
    if (pct > 100.0f) pct = 100.0f;
    if (pct < 0.0f) pct = 0.0f;
    return (int)(pct + 0.5f);
}

int battery_get_level() {
    // Prefer the Unified API level
    int level = (int)M5.Power.getBatteryLevel();
    if (level >= 0 && level <= 100) {
        return level;
    }

    // Fallback to estimating from voltage
    // Try direct AXP2101 if Unified is not configured yet
    if (!s_axp2101_ok) {
        try_init_axp2101();
    }

    int16_t mv = M5.Power.getBatteryVoltage();
    if ((mv <= 0) && s_axp2101_ok) {
        // Direct read from AXP2101 in millivolts (converted in getBatteryVoltage float)
        float v = M5.Power.Axp2101.getBatteryVoltage(); // volts
        mv = (int16_t)(v * 1000.0f);
        // Try to get level directly from AXP2101 register if available
        int axp_level = (int)M5.Power.Axp2101.getBatteryLevel();
        if (axp_level >= 0 && axp_level <= 100) {
            return axp_level;
        }
    }
    if (mv <= 0) {
        // Try raw ADC as last resort (Stamp-S3A G10 battery ADC)
        mv = read_battery_mv_via_adc();
    }
    float vbat = mv > 0 ? (mv / 1000.0f) : 0.0f;
    return estimate_level_from_voltage(vbat);
}

void battery_update_once() {
    if (!s_battery_label) return;

    // Read both level and voltage for logging
    if (!s_axp2101_ok) {
        try_init_axp2101();
    }
    int16_t mv = M5.Power.getBatteryVoltage();
    if ((mv <= 0) && s_axp2101_ok) {
        float v = M5.Power.Axp2101.getBatteryVoltage();
        mv = (int16_t)(v * 1000.0f);
    }
    if (mv <= 0) {
        mv = read_battery_mv_via_adc();
    }
    float vbat = mv > 0 ? (mv / 1000.0f) : 0.0f; // volts
    int level = (int)M5.Power.getBatteryLevel();
    if ((level < 0 || level > 100) && s_axp2101_ok) {
        int axp_level = (int)M5.Power.Axp2101.getBatteryLevel();
        if (axp_level >= 0 && axp_level <= 100) level = axp_level;
    }
    int shown = level;
    if (level < 0 || level > 100) {
        shown = estimate_level_from_voltage(vbat);
    }

    // Serial debug
    static uint32_t last_log = 0;
    uint32_t now = millis();
    if (now - last_log > 2000) {
        Serial.printf("[BAT] raw_level=%d, est_level=%d, voltage=%.3fV, mv=%d, pmic=%d, board=%d, axp_ok=%d, adc_used=%d\n",
                      level, shown, (double)vbat, (int)mv, (int)M5.Power.getType(), (int)M5.getBoard(), (int)s_axp2101_ok, (int)s_adc_used);
        last_log = now;
    }

    char buf[16];
    if (shown >= 0) {
        std::snprintf(buf, sizeof(buf), "%d%%", shown);
    } else {
        std::snprintf(buf, sizeof(buf), "--%%");
    }
    lv_label_set_text(s_battery_label, buf);
}

static void battery_timer_cb(lv_timer_t* /*timer*/) {
    // Periodic refresh
    battery_update_once();
}

void battery_init(lv_obj_t* label) {
    s_battery_label = label;
    // Initial draw
    battery_update_once();

    // Refresh every 5 seconds
    if (!s_battery_timer) {
        s_battery_timer = lv_timer_create(battery_timer_cb, 5000, nullptr);
    }
}

static void try_init_axp2101() {
    if (s_axp2101_tried) return;
    s_axp2101_tried = true;

    // Only attempt on S3 Cardputer boards where ADV likely uses AXP2101
    auto brd = M5.getBoard();
    if (brd == m5::board_t::board_M5CardputerADV || brd == m5::board_t::board_M5Cardputer) {
        // Try begin and enable ADC channels for AXP2101
        bool ok = M5.Power.Axp2101.begin();
        if (ok) {
            M5.Power.Axp2101.setAdcState(true);
            s_axp2101_ok = true;
            Serial.println("[BAT] AXP2101 initialized and ADC enabled");
        } else {
            Serial.println("[BAT] AXP2101 begin() failed");
        }
    }
}

// For Cardputer / CardputerADV on Stamp-S3A: battery via ADC on GPIO10 with 2:1 divider
#ifndef BATTERY_ADC_PIN
#define BATTERY_ADC_PIN 10
#endif
#ifndef BATTERY_ADC_RATIO
#define BATTERY_ADC_RATIO 2.0f
#endif
static int16_t read_battery_mv_via_adc() {
#if defined(ARDUINO)
    const int adc_pin = BATTERY_ADC_PIN; // default G10
    // Configure attenuation for full-scale
#ifdef ADC_11db
    analogSetPinAttenuation(adc_pin, ADC_11db);
#endif
    // Read mV at the pin, then scale by divider (approx 2x)
    int mv_pin = 0;
#if __has_include(<Arduino.h>)
    // analogReadMilliVolts available on ESP32 Arduino cores
    mv_pin = analogReadMilliVolts(adc_pin);
#else
    int raw = analogRead(adc_pin);
    // Approximate conversion: assume 3.3V full-scale
    mv_pin = (int)((raw * 3300) / 4095);
#endif
    if (mv_pin > 0) {
        s_adc_used = true;
        // Voltage divider ratio
        int mv_batt = (int)(mv_pin * BATTERY_ADC_RATIO);
        return mv_batt;
    }
#endif
    return 0;
}
