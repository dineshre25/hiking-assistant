#include "config.h"
#include "Session.h"
#include "gps.h"
#include "display.h"
#include "task.h"
#include "bluetooth.h"

// Initialize static member of session
uint32_t Session::current_id = 0;

//GPS variables
volatile uint32_t gpsSats = 0;
uint8_t gpsReady = 0;

// FSM states
volatile SystemState state = IDLE;
SystemState lastState = (SystemState)-1;

// Queue
QueueHandle_t xGPSQueue;

// Step count
volatile uint32_t step;
volatile float dist;
volatile bool step_irq=false;

//display timer
uint32_t lastActivityTime = 0;
const uint32_t screenTimeout = 30000; // 30 seconds
bool displayIsOn = true;
TFT_eSprite *statusBar;

//Hikking Duration
uint32_t totalActiveMillis = 0;
uint32_t lastResumeTime = 0;
//for pauses :
//totalActiveMillis += (millis() - lastResumeTime);
uint8_t btState=0;
Session current_session;

volatile bool irqButton = false;

bool sessionStored = false;
bool sessionSent = false;

uint32_t last = 0;
uint32_t updateTimeout = 0;

void initPower() {
    auto power = watch->power;
    power->adc1Enable(AXP202_VBUS_VOL_ADC1 | AXP202_VBUS_CUR_ADC1 |
                      AXP202_BATT_CUR_ADC1 | AXP202_BATT_VOL_ADC1, true);

    // Force power to the GPS L76K chip
    power->setPowerOutPut(AXP202_LDO4, true);
}

void initHikeWatch()
{
    // LittleFS
    if(!LITTLEFS.begin(FORMAT_LITTLEFS_IF_FAILED)){
        Serial.println("LITTLEFS Mount Failed");
        return;
    }

    // Stepcounter
    Acfg cfg;
    cfg.odr = BMA4_OUTPUT_DATA_RATE_100HZ;
    cfg.range = BMA4_ACCEL_RANGE_2G;
    cfg.bandwidth = BMA4_ACCEL_NORMAL_AVG4;
    cfg.perf_mode = BMA4_CONTINUOUS_MODE;

    // Configure IMU
    sensor->accelConfig(cfg);
    // Enable BMA423 step count feature
    sensor->enableAccel();
    sensor->enableFeature(BMA423_STEP_CNTR, true);
    // Reset steps
    sensor->resetStepCounter();

    // Turn on step interrupt
    pinMode(BMA423_INT1, INPUT);
    attachInterrupt(BMA423_INT1, [] {
        // Set interrupt to set irq value to 1
        step_irq = true;
    }, RISING);
    sensor->enableStepCountInterrupt();
    sensor->disableAccel();

    //RTC
    RTC_Date checkDate = watch->rtc->getDateTime();
    // If battery died OR year is corrupted (like 2092), force a reset
    if (!watch->rtc->isValid() || checkDate.year < 2025 || checkDate.year > 2030) {
        // Force baseline to today's date in Finland
        watch->rtc->setDateTime(2026, 3, 19, 13, 21, 22);
    }
    watch->rtc->syncToSystem();

    // Side button
    pinMode(AXP202_INT, INPUT_PULLUP);
    attachInterrupt(AXP202_INT, [] {
        irqButton = true;
    }, FALLING);

    //!Clear IRQ unprocessed first
    initPower();
    watch->power->enableIRQ(AXP202_PEK_SHORTPRESS_IRQ, true);
    watch->power->clearIRQ();

    //touch panel
    pinMode(TOUCH_INT, INPUT);

    return;
}


void vStepTask(void *pvParameters){
    const TickType_t xFrequency = pdMS_TO_TICKS(4000); 
    TickType_t xLastWakeTime = xTaskGetTickCount();
    sensor->enableAccel();
    sensor->resetStepCounter();
    for(;;){
        vTaskDelayUntil(&xLastWakeTime, xFrequency);
        if (step_irq) {
            step_irq = false;
            bool  rlst;
            do {
                rlst = sensor->readInterrupt();
                if(!rlst) vTaskDelay(pdMS_TO_TICKS(10)); // FIXED: Prevents Watchdog Freeze!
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

        // 3. Handle RTC Sync with SANITY CHECK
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
                Serial.println("GPS Time Invalid (Century Error), waiting for better fix...");
            }
        }

        double lat = 0.0, lon = 0.0;
        char timeStr[25];
        if (gps->location.isValid() && gps->location.isUpdated()) {
            gpsReady = 2;
            lat = gps->location.lat();
            lon = gps->location.lng();
            snprintf(timeStr, sizeof(timeStr), "%04d-%02d-%02d %02d:%02d:%02d",
                     gps->date.year(), gps->date.month(), gps->date.day(),
                     gps->time.hour() + 2, gps->time.minute(), gps->time.second());
        } else {
            strlcpy(timeStr, watch->rtc->formatDateTime(), sizeof(timeStr));
        }

        current_session.update_session(lat, lon, timeStr);
        xQueueSend(xGPSQueue, &current_session, 0);
    }
}

