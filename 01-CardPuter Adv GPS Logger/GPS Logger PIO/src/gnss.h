#ifndef GNSS_H
#define GNSS_H

#include <Arduino.h>
#include <lvgl.h>
#include <TinyGPS++.h>
#include <HardwareSerial.h>

// Structure to hold LVGL UI labels for GPS data display
struct GnssUi {
    lv_obj_t* label_lat;
    lv_obj_t* label_lon;
    lv_obj_t* label_satcount;
    lv_obj_t* label_speed;
    lv_obj_t* label_head;
    lv_obj_t* label_alt;
};

// GNSS module class
class GNSSModule {
private:
    TinyGPSPlus gps;
    HardwareSerial* gpsSerial;
    GnssUi ui_labels;
    uint32_t lastUpdateTime;
    uint32_t updateInterval;
    bool isInitialized;
    
    // GPS UART configuration
    int rxPin;
    int txPin;
    uint32_t baudRate;
    
public:
    GNSSModule();
    ~GNSSModule();
    
    // Initialize GPS with specified pins and baud rate
    void begin(uint32_t baud = 9600, int rx = 1, int tx = 2);
    
    // Attach UI labels for display
    void attachUI(GnssUi ui);
    
    // Update GPS data (call in loop)
    void update();
    
    // Get GPS data
    double getLatitude();
    double getLongitude();
    int getSatellites();
    double getSpeed();
    double getCourse();
    double getAltitude();
    bool isValid();
    
    // Get formatted strings
    String getFormattedLatitude();
    String getFormattedLongitude();
    String getFormattedSpeed();
    String getFormattedAltitude();
    String getFormattedCourse();
    String getFormattedSatellites();
    String getFormattedDateTime();
    
    // Get raw TinyGPS++ object
    TinyGPSPlus* getGPS() { return &gps; }
    
private:
    void processGPSData();
    void updateUILabels();
    String formatCoordinate(double coord, bool isLatitude);
};

// Global GNSS functions for compatibility
void gnss_begin(uint32_t baud, int rx, int tx);
void gnss_attach_ui(GnssUi ui);
void gnss_update();

// External GNSS module instance
extern GNSSModule gnssModule;

#endif // GNSS_H