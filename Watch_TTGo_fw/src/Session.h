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
    char start_time[25];  // Session start timestamp (SRS format)


    Session():id(current_id){
        gpsfile="/id."+String(id)+"_gps.json";
        stepfile="/id."+String(id)+"_step.json";
        start_time[0] = '\0';
    }
    Session(float l, float ln, const char* ts)
        : id(current_id), lat(l), lon(ln){
        strlcpy(timestamp, ts, sizeof(timestamp));
        start_time[0] = '\0';
    }
    ~Session()=default;

    void startNewSession() {
        current_id++;
        // GPS file: start with header, coords appended later, closed on stop
        char header[64];
        snprintf(header, sizeof(header), "{\"session_id\": %u, \"coords\": [\n", id);
        writeFile(LITTLEFS, gpsfile.c_str(), header);
        // Step file: placeholder, overwritten on each update and on stop
        writeFile(LITTLEFS, stepfile.c_str(), "{}");
    }

    void update_session(float lat, float lon, const char* ts){
        lat=lat; lon=lon; strlcpy(this->timestamp, ts, sizeof(this->timestamp));
    }
    

};


#endif //_SESSION_H_

