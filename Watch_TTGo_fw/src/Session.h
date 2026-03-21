#ifndef _SESSION_H_
#define _SESSION_H_

#include "config.h"

class Session {
public:
    static uint32_t current_id;
    
    uint32_t id;
    String gpsfile;
    String stepfile;
    double lat;
    double lon;
    char timestamp[25];
    char start_time[25]; // Added to store the start time
    
    Session():id(current_id){
        gpsfile="/id."+String(id)+"_gps.json";
        stepfile="/id."+String(id)+"_step.json";
    }
    
    Session(float l, float ln, const char* ts) 
        : id(current_id), lat(l), lon(ln){
        strlcpy(timestamp, ts, sizeof(timestamp));
    }
    
    ~Session()=default;

    // Modified to accept start time and format JSON header
    void startNewSession(const char* start_ts) {
        current_id++; 

        File f = LITTLEFS.open("/last_id.txt", FILE_WRITE);
        if (f) {
            f.print(current_id);
            f.close();
        }

        id = current_id; // Update local instance ID
        gpsfile = "/id."+String(id)+"_gps.json";
        stepfile = "/id."+String(id)+"_step.json";
        
        strlcpy(start_time, start_ts, sizeof(start_time));
        
        // Write the new JSON root object and array start
        char buffer[64];
        snprintf(buffer, sizeof(buffer), "{ \"session_id\": %u, \"coords\": [\n", id);
        writeFile(LITTLEFS, gpsfile.c_str(), buffer);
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

