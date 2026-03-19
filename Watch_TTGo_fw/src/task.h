#ifndef _TASK_H_
#define _TASK_H_

#include "config.h"





void startSensors() {
    watch->trunOnGPS();           // Power up the GPS module
    sensor->enableAccel();        // Power up the Accelerometer
    sensor->resetStepCounter();   // Reset hardware counter
}

void stopSensors() {
    sensor->disableAccel();
    watch->turnOffGPS();
}

void killHikTasks(){
    stopSensors();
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
    vTaskDelay(pdMS_TO_TICKS(500));
    if (xStorageTaskHandle != NULL) {
        vTaskDelete(xStorageTaskHandle); // Kill the task
        xStorageTaskHandle = NULL;       // Reset handle to prevent accidental reuse
    }
}

void suspendHikTasks() {
    // Freeze the tasks
    if (xGPSTaskHandle != NULL) vTaskSuspend(xGPSTaskHandle);
    if (xStepTaskHandle != NULL) vTaskSuspend(xStepTaskHandle);
    if (xDisplayHikeStatusTaskHandle != NULL) vTaskSuspend(xDisplayHikeStatusTaskHandle);
    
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
}


void vStatusTask(void *pvParameters) {
    char statusBuf[64];
    
    for (;;) {
        // 1. Get Data from Hardware
        int battery = watch->power->getBattPercentage();
        // Format: HH:MM:SS
        String currentTime = watch->rtc->formatDateTime(PCF_TIMEFORMAT_HMS);

        // 2. Draw to Screen (Top Bar)
        // We use a small fillRect first to clear just the top area (prevent flicker)
        if (xSemaphoreTake(xTFTMutex, portMAX_DELAY) == pdTRUE) {
            watch->tft->fillRect(0, 0, 240, 25, TFT_DARKGREY); 
            watch->tft->setTextFont(2);
            watch->tft->setTextColor(TFT_WHITE);
        
            // Print Time in center, Battery on the right
            snprintf(statusBuf, sizeof(statusBuf), "%s          Batt: %d%%", currentTime.c_str(), battery);
            watch->tft->drawString(statusBuf, 10, 5);
            xSemaphoreGive(xTFTMutex);
            // 3. Refresh Rate (1 second is plenty!)
            vTaskDelay(pdMS_TO_TICKS(1000));
        }
    }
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