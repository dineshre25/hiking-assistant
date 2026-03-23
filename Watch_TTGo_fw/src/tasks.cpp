
#include "tasks.h"

void vStepTask(void *pvParameters){
    const TickType_t xFrequency = pdMS_TO_TICKS(4000); 
    TickType_t xLastWakeTime = xTaskGetTickCount();
    for(;;){
        vTaskDelayUntil(&xLastWakeTime, xFrequency);
        if (step_irq) {
            step_irq = false;
            bool  rlst;
            do {
                rlst = sensor->readInterrupt();
                if(!rlst) vTaskDelay(pdMS_TO_TICKS(10));
            } while (!rlst);
            if (sensor->isStepCounter()) step=sensor->getCounter();
            dist=step*0.000762;
        }
    }
}

void vGPSTask(void *pvParameters) {
    const TickType_t xFrequency = pdMS_TO_TICKS(5000);
    TickType_t xLastWakeTime = xTaskGetTickCount();
    static bool timeSynced = false;

    while(!probe_gps()){
        vTaskDelay(pdMS_TO_TICKS(500));
    }

    if(xGNSSTaskHandle == NULL){
        xTaskCreate(vGNSSTask, "GNSSTask", 2048, NULL, 2, &xGNSSTaskHandle);
    }else vTaskResume(xGNSSTaskHandle);


    for (;;) {
        vTaskDelayUntil(&xLastWakeTime, xFrequency);
        gpsSats = gps->satellites.value();

        // Handle RTC Sync with SANITY CHECK
        if (!timeSynced && gpsSats >= 3 && gps->time.isValid() && gps->date.isValid()) {
            int year = gps->date.year();

            // Only sync if the year makes sense (Finland 2026)
            if (year >= 2025 && year <= 2030) {
                int month = gps->date.month();
                int day = gps->date.day();
                int hour = gps->time.hour() + 2; // Finland Offset
                int min = gps->time.minute();
                int sec = gps->time.second();

                if (hour >= 24) { hour -= 24; day += 1; }

                watch->rtc->setDateTime(year, month, day, hour, min, sec);
                timeSynced = true;
                Serial.printf("RTC Synced to GPS! Date: %02d/%02d/%04d\n", day, month, year);
            } else {
                Serial.println("GPS Time Invalid, waiting for better fix...");
            }
        }

        double lat = 0.0, lon = 0.0;
        char timeStr[25];
        if (gps->location.isValid()) {
            gpsReady = 2;
            lat = gps->location.lat();
            lon = gps->location.lng();
            snprintf(timeStr, sizeof(timeStr), "%04d-%02d-%02d %02d:%02d:%02d",
                     gps->date.year(), gps->date.month(), gps->date.day(),
                     gps->time.hour() + 2, gps->time.minute(), gps->time.second());
            current_session.update_session(lat, lon, timeStr);
            xQueueSend(xGPSQueue, &current_session, 0);
        } else {
            strlcpy(timeStr, watch->rtc->formatDateTime(), sizeof(timeStr));
        }
    }
}

void vGNSSTask(void *pvParameters) {
    for(;;){
        while (GNSS->available()) {
            int r = GNSS->read();
            Serial.write(r);
            gps->encode(r); 
        }  
        vTaskDelay(pdMS_TO_TICKS(20));
    }
}

void vStorageTask(void *pvParameters) {
    Session dataPoint;
    char buffer[256];
    uint32_t last_processed_id = 0; 

    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(500)); 
        if (xQueueReceive(xGPSQueue, &dataPoint, portMAX_DELAY) == pdPASS) {

            float usage = Session::getStorageUsage();

            // CRITICAL: 100% Full - Emergency Stop
            if (usage >= 98.0f) {
                state = STOP_HIK; 
                Serial.println("!!! STORAGE FULL - EMERGENCY STOP !!!");
                continue; 
            }

            if (dataPoint.id != last_processed_id) {
                snprintf(buffer, sizeof(buffer),
                         "  {\"lat\": %.6f, \"lon\": %.6f, \"timestamp\": \"%s\"}",
                         dataPoint.lat, dataPoint.lon, dataPoint.timestamp);
                last_processed_id = dataPoint.id;
            } else {
                snprintf(buffer, sizeof(buffer),
                         ",{\"lat\": %.6f, \"lon\": %.6f, \"timestamp\": \"%s\"}",
                         dataPoint.lat, dataPoint.lon, dataPoint.timestamp);
            }
            appendFile(LITTLEFS, dataPoint.gpsfile, buffer); 

            char metaBuffer[256];
            uint32_t durationSec = totalActiveMillis / 1000;
            snprintf(metaBuffer, sizeof(metaBuffer),
                     "{ \"session_id\": %u, \"start_time\": \"%s\", \"stop_time\": \"%s\", \"duration\": %u, \"steps\": %u, \"distance\": %.2f}",
                     dataPoint.id, dataPoint.start_time, dataPoint.timestamp, durationSec, step, dist);
            writeFile(LITTLEFS, dataPoint.stepfile, metaBuffer);
        }
    }
}

