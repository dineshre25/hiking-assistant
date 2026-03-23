#ifndef _SESSION_H_
#define _SESSION_H_

#include "config.h"

/**
 * @class Session
 * @brief Manages a hiking session.
 */
class Session {
public:
    static uint32_t current_id;
    
    uint32_t id;
    char gpsfile[32];   
    char stepfile[32]; 
    double lat;
    double lon;
    char timestamp[25];
    char start_time[25]; 
    
    /**
     * @brief Default constructor.
     */
    Session();

    /**
     * @brief Constructor with coordinates and timestamp.
     * @param l Latitude.
     * @param ln Longitude.
     * @param ts Timestamp.
     */
    Session(float l, float ln, const char* ts);

    ~Session() = default;

    /**
     * @brief Starts a new session.
     * @param start_ts The start time of the session.
     */
    void startNewSession(const char* start_ts);

    /**
     * @brief Updates the session's GPS coordinates and timestamp.
     * @param l New latitude.
     * @param ln New longitude.
     * @param ts New timestamp.
     */
    void update_session(float l, float ln, const char* ts);

    /**
     * @brief Loads the last session ID from flash.
     */
    static void loadLastSessionId();

    /**
     * @brief Calculates the current storage usage percentage.
     * @return The percentage of used storage (0.0 to 100.0).
     */
    static float getStorageUsage();
};

#endif //_SESSION_H_