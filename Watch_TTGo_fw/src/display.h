#ifndef _DISPLAY_H_
#define _DISPLAY_H_

#include "config.h"


/**
 * @brief Draws the start button.
 */
void drawStartButton();

/**
 * @brief Draws the storage full feedback.
 */
void drawStorageFull();

/**
 * @brief Draws the activity GUI.
 */
void drawActivityGUI();

/**
 * @brief Draws the paused GUI.
 */
void drawPausedGUI();

/**
 * @brief Draws the session saved feedback.
 */
void drawFeedback();

/**
 * @brief Draws the GPS status icon.
 * @param x The x-coordinate.
 * @param y The y-coordinate.
 * @param color The color of the icon.
 */
void drawLocationIconSprite(int16_t x, int16_t y, uint16_t color);


#endif //_DISPLAY_H_