void vStorageTask(void *pvParameters) {
    Session dataPoint;
    char buffer[256];
    uint32_t last_processed_id = 0; 

    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(500)); 
        if (xQueueReceive(xGPSQueue, &dataPoint, portMAX_DELAY) == pdPASS) {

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
            appendFile(LITTLEFS, dataPoint.gpsfile, buffer); // FIXED string path

            char metaBuffer[256];
            uint32_t durationSec = totalActiveMillis / 1000;
            snprintf(metaBuffer, sizeof(metaBuffer),
                     "{ \"session_id\": %u, \"start_time\": \"%s\", \"stop_time\": \"%s\", \"duration\": %u, \"steps\": %u, \"distance\": %.2f}",
                     dataPoint.id, dataPoint.start_time, dataPoint.timestamp, durationSec, step, dist);
            writeFile(LITTLEFS, dataPoint.stepfile, metaBuffer); // FIXED string path
        }
    }
}

void vDisplayHikeStatusTask(void *pvParameters) {
    for (;;) {
        if (state == START_HIK && displayIsOn) {
            uint32_t currentSessionMs = totalActiveMillis + (millis() - lastResumeTime);
            uint32_t tSecs = currentSessionMs / 1000;

            if (xSemaphoreTake(xTFTMutex, portMAX_DELAY) == pdTRUE) {
                // FIXED: Removed fillRect. Added Background color and string padding!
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

                    // AESTHETIC CENTER CLOCK (Only in IDLE)
                    watch->tft->setTextColor(TFT_WHITE, TFT_BLACK); // Set background to black to prevent flicker
                    watch->tft->setTextDatum(MC_DATUM); // Center the clock
                    
                    char bigTime[10];
                    snprintf(bigTime, sizeof(bigTime), "%02d:%02d", now.hour, now.minute);
                    
                    // Font 7 is a large, aesthetic Seven-Segment style clock font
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


void setup()
{
    Serial.begin(115200);
    watch = TTGOClass::getWatch();
    watch->begin();
    watch->openBL();

    //Receive objects for easy writing
    tft = watch->tft;
    sensor = watch->bma;

    initHikeWatch();
    Session::loadLastSessionId();


    //PCT and time
    statusBar = new TFT_eSprite(watch->tft);
    statusBar->createSprite(240, 25);
    xTFTMutex = xSemaphoreCreateMutex();
    xTaskCreate(vStatusTask, "StatusBar", 4096, NULL, 1, NULL);

    //Init queue
    xGPSQueue = xQueueCreate(10, sizeof(Session));

    //display
    lastActivityTime = millis();

    // Enable the Power Key (PEK) Short Press Interrupt
    watch->power->enableIRQ(AXP202_PEK_SHORTPRESS_IRQ, true);
    watch->power->clearIRQ();

    state = IDLE;

    SerialBT.end();
    //wipeAllData();
}

void loop()
{
    vTaskDelay(pdMS_TO_TICKS(20));
    // Handle Power Button (PEK) Interrupt
    if (irqButton) {
        irqButton = false;
        watch->power->readIRQ();

        if (watch->power->isPEKShortPressIRQ()) {
            if (displayIsOn) {
                watch->closeBL(); // Turn off to save energy
                displayIsOn = false;
            } else {
                watch->openBL(); // Wake up
                displayIsOn = true;
                lastActivityTime = millis(); // Reset timer on wake
            }
        }
        watch->power->clearIRQ();
    }

    //Touch to wake up
    int16_t x, y;
    if (!displayIsOn && watch->getTouch(x, y)) {
        watch->openBL(); // Turn backlight on
        
        while(watch->getTouch(x,y)){
            vTaskDelay(pdMS_TO_TICKS(20));
        }
        displayIsOn = true;
        lastActivityTime = millis();
        vTaskDelay(pdMS_TO_TICKS(50)); 
    }

    // Automated Timeout Logic
    if (displayIsOn && (millis() - lastActivityTime > screenTimeout)) {
        watch->closeBL();
        displayIsOn = false;
    }
   
    switch (state)
    {
    case IDLE:
    {
        /* Initial stage */
        //Basic interface
        if(lastState!=state){
            drawStartButton();
            killHikTasks();
            xQueueReset(xGPSQueue);

            if (hasSessionFiles()) {
                StartBTTask();
            }      
            lastState=state;
        }

        int16_t x, y;
        if(displayIsOn){
            if (watch->getTouch(x, y)) {
                lastActivityTime = millis();
                if (x >= 30 && x <= 210 && y >= 140 && y <= 200) {
                    state = START_HIK; // Transition the FSM
                    while(watch->getTouch(x,y)){
                        vTaskDelay(pdMS_TO_TICKS(20));
                    }
                    StopBTTask();
                    current_session=Session();
                    auto now = watch->rtc->getDateTime();
                    char startTs[25];
                    snprintf(startTs, sizeof(startTs), "%04d-%02d-%02d %02d:%02d:%02d",
                             now.year, now.month, now.day, now.hour, now.minute, now.second);
                    current_session.startNewSession(startTs);
                    step = 0;
                    totalActiveMillis = 0;
                }
            }
        }
        break;
    }
    case START_HIK:
    {
        /* Hiking session initalisation */
        if(lastState!=state){
            lastState=state;
            drawActivityGUI();
            startHikTasks();
            lastResumeTime = millis();
        }

        if(displayIsOn){
            int16_t x, y;
            if (watch->getTouch(x, y)) { //
                lastActivityTime = millis();
                if (x >= 20 && x <= 110 && y >= 180 && y <= 230) {
                    state = PAUSED_HIK; // Switch State
                    suspendHikTasks();
                    while(watch->getTouch(x,y)){
                        vTaskDelay(pdMS_TO_TICKS(20));
                    }
                }
                // Check STOP Button (130, 180 to 220, 230)
                else if (x >= 130 && x <= 220 && y >= 180 && y <= 230) {
                    state = STOP_HIK; // Switch State
                    killHikTasks();
                    while(watch->getTouch(x,y)){
                        vTaskDelay(pdMS_TO_TICKS(20));
                    }
                }
            }
        }
        break;
    }
    case PAUSED_HIK:
    {
        /* Hiking session ongoing */
        //USE vTaskSuspend and vTaskResume
        if(lastState != state){
            lastState = state;
            // 1. Calculate the active time up to this exact moment
            totalActiveMillis += (millis() - lastResumeTime);

            // 2. Freeze tasks and turn off sensors
           // suspendHikTasks();
            drawPausedGUI();
            
        }

        if(displayIsOn){
            int16_t x, y;
            if (watch->getTouch(x, y)) {
                lastActivityTime = millis();
                // Check RESUME button area
                if (x >= 40 && x <= 200 && y >= 160 && y <= 210) {
                    lastResumeTime = millis();   // Restart the stopwatch
                    state = START_HIK; 
                    while(watch->getTouch(x,y)){
                        vTaskDelay(pdMS_TO_TICKS(20));
                    }
                }
            }
        }

        break;
    }
    case STOP_HIK:
    {
        //Save hiking session data
        if(lastState != state){
            // 1. Finalize the active time
            totalActiveMillis += (millis() - lastResumeTime);

            // 2. Kill tasks and turn off sensors to free memory
            killHikTasks();
            xQueueReset(xGPSQueue);

            // 3. Close the JSON file format properly
            String gpsPath = current_session.gpsfile;
            appendFile(LITTLEFS, gpsPath.c_str(), "]}");

            // 4. Update the Metadata file with the final step count
            String stepPath = current_session.stepfile;
            char metaBuffer[256];

            uint32_t durationSec = totalActiveMillis / 1000;

            RTC_Date now = watch->rtc->getDateTime();
            char stopTs[25];
            snprintf(stopTs, sizeof(stopTs), "%04d-%02d-%02d %02d:%02d:%02d",
                     now.year, now.month, now.day, now.hour, now.minute, now.second);

            snprintf(metaBuffer, sizeof(metaBuffer),
                     "{ \"session_id\": %u, \"start_time\": \"%s\", \"stop_time\": \"%s\", \"duration\": %u, \"steps\": %u, \"distance\": %.2f}",
                     current_session.id, current_session.start_time, stopTs, durationSec, step, dist);
            writeFile(LITTLEFS, stepPath.c_str(), metaBuffer);

            // Show feedback
            watch->tft->fillScreen(TFT_BLACK);
            watch->tft->setTextColor(TFT_WHITE);
            watch->tft->drawString("Session Saved!", 45, 100, 4);
            vTaskDelay(pdMS_TO_TICKS(3000));

            // 5. Go back to the home screen
            state = IDLE;
            lastActivityTime = millis();
        }
        break;
    }
    default:
    {
        // Restart watch
        ESP.restart();
        break;
    }
    }
}
