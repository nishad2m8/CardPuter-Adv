#include "gnss.h"

// Create global GNSS module instance
GNSSModule gnssModule;

// Constructor
GNSSModule::GNSSModule() 
    : gpsSerial(nullptr), 
      lastUpdateTime(0), 
      updateInterval(1000), 
      isInitialized(false),
      rxPin(1),
      txPin(2),
      baudRate(9600) {
    memset(&ui_labels, 0, sizeof(ui_labels));
}

// Destructor
GNSSModule::~GNSSModule() {
    if (gpsSerial) {
        gpsSerial->end();
        delete gpsSerial;
    }
}

// Initialize GPS module
void GNSSModule::begin(uint32_t baud, int rx, int tx) {
    baudRate = baud;
    rxPin = rx;
    txPin = tx;
    
    // Create and configure hardware serial for GPS
    gpsSerial = new HardwareSerial(2);  // Use UART2
    gpsSerial->begin(baudRate, SERIAL_8N1, rxPin, txPin);
    
    isInitialized = true;
    lastUpdateTime = millis();
    
    Serial.print("GNSS Module initialized on UART2 - RX:");
    Serial.print(rxPin);
    Serial.print(" TX:");
    Serial.print(txPin);
    Serial.print(" Baud:");
    Serial.println(baudRate);
    Serial.println("NOTE: GPS modules may need 30-60s for first fix with clear sky view");
}

// Attach UI labels
void GNSSModule::attachUI(GnssUi ui) {
    ui_labels = ui;
    Serial.println("UI labels attached to GNSS module");
}

// Update GPS data
void GNSSModule::update() {
    if (!isInitialized || !gpsSerial) return;
    
    static int charCount = 0;
    static unsigned long lastDebugTime = 0;
    
    // Read all available GPS data
    while (gpsSerial->available() > 0) {
        char c = gpsSerial->read();
        charCount++;
        
        // Debug: Show raw data occasionally
        if (millis() - lastDebugTime > 5000) {
            if (charCount > 0) {
                Serial.print("GPS: Received ");
                Serial.print(charCount);
                Serial.println(" chars in last 5 seconds");
            } else {
                Serial.println("GPS: No data received - check wiring and baud rate");
            }
            charCount = 0;
            lastDebugTime = millis();
        }
        
        if (gps.encode(c)) {
            // New GPS data available
            processGPSData();
        }
    }
    
    // Update UI at specified interval
    if (millis() - lastUpdateTime >= updateInterval) {
        updateUILabels();
        lastUpdateTime = millis();
        
        // Debug output
        if (Serial) {
            Serial.print("GPS: Sats=");
            Serial.print(getSatellites());
            Serial.print(" Valid=");
            Serial.print(isValid() ? "YES" : "NO");
            if (isValid()) {
                Serial.print(" Lat=");
                Serial.print(getLatitude(), 6);
                Serial.print(" Lon=");
                Serial.print(getLongitude(), 6);
            }
            Serial.print(" Chars:");
            Serial.print(gps.charsProcessed());
            Serial.print(" Pass:");
            Serial.print(gps.passedChecksum());
            Serial.print(" Fail:");
            Serial.print(gps.failedChecksum());
            Serial.println();
        }
    }
}

// Process new GPS data
void GNSSModule::processGPSData() {
    // Data is automatically updated in the TinyGPS++ object
    // This function can be used for additional processing if needed
}

// Update UI labels with GPS data
void GNSSModule::updateUILabels() {
    if (!ui_labels.label_lat) return;  // UI not attached
    
    // Update latitude
    if (ui_labels.label_lat) {
        lv_label_set_text(ui_labels.label_lat, getFormattedLatitude().c_str());
    }
    
    // Update longitude
    if (ui_labels.label_lon) {
        lv_label_set_text(ui_labels.label_lon, getFormattedLongitude().c_str());
    }
    
    // Update satellite count
    if (ui_labels.label_satcount) {
        lv_label_set_text(ui_labels.label_satcount, getFormattedSatellites().c_str());
    }
    
    // Update speed
    if (ui_labels.label_speed) {
        lv_label_set_text(ui_labels.label_speed, getFormattedSpeed().c_str());
    }
    
    // Update heading/course
    if (ui_labels.label_head) {
        lv_label_set_text(ui_labels.label_head, getFormattedCourse().c_str());
    }
    
    // Update altitude
    if (ui_labels.label_alt) {
        lv_label_set_text(ui_labels.label_alt, getFormattedAltitude().c_str());
    }
}

