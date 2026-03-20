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
    
    
    Session():id(current_id){
        gpsfile="/id."+String(id)+"_gps.json";
        stepfile="/id."+String(id)+"_step.json";
    }
    Session(float l, float ln, const char* ts) 
        : id(current_id), lat(l), lon(ln){
        strlcpy(timestamp, ts, sizeof(timestamp));
    }
    ~Session()=default;

    void startNewSession() {
        current_id++; 
        writeFile(LITTLEFS, gpsfile.c_str(), "[\n");
        writeFile(LITTLEFS, stepfile.c_str(), "{");
    }

    void update_session(float lat, float lon, const char* ts){
        lat=lat; lon=lon; strlcpy(this->timestamp, ts, sizeof(this->timestamp));
    }
    

};


#endif //_SESSION_H_

