#ifndef _CONFIG_H_
#define _CONFIG_H_

#define ENABLE_DEBUG 0  // Set to 1 to see logs, 0 for maximum hiking performance

#if ENABLE_DEBUG
  #define LOG_PRINTF(...) Serial.printf(__VA_ARGS__)
  #define LOG_LN(x)       Serial.println(x)
  #define LOG_P(x)        Serial.print(x)
#else
  #define LOG_PRINTF(...) // Automatically deleted by compiler
  #define LOG_LN(x)       
  #define LOG_P(x)        
#endif

#include <Arduino.h>

// => Hardware select
#define LILYGO_WATCH_2020_V2             //To use T-Watch2020 V2, please uncomment this line
//#define LILYGO_WATCH_2020_V3           //To use T-Watch2020 V2, please uncomment this line
#include <LilyGoWatch.h>

#include "BluetoothSerial.h"
#include <stdio.h>
#include <stdlib.h>
#include <cmath>
#include "utils.h"
#include "Session.h"

// FSM state
enum SystemState { IDLE, START_HIK, PAUSED_HIK, STOP_HIK };

// --- EXTERN GLOBAL VARIABLES (Instantiated in main.cpp) ---
extern TTGOClass *watch;
extern TFT_eSPI *tft;
extern BMA *sensor;
extern TFT_eSprite *statusBar;
extern BluetoothSerial SerialBT;
extern TinyGPSPlus *gps;
extern HardwareSerial *GNSS;

extern volatile SystemState state;
extern SystemState lastState;
extern uint8_t btState;
extern uint8_t gpsReady;
extern volatile uint32_t gpsSats;
extern volatile uint32_t step;
extern volatile float dist;

extern uint32_t lastActivityTime;
extern const uint32_t screenTimeout;
extern bool displayIsOn;
extern uint32_t totalActiveMillis;
extern uint32_t lastResumeTime;
extern volatile bool irqButton;
extern volatile bool step_irq;

// FreeRTOS Handles
extern SemaphoreHandle_t xTFTMutex;
extern QueueHandle_t xGPSQueue;

extern TaskHandle_t xGPSTaskHandle;
extern TaskHandle_t xStepTaskHandle;
extern TaskHandle_t xStorageTaskHandle;
extern TaskHandle_t xDisplayHikeStatusTaskHandle;
extern TaskHandle_t xGNSSTaskHandle;
extern TaskHandle_t xBTTaskHandle;


#endif //_CONFIG_H_