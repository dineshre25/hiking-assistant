#ifndef _CONFIG_H_
#define _CONFIG_H_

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

// Bluetooth Serial object
BluetoothSerial SerialBT;
extern uint8_t btState;

// Watch objects
TTGOClass *watch;
TFT_eSPI *tft;
BMA *sensor;
SemaphoreHandle_t xGuiSemaphore;

//GPS
TinyGPSPlus *gps = nullptr;
HardwareSerial *GNSS = NULL;
extern uint8_t gpsReady;

//FSM state
enum SystemState { IDLE, START_HIK, PAUSED_HIK ,STOP_HIK}; // to complete

// Tasks
TaskHandle_t xGPSTaskHandle = NULL;
TaskHandle_t xStepTaskHandle = NULL;
TaskHandle_t xStorageTaskHandle = NULL;
TaskHandle_t xDisplayHikeStatusTaskHandle = NULL;
TaskHandle_t xGNSSTaskHandle= NULL;
TaskHandle_t xBTTaskHandle = NULL;


// Bluetooth sync task handle (used by bluetooth.h)
extern BluetoothSerial SerialBT;

//semaphore
SemaphoreHandle_t xTFTMutex = NULL;

// Display
extern TFT_eSprite *statusBar;




#endif //_CONFIG_H_