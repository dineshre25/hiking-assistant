#ifndef _GPS_H_
#define _GPS_H_

#include "config.h"

/**
 * @brief Probes the GNSS module.
 * @return true if detected, false otherwise.
 */
bool Quectel_L76X_Probe();

/**
 * @brief Checks if the GPS is ready.
 * @return true if GPS is ready, false otherwise.
 */
bool probe_gps();

#endif //_GPS_H_
