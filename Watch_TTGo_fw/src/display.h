#ifndef _DISPLAY_H_
#define _DISPLAY_H_

#include "config.h"


void drawStartButton() {
    if (xSemaphoreTake(xTFTMutex, portMAX_DELAY) == pdTRUE) {
        watch->tft->fillScreen(TFT_BLACK);
        watch->tft->setTextFont(4);
        watch->tft->setTextColor(TFT_WHITE, TFT_BLACK);
        tft->fillRect(0, 25, 240, 105, TFT_GREEN);
        tft->setTextColor(TFT_BLACK);
        tft->drawString("START", 75, 60, 4);
        tft->drawString("HIKE", 85, 90, 4);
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

void handleTouchButtons(SystemState &state) {
    int16_t x, y;
    if (watch->getTouch(x, y)) { // Returns true if screen is touched
        // If state is IDLE, check the "START" button area
        if (state == IDLE) {
            if (x >= 40 && x <= 200 && y >= 160 && y <= 210) {
                state = START_HIK; // SWITCH STATE
                Serial.println("State Changed to ACTIVITY via Touch");
            }
        }
        // If state is ACTIVITY, you could check for a "STOP" button area
        else if (state == START_HIK) {
            if (x >= 40 && x <= 200 && y >= 160 && y <= 210) {
                state = STOP_HIK; // SWITCH STATE
                Serial.println("State Changed to IDLE via Touch");
            }
        }
    }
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
