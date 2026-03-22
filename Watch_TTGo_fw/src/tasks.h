#ifndef _TASKS_H_
#define _TASKS_H_

#include "config.h"
#include "system.h"
#include "display.h"
#include "gps.h"
#include "bluetooth_sync.h"

extern Session current_session;

// Task implementations
/** @brief Step counting task. */
void vStepTask(void *pvParameters);

/** @brief GPS processing task. */
void vGPSTask(void *pvParameters);

/** @brief Raw GNSS data reading task. */
void vGNSSTask(void *pvParameters);

/** @brief Data storage task. */
void vStorageTask(void *pvParameters);

/** @brief Hike display task. */
void vDisplayHikeStatusTask(void *pvParameters);

/** @brief Status bar rendering task. */
void vStatusTask(void *pvParameters);

/** @brief Bluetooth synchronization task. */
void xBTTask(void *pvParameters);

// Task Management functions
/** @brief Starts all hiking tasks. */
void startHikTasks();

/** @brief Kills all hiking tasks. */
void killHikTasks();

/** @brief Starts the Bluetooth task. */
void StartBTTask();

/** @brief Stops the Bluetooth task. */
void StopBTTask();


#endif //_TASKS_H_