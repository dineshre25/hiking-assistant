#ifndef _DISPLAY_H_
#define _DISPLAY_H_

#include "config.h"
#include "WatchObj.h"

void drawStartButton() {
    tft->fillRect(40, 160, 160, 50, TFT_GREEN); // Draw a rectangle
    tft->setTextColor(TFT_BLACK);
    tft->drawString("START HIKE", 60, 175, 2); // Label the button
}

void handleTouchButtons() {
    int16_t x, y;
    if (watch->getTouch(x, y)) { // Returns true if screen is touched
        // If state is IDLE, check the "START" button area
        if (state == IDLE) {
            if (x >= 40 && x <= 200 && y >= 160 && y <= 210) {
                state = ACTIVITY; // SWITCH STATE
                Serial.println("State Changed to ACTIVITY via Touch");
            }
        }
        // If state is ACTIVITY, you could check for a "STOP" button area
        else if (state == ACTIVITY) {
            if (x >= 40 && x <= 200 && y >= 160 && y <= 210) {
                state = IDLE; // SWITCH STATE
                Serial.println("State Changed to IDLE via Touch");
            }
        }
    }
}


#endif //_DISPLAY_H_
