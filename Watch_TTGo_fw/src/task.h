#ifndef _TASK_H_
#define _TASK_H_

#include "config.h"


void startSensors() {
    watch->trunOnGPS();
    watch->gps_begin();           // Power up the GPS module
    GNSS = watch->hwSerial;
    gps = watch->gps;
    sensor->enableAccel();        // Power up the Accelerometer
    sensor->resetStepCounter();   // Reset hardware counter
}

void stopSensors() {
    sensor->disableAccel();
    watch->turnOffGPS();
    gpsReady = 0;
}

void killHikTasks(){
    if (xGPSTaskHandle != NULL) {
        vTaskDelete(xGPSTaskHandle); // Kill the task
        xGPSTaskHandle = NULL;       // Reset handle to prevent accidental reuse
    }
    if (xStepTaskHandle != NULL) {
        vTaskDelete(xStepTaskHandle); // Kill the task
        xStepTaskHandle = NULL;       // Reset handle to prevent accidental reuse
    }
    if (xDisplayHikeStatusTaskHandle != NULL) {
        vTaskDelete(xDisplayHikeStatusTaskHandle); // Kill the task
        xDisplayHikeStatusTaskHandle = NULL;       // Reset handle to prevent accidental reuse
    }
    if(xGNSSTaskHandle != NULL){
        vTaskDelete(xGNSSTaskHandle); // Kill the task
        xGNSSTaskHandle = NULL;       // Reset handle to prevent accidental reuse
    }
    vTaskDelay(pdMS_TO_TICKS(500));
    if (xStorageTaskHandle != NULL) {
        vTaskDelete(xStorageTaskHandle); // Kill the task
        xStorageTaskHandle = NULL;       // Reset handle to prevent accidental reuse
    }
    stopSensors();
}

void suspendHikTasks() {
    // Freeze the tasks
    if (xGPSTaskHandle != NULL) vTaskSuspend(xGPSTaskHandle);
    if (xStepTaskHandle != NULL) vTaskSuspend(xStepTaskHandle);
    if (xDisplayHikeStatusTaskHandle != NULL) vTaskSuspend(xDisplayHikeStatusTaskHandle);
    if(xGNSSTaskHandle != NULL) vTaskSuspend(xGNSSTaskHandle);
    
    // Turn off hardware to save power while paused
    stopSensors(); 
}

void resumeHikTasks() {
    // Turn hardware back on
    startSensors();
    
    // Unfreeze the tasks
    if (xGPSTaskHandle != NULL) vTaskResume(xGPSTaskHandle);
    if (xStepTaskHandle != NULL) vTaskResume(xStepTaskHandle);
    if(xDisplayHikeStatusTaskHandle != NULL) vTaskResume(xDisplayHikeStatusTaskHandle);
    if(xGNSSTaskHandle != NULL) vTaskResume(xGNSSTaskHandle);
}


void wipeAllData() {
    watch->tft->fillScreen(TFT_RED);
    watch->tft->drawString("Formatting FS...", 20, 100, 4);
    
    // This completely wipes the LittleFS partition and recreates the structure
    if(LITTLEFS.format()) {
        Serial.println("LittleFS Formatted Successfully");
        watch->tft->fillScreen(TFT_GREEN);
        watch->tft->drawString("Wipe Complete", 20, 100, 4);
    } else {
        Serial.println("LittleFS Format Failed");
    }
    delay(2000);
}

#endif //_TASK_H_