void vDisplayHikeStatusTask(void *pvParameters) {
    for (;;) {
        if (state == START_HIK && displayIsOn) {
            uint32_t currentSessionMs = totalActiveMillis + (millis() - lastResumeTime);
            uint32_t tSecs = currentSessionMs / 1000;

            if (xSemaphoreTake(xTFTMutex, portMAX_DELAY) == pdTRUE) {
                watch->tft->setTextFont(4);
                watch->tft->setTextColor(TFT_WHITE, TFT_BLACK); 

                watch->tft->setCursor(45, 70);
                watch->tft->printf("Steps: %u       ", step);

                watch->tft->setCursor(45, 100);
                watch->tft->printf("Dist: %.2f km   ", dist);

                watch->tft->setCursor(45, 130);
                watch->tft->printf("Time: %02u:%02u:%02u   ", (tSecs/3600), (tSecs%3600)/60, (tSecs%60));

                xSemaphoreGive(xTFTMutex);
            }
        }
        vTaskDelay(pdMS_TO_TICKS(900)); 
    }
}

void vStatusTask(void *pvParameters) {
    char statusBuf[64];
    static bool toggle = true;
    for (;;) {
        if(displayIsOn){
            RTC_Date now = watch->rtc->getDateTime();
            int battery = watch->power->getBattPercentage();
            bool isCharging = watch->power->isChargeing();
            if (battery > 100) battery = 0;

            if (xSemaphoreTake(xTFTMutex, portMAX_DELAY) == pdTRUE) {
                // Draw Top Bar Sprite
                statusBar->fillRect(0, 0, 240, 25, TFT_DARKGREY);
                statusBar->setTextFont(2);
                statusBar->setTextColor(TFT_WHITE);

                if (state == START_HIK || state == PAUSED_HIK) {
                    // ACTIVITY TOP BAR: Show Time + Date + Battery + Satellites
                    snprintf(statusBuf, sizeof(statusBuf), "%02d:%02d  %02d/%02d  B:%d%%%s  S:%u",
                            now.hour, now.minute, now.day, now.month, battery, isCharging ? "+" : "", gpsSats);
                    statusBar->drawString(statusBuf, 2, 5);
                    
                    // GPS Icon Stages
                    uint16_t gpsColor = (gpsReady == 2) ? TFT_GREEN : (gpsReady == 1 && toggle ? TFT_GREEN : (toggle ? TFT_BLUE : TFT_DARKGREY));
                    drawLocationIconSprite(215, 12, gpsColor);
                } 
                else if (state == IDLE) {
                    // IDLE TOP BAR: Show only Date and Battery
                    snprintf(statusBuf, sizeof(statusBuf), "%02d/%02d/%04d   B:%d%%%s", 
                             now.day, now.month, now.year, battery, isCharging ? "+" : "");
                    statusBar->drawString(statusBuf, 2, 5);

                    // CENTER CLOCK (Only in IDLE)
                    watch->tft->setTextColor(TFT_WHITE, TFT_BLACK); 
                    watch->tft->setTextDatum(MC_DATUM); 
                    
                    char bigTime[10];
                    snprintf(bigTime, sizeof(bigTime), "%02d:%02d", now.hour, now.minute);
                    
                    watch->tft->drawString(bigTime, 120, 85, 7); 
                    watch->tft->setTextDatum(TL_DATUM); // Reset datum

                    // BLUETOOTH ICON LOGIC (Only in IDLE)
                    int iconX = 210;
                    if (btState == 1) { // SEARCHING
                        statusBar->setTextColor(toggle ? TFT_BLUE : TFT_DARKGREY, TFT_DARKGREY);
                        statusBar->drawString("BT", iconX, 5, 2);
                    } else if (btState == 2) { // CONNECTED
                        statusBar->setTextColor(TFT_GREEN, TFT_DARKGREY);
                        statusBar->drawString("BT", iconX, 5, 2);
                    } else if (btState == 0) { // OFF
                        statusBar->setTextColor(TFT_RED, TFT_DARKGREY);
                        statusBar->drawString("BT", iconX, 5, 2);
                    }
                }

                statusBar->pushSprite(0, 0);
                toggle = !toggle;
                xSemaphoreGive(xTFTMutex);
            }
        }
        vTaskDelay(pdMS_TO_TICKS(500));
    }
}

