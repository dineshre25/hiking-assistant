#ifndef _SYSTEM_H_
#define _SYSTEM_H_

#include "config.h"

/**
 * @brief Initializes the power management chip.
 */
void initPower();

/**
 * @brief Initializes the watch hardware.
 */
void initHikeWatch();

/**
 * @brief Starts the sensors.
 */
void startSensors();

/**
 * @brief Stops the sensors.
 */
void stopSensors();

#endif //_SYSTEM_H_
