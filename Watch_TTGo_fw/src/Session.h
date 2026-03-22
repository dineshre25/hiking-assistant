#ifndef _SESSION_H_
#define _SESSION_H_

#include "config.h"

class Session {
public:
    static uint32_t current_id;
    
    uint32_t id;
    char gpsfile[32];   // FIXED: Safe for FreeRTOS Queues
    char stepfile[32]; // FIXED: Safe for FreeRTOS Queues
    double lat;
    double lon;
    char timestamp[25];
    char start_time[25]; 
    
    Session():id(current_id){
        snprintf(gpsfile, sizeof(gpsfile), "/id.%u_gps.json", id);
        snprintf(stepfile, sizeof(stepfile), "/id.%u_step.json", id);
    }
    
    Session(float l, float ln, const char* ts) 
        : id(current_id), lat(l), lon(ln){
        snprintf(gpsfile, sizeof(gpsfile), "/id.%u_gps.json", id);
        snprintf(stepfile, sizeof(stepfile), "/id.%u_step.json", id);
        strlcpy(timestamp, ts, sizeof(timestamp));
    }
    
    ~Session()=default;

    void startNewSession(const char* start_ts) {
        current_id++; 

        File f = LITTLEFS.open("/last_id.txt", FILE_WRITE);
        if (f) {
            f.print(current_id);
            f.close();
        }

        id = current_id; 
        snprintf(gpsfile, sizeof(gpsfile), "/id.%u_gps.json", id);
        snprintf(stepfile, sizeof(stepfile), "/id.%u_step.json", id);
        
        strlcpy(start_time, start_ts, sizeof(start_time));
        
        char buffer[64];
        snprintf(buffer, sizeof(buffer), "{ \"session_id\": %u, \"coords\": [", id);
        writeFile(LITTLEFS, gpsfile, buffer);
        Serial.printf("Session ID: %u\n", id);

    }

    void update_session(float l, float ln, const char* ts){
        lat = l; 
        lon = ln; 
        strlcpy(this->timestamp, ts, sizeof(this->timestamp));
    }

    static void loadLastSessionId() {
        if (LITTLEFS.exists("/last_id.txt")) {
            File f = LITTLEFS.open("/last_id.txt", FILE_READ);
            if (f) {
                String idStr = f.readString();
                Session::current_id = idStr.toInt();
                f.close();
                Serial.printf("Restored Session ID: %u\n", Session::current_id);
            }
        } else {
            Session::current_id = 0;
            Serial.println("No previous ID found, starting at 0");
        }
    }
};

#endif //_SESSION_H_