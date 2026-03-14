#ifndef WatchObj
#define WatchObj

#include "config.h"

// Bluetooth Serial object
BluetoothSerial SerialBT;

// Watch objects
TTGOClass *watch;
TFT_eSPI *tft;
BMA *sensor;
SemaphoreHandle_t xGuiSemaphore;

//GPS
TinyGPSPlus *gps = nullptr;
HardwareSerial *GNSS = NULL;

#endif 