#include "display.h"


void drawStartButton() {
    if (xSemaphoreTake(xTFTMutex, portMAX_DELAY) == pdTRUE) {
        watch->tft->fillScreen(TFT_BLACK);
        watch->tft->fillRoundRect(30, 140, 180, 60, 15, TFT_GREEN);
        watch->tft->setTextColor(TFT_BLACK);
        watch->tft->setTextDatum(MC_DATUM); // Center alignment
        watch->tft->drawString("START HIKE", 120, 170, 4);
        watch->tft->setTextDatum(TL_DATUM); // Reset alignment
        
        xSemaphoreGive(xTFTMutex);
    }     
}

void drawStorageFull(){
    if(xSemaphoreTake(xTFTMutex, portMAX_DELAY) == pdTRUE){
        watch->tft->fillScreen(TFT_BLACK);
        watch->tft->fillRoundRect(30, 140, 180, 60, 10, TFT_DARKGREY);
        watch->tft->setTextColor(TFT_WHITE);
        watch->tft->setTextDatum(MC_DATUM);
        watch->tft->drawString("STORAGE FULL", 120, 170, 4);
        watch->tft->setTextColor(TFT_RED);
        watch->tft->drawString("Sync with RPi", 120, 100, 4);
        watch->tft->drawString("to clear space", 120, 125, 2);
        watch->tft->setTextDatum(TL_DATUM); // Reset 
        xSemaphoreGive(xTFTMutex);
    }
    
}

void drawActivityGUI() {
    if (xSemaphoreTake(xTFTMutex, portMAX_DELAY) == pdTRUE) {
        watch->tft->fillScreen(TFT_BLACK);
        
        // Draw PAUSE Button (Yellow) - Left Side
        watch->tft->fillRect(20, 180, 90, 50, TFT_YELLOW); 
        watch->tft->setTextColor(TFT_BLACK);
        watch->tft->drawString("PAUSE", 35, 195, 2);

        // Draw STOP Button (Red) - Right Side
        watch->tft->fillRect(130, 180, 90, 50, TFT_RED); 
        watch->tft->setTextColor(TFT_WHITE);
        watch->tft->drawString("STOP", 155, 195, 2);

        // Static Labels for Data
        watch->tft->setTextColor(TFT_WHITE, TFT_BLACK);
        watch->tft->drawString("ACTIVITY", 10, 30, 4);
        xSemaphoreGive(xTFTMutex);
    }
}

void drawPausedGUI() {
    if (xSemaphoreTake(xTFTMutex, portMAX_DELAY) == pdTRUE) {
        // Draw Paused Interface
        watch->tft->fillScreen(TFT_BLACK);
        watch->tft->setTextColor(TFT_YELLOW);
        watch->tft->drawString("PAUSED", 70, 80, 4);
                
        // Draw a "RESUME" button
        watch->tft->fillRect(40, 160, 160, 50, TFT_GREEN); 
        watch->tft->setTextColor(TFT_BLACK);
        watch->tft->drawString("RESUME", 85, 175, 2);
        xSemaphoreGive(xTFTMutex);
    }
}

void drawFeedback(){
    if (xSemaphoreTake(xTFTMutex, portMAX_DELAY) == pdTRUE) {
        watch->tft->fillScreen(TFT_BLACK);
        watch->tft->setTextColor(TFT_WHITE);
        watch->tft->drawString("Session Saved!", 45, 100, 4);
        vTaskDelay(pdMS_TO_TICKS(3000));
        xSemaphoreGive(xTFTMutex);
    }
}

void drawLocationIconSprite(int16_t x, int16_t y, uint16_t color) {
    statusBar->fillCircle(x, y - 4, 5, color);
    statusBar->fillCircle(x, y - 4, 2, TFT_DARKGREY);
    statusBar->fillTriangle(x - 5, y - 4, x + 5, y - 4, x, y + 6, color);
}
