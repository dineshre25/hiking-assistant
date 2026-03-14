#ifndef _SESSION_H_
#define _SESSION_H_

#include "config.h"

class Session {
public:
    static uint32_t current_id;
    
    uint32_t id;
    String gpsfile;
    String stepfile;
    float lat;
    float lon;
    char timestamp[25];
    uint32_t step_count;
    
    
    Session():id(current_id){
        gpsfile="/id."+String(id)+"gps.json";
        stepfile="/id."+String(id)+"step.json";
    }
    Session(float l, float ln, uint32_t s, const char* ts) 
        : id(current_id), lat(l), lon(ln), step_count(s) {
        strlcpy(timestamp, ts, sizeof(timestamp));
    }
    ~Session()=default;

    void startNewSession() {
        current_id++; 
        writeFile(LITTLEFS, gpsfile.c_str(), "[\n");
        writeFile(LITTLEFS, stepfile.c_str(), "{");
    }

    void update_session(float lat, float lon, char timestamp[25], uint32_t step){
        lat=lat; lon=lon; timestamp=timestamp; step_count=step;
    }
    

};


#endif //_SESSION_H_