void xBTTask(void *pvParameters) {
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(30000));
        
        SerialBT.begin("HikeWatchC");
        btState=1;
        Serial.printf("Start advertising \n");

        uint32_t start = millis();
        while (millis() - start < 5000) {

            if(bt_check_handshake()){
                Serial.printf("Connected \n");
                btState=2;
                bt_sync_all("/");
                vTaskDelay(pdMS_TO_TICKS(2000));
                SerialBT.disconnect();
                Serial.printf("Sync done \n");
                SerialBT.end();
                btState=0;
                vTaskSuspend(xBTTaskHandle);
                break;
            }
        }
        SerialBT.disconnect();
        SerialBT.end();
        btState=0;
        Serial.printf("BT Off \n");
    }
}

void startHikTasks() {
    startSensors();
    if (xGPSTaskHandle == NULL) {
        xTaskCreate(
                vGPSTask,               // Function name
                "GPSTask",              // Name for debugging
                4096,                   // Stack size (bytes)
                NULL,                   // Parameter to pass
                2,                      // Priority (higher = more urgent)
                &xGPSTaskHandle     // Pointer to the handle
            );
    }else vTaskResume(xGPSTaskHandle);

    if (xStepTaskHandle == NULL) {
        xTaskCreate(vStepTask, "StepTask", 2048, NULL, 2, &xStepTaskHandle);
    }else vTaskResume(xStepTaskHandle);

    if (xStorageTaskHandle == NULL) {
        xTaskCreate(vStorageTask, "StorageTask", 4096, NULL, 2, &xStorageTaskHandle);
    }else vTaskResume(xStorageTaskHandle);

    if (xDisplayHikeStatusTaskHandle == NULL) {
        xTaskCreate(vDisplayHikeStatusTask, "DisplayHikeStatusTask", 2048, NULL, 1, 
                                    &xDisplayHikeStatusTaskHandle);
    } else vTaskResume(xDisplayHikeStatusTaskHandle);
}

void killHikTasks(){
    if (xGPSTaskHandle != NULL) {
        vTaskDelete(xGPSTaskHandle); // Kill the task
        xGPSTaskHandle = NULL;       // Reset handle to prevent accidental reuse
    }
    if (xStepTaskHandle != NULL) {
        vTaskDelete(xStepTaskHandle); 
        xStepTaskHandle = NULL;       
    }
    if (xDisplayHikeStatusTaskHandle != NULL) {
        vTaskDelete(xDisplayHikeStatusTaskHandle); 
        xDisplayHikeStatusTaskHandle = NULL;       
    }
    if(xGNSSTaskHandle != NULL){
        vTaskDelete(xGNSSTaskHandle); 
        xGNSSTaskHandle = NULL;       
    }
    vTaskDelay(pdMS_TO_TICKS(500));
    if (xStorageTaskHandle != NULL) {
        vTaskDelete(xStorageTaskHandle); 
        xStorageTaskHandle = NULL;    
    }
    stopSensors();
}

void StartBTTask(){
    if (xBTTaskHandle == NULL) {
        xTaskCreate(xBTTask, "BTTask", 4096, NULL, 3, &xBTTaskHandle);
    }else {
        vTaskResume(xBTTaskHandle);
    }
}

void StopBTTask(){
    if (xBTTaskHandle != NULL) {
        vTaskDelete(xBTTaskHandle);
        xBTTaskHandle = NULL;
    }
}
