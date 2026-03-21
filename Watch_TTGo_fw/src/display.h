#ifndef _DISPLAY_H_
#define _DISPLAY_H_

#include "config.h"


void drawStartButton() {
    if (xSemaphoreTake(xTFTMutex, portMAX_DELAY) == pdTRUE) {
        watch->tft->fillScreen(TFT_BLACK);
        
        // Aesthetic Button: Centered horizontally, placed in the lower-middle
        // x: 30, y: 140, width: 180, height: 60
        watch->tft->fillRoundRect(30, 140, 180, 60, 10, TFT_GREEN);
        
        watch->tft->setTextColor(TFT_BLACK);
        watch->tft->setTextDatum(MC_DATUM); // Center text alignment
        watch->tft->drawString("START HIKE", 120, 170, 4);
        watch->tft->setTextDatum(TL_DATUM); // Reset to top-left for other tasks
        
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



// Update your icon function to draw on the sprite instead of the tft
void drawLocationIconSprite(int16_t x, int16_t y, uint16_t color) {
    statusBar->fillCircle(x, y - 4, 5, color);
    statusBar->fillCircle(x, y - 4, 2, TFT_DARKGREY);
    statusBar->fillTriangle(x - 5, y - 4, x + 5, y - 4, x, y + 6, color);
}

void drawLocationIcon(int16_t x, int16_t y, uint16_t color) {
    // Top circle
    watch->tft->fillCircle(x, y - 4, 5, color);
    // Hole in the middle
    watch->tft->fillCircle(x, y - 4, 2, TFT_DARKGREY);
    // Bottom triangle (the "point")
    watch->tft->fillTriangle(x - 5, y - 4, x + 5, y - 4, x, y + 6, color);
}

#endif //_DISPLAY_H_
