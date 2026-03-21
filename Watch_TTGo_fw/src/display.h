#ifndef _DISPLAY_H_
#define _DISPLAY_H_

#include "config.h"


void drawStartButton() {
    
        watch->tft->fillScreen(TFT_BLACK);
        watch->tft->setTextFont(4);
        watch->tft->setTextColor(TFT_WHITE, TFT_BLACK);
        tft->fillRect(0, 25, 240, 105, TFT_GREEN);
        tft->setTextColor(TFT_BLACK);
        tft->drawString("START", 75, 60, 4);
        tft->drawString("HIKE", 85, 90, 4);
        
}

void drawActivityGUI() {
    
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
}

void drawPausedGUI() {
    
        // Draw Paused Interface
        watch->tft->fillScreen(TFT_BLACK);
        watch->tft->setTextColor(TFT_YELLOW);
        watch->tft->drawString("PAUSED", 70, 80, 4);
                
        // Draw a "RESUME" button
        watch->tft->fillRect(40, 160, 160, 50, TFT_GREEN); 
        watch->tft->setTextColor(TFT_BLACK);
        watch->tft->drawString("RESUME", 85, 175, 2);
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