// Get GPS data functions
double GNSSModule::getLatitude() {
    if (gps.location.isValid()) {
        return gps.location.lat();
    }
    return 0.0;
}

double GNSSModule::getLongitude() {
    if (gps.location.isValid()) {
        return gps.location.lng();
    }
    return 0.0;
}

int GNSSModule::getSatellites() {
    if (gps.satellites.isValid()) {
        return gps.satellites.value();
    }
    return 0;
}

double GNSSModule::getSpeed() {
    if (gps.speed.isValid()) {
        return gps.speed.kmph();
    }
    return 0.0;
}

double GNSSModule::getCourse() {
    if (gps.course.isValid()) {
        return gps.course.deg();
    }
    return 0.0;
}

double GNSSModule::getAltitude() {
    if (gps.altitude.isValid()) {
        return gps.altitude.meters();
    }
    return 0.0;
}

bool GNSSModule::isValid() {
    return gps.location.isValid();
}

// Format coordinate for display
String GNSSModule::formatCoordinate(double coord, bool isLatitude) {
    char buffer[20];
    char direction;
    
    if (isLatitude) {
        direction = (coord >= 0) ? 'N' : 'S';
    } else {
        direction = (coord >= 0) ? 'E' : 'W';
    }
    
    double absCoord = abs(coord);
    snprintf(buffer, sizeof(buffer), "%.6f %c", absCoord, direction);
    return String(buffer);
}

// Get formatted strings for display
String GNSSModule::getFormattedLatitude() {
    if (gps.location.isValid()) {
        return formatCoordinate(gps.location.lat(), true);
    }
    return "---";
}

String GNSSModule::getFormattedLongitude() {
    if (gps.location.isValid()) {
        return formatCoordinate(gps.location.lng(), false);
    }
    return "---";
}

String GNSSModule::getFormattedSpeed() {
    if (gps.speed.isValid()) {
        char buffer[20];
        snprintf(buffer, sizeof(buffer), "%.1f km/h", gps.speed.kmph());
        return String(buffer);
    }
    return "-- km/h";
}

String GNSSModule::getFormattedAltitude() {
    if (gps.altitude.isValid()) {
        char buffer[20];
        snprintf(buffer, sizeof(buffer), "%.1f m", gps.altitude.meters());
        return String(buffer);
    }
    return "--- m";
}

String GNSSModule::getFormattedCourse() {
    if (gps.course.isValid()) {
        char buffer[20];
        snprintf(buffer, sizeof(buffer), "%.0f°", gps.course.deg());
        return String(buffer);
    }
    return "---°";
}

String GNSSModule::getFormattedSatellites() {
    if (gps.satellites.isValid()) {
        return String(gps.satellites.value());
    }
    return "0";
}

String GNSSModule::getFormattedDateTime() {
    if (gps.date.isValid() && gps.time.isValid()) {
        char buffer[30];
        snprintf(buffer, sizeof(buffer), "%04d-%02d-%02d %02d:%02d:%02d",
                gps.date.year(), gps.date.month(), gps.date.day(),
                gps.time.hour(), gps.time.minute(), gps.time.second());
        return String(buffer);
    }
    return "----/--/-- --:--:--";
}

// Global function implementations
void gnss_begin(uint32_t baud, int rx, int tx) {
    gnssModule.begin(baud, rx, tx);
}

void gnss_attach_ui(GnssUi ui) {
    gnssModule.attachUI(ui);
}

void gnss_update() {
    gnssModule.update();
}