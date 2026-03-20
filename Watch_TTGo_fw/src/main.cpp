#include "config.h"
#include "Session.h"
#include "gps.h"
#include "display.h"
#include "task.h"
#include "bluetooth.h" 

// BT Test code made with AI - 20.03.2026 - JS
// BT Sync interval changed to 2 sec for testing purposes.

// Initialize static member of session
uint32_t Session::current_id = 0;

// Check if Bluetooth configs are enabled
#if !defined(CONFIG_BT_ENABLED) || !defined(CONFIG_BLUEDROID_ENABLED)
#error Bluetooth is not enabled! Please run `make menuconfig` to and enable it
#endif

//variables
volatile uint32_t gpsSats = 0;

// FSM states
volatile SystemState state = IDLE;
SystemState lastState = (SystemState)-1;

// Queue
QueueHandle_t xGPSQueue;

// Step count
volatile uint32_t step;
volatile bool step_irq=false;

//display timer
uint32_t lastActivityTime = 0;
const uint32_t screenTimeout = 30000; // 30 seconds
bool displayIsOn = true;

//Hikking Duration
uint32_t totalActiveMillis = 0;
uint32_t lastResumeTime = 0;
//for pauses : 
//totalActiveMillis += (millis() - lastResumeTime);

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

// Write dummy session files to LittleFS for testing BT sync to RPi.
// Creates one step JSON and one GPS JSON matching SRS format.
// Call once in setup() then comment out after testing.
void createTestSessionFiles() {
    Serial.println("[TEST] Writing dummy session files to LittleFS...");

    // Step/metadata file: id.99_step.json (SRS format)
    const char *stepJson =
        "{\"session_id\": 99, "
        "\"start_time\": \"2026-03-05 10:00:00\", "
        "\"stop_time\": \"2026-03-05 11:30:00\", "
        "\"duration\": 6784, "
        "\"steps\": 5000}";
    writeFile(LITTLEFS, "/id.99_step.json", stepJson);
    Serial.println("[TEST] Written: /id.99_step.json");

    // GPS file: id.99_gps.json (SRS format)
    const char *gpsJson =
        "{\"session_id\": 99, \"coords\": ["
        "{\"lat\": 60.1699, \"lon\": 24.9384, \"timestamp\": \"2026-03-05 10:00:00\"}, "
        "{\"lat\": 60.1705, \"lon\": 24.9390, \"timestamp\": \"2026-03-05 10:00:03\"}, "
        "{\"lat\": 60.1712, \"lon\": 24.9398, \"timestamp\": \"2026-03-05 10:00:06\"}, "
        "{\"lat\": 60.1720, \"lon\": 24.9410, \"timestamp\": \"2026-03-05 10:00:09\"}, "
        "{\"lat\": 60.1728, \"lon\": 24.9425, \"timestamp\": \"2026-03-05 10:00:12\"}"
        "]}";
    writeFile(LITTLEFS, "/id.99_gps.json", gpsJson);
    Serial.println("[TEST] Written: /id.99_gps.json");

    Serial.println("[TEST] Done. Sync task will pick these up.");
}

void saveIdToFile(uint16_t id)
{
    char buffer[10];
    itoa(id, buffer, 10);
    writeFile(LITTLEFS, "/id.txt", buffer);
}

void saveStepsToFile(uint32_t step_count)
{
    char buffer[10];
    itoa(step_count, buffer, 10);
    writeFile(LITTLEFS, "/steps.txt", buffer);
}

void saveDistanceToFile(float distance)
{
    char buffer[10];
    itoa(distance, buffer, 10);
    writeFile(LITTLEFS, "/distance.txt", buffer);
}

void deleteSession()
{
    deleteFile(LITTLEFS, "/id.txt");
    deleteFile(LITTLEFS, "/distance.txt");
    deleteFile(LITTLEFS, "/steps.txt");
    deleteFile(LITTLEFS, "/coord.txt");
}

void vStepTask(void *pvParameters){
    const TickType_t xFrequency = pdMS_TO_TICKS(5000); // 5 seconds
    TickType_t xLastWakeTime = xTaskGetTickCount();
    sensor->enableAccel();
    sensor->resetStepCounter();
    for(;;){
        vTaskDelayUntil(&xLastWakeTime, xFrequency);
        //read step count
        if (step_irq) {
            step_irq = false;
            bool  rlst;
            do {
                // Read the BMA423 interrupt status,
                // need to wait for it to return to true before continuing
                rlst =  sensor->readInterrupt();
            } while (!rlst);
            if (sensor->isStepCounter()) step=sensor->getCounter();        
        }
    }
}


void vGPSTask(void *pvParameters) {
    const TickType_t xFrequency = pdMS_TO_TICKS(5000); 
    TickType_t xLastWakeTime = xTaskGetTickCount();
    static bool timeSynced = false;

    for (;;) {
        vTaskDelayUntil(&xLastWakeTime, xFrequency);

        while (GNSS->available()) {
            gps->encode(GNSS->read()); 
        }

        gpsSats = gps->satellites.value();

        // 3. Handle RTC Sync with SANITY CHECK
        if (!timeSynced && gpsSats >= 4 && gps->time.isValid() && gps->date.isValid()) {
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
        if (gps->location.isValid()) {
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

    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(200)); // delay 200ms
        // Blocks until data arrives
        if (xQueueReceive(xGPSQueue, &dataPoint, portMAX_DELAY) == pdPASS) {
            
            // 1. Append coord to the GPS coords array
            String gpsPath = dataPoint.gpsfile;
            snprintf(buffer, sizeof(buffer),
                     "{\"lat\": %lf, \"lon\": %lf, \"timestamp\": \"%s\"},\n",
                     dataPoint.lat, dataPoint.lon, dataPoint.timestamp);
            appendFile(LITTLEFS, gpsPath.c_str(), buffer);

            // 2. Overwrite step file with latest totals (SRS format)
            String stepPath = dataPoint.stepfile;
            uint32_t durationSec = totalActiveMillis / 1000;
            char metaBuffer[256];
            snprintf(metaBuffer, sizeof(metaBuffer),
                     "{\"session_id\": %u, \"start_time\": \"%s\", "
                     "\"stop_time\": \"\", \"duration\": %u, \"steps\": %u}",
                     dataPoint.id, dataPoint.start_time, durationSec, step);
            writeFile(LITTLEFS, stepPath.c_str(), metaBuffer);
        }
    }
}

void vDisplayHikeStatusTask(void *pvParameters) {
    for (;;) {
        // Only update if we are in a state that shows live data
        if (state == START_HIK) {
            
            // 1. Calculate safe time values
            uint32_t currentSessionMs = totalActiveMillis + (millis() - lastResumeTime);
            uint32_t tSecs = currentSessionMs / 1000;
            float dist = step * 0.000762; 

            // 2. Lock the Screen for drawing
            if (xSemaphoreTake(xTFTMutex, portMAX_DELAY) == pdTRUE) {
                
                // Clear the data area (avoid flickering the whole screen)
                watch->tft->fillRect(45, 70, 180, 80, TFT_BLACK); 
                watch->tft->setTextFont(4);
                watch->tft->setTextColor(TFT_WHITE);

                // Draw Steps
                watch->tft->setCursor(45, 70);
                watch->tft->printf("Steps: %u", step);

                // Draw Distance
                watch->tft->setCursor(45, 100);
                watch->tft->printf("Dist: %.2f km", dist);

                // Draw Formatted Time (HH:MM:SS)
                watch->tft->setCursor(45, 130);
                watch->tft->printf("Time: %02u:%02u:%02u", 
                                    (tSecs/3600), (tSecs%3600)/60, (tSecs%60));

                xSemaphoreGive(xTFTMutex);
            }
        }
        
        // Refresh every 1 second (1000ms) for stability
        vTaskDelay(pdMS_TO_TICKS(1000)); 
    }
}

void vStatusTask(void *pvParameters) {
    char statusBuf[64];
    for (;;) {
        RTC_Date now = watch->rtc->getDateTime();
        int battery = watch->power->getBattPercentage();
        bool isCharging = watch->power->isChargeing(); // Brought this back

        if (battery > 100) battery = 0; 

        if (xSemaphoreTake(xTFTMutex, portMAX_DELAY) == pdTRUE) {
            watch->tft->fillRect(0, 0, 240, 25, TFT_DARKGREY); 
            watch->tft->setTextFont(2);
            watch->tft->setTextColor(TFT_WHITE);
        
            // Format: HH:MM DD/MM/YYYY S:X B:XX%+ 
            // Added %s at the end for the charging '+' symbol
            snprintf(statusBuf, sizeof(statusBuf), "%02d:%02d %02d/%02d/%04d S:%u B:%d%%%s", 
                     now.hour, now.minute, 
                     now.day, now.month, now.year, 
                     gpsSats, battery, isCharging ? "+" : "");
            
            watch->tft->drawString(statusBuf, 2, 5);
            xSemaphoreGive(xTFTMutex);
        }
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}

void startHikTasks() {
    startSensors();
    if (xGPSTaskHandle == NULL) {
        xTaskCreatePinnedToCore(
                vGPSTask,               // Function name
                "GPSTask",              // Name for debugging
                4096,                   // Stack size (bytes)
                NULL,                   // Parameter to pass
                3,                      // Priority (higher = more urgent)
                &xGPSTaskHandle,     // Pointer to the handle
                1                       // Core ID (0 or 1)
            );
    }else vTaskResume(xGPSTaskHandle);

    if (xStepTaskHandle == NULL) {
        xTaskCreatePinnedToCore(vStepTask, "StepTask", 4096, NULL, 2, &xStepTaskHandle, 1); 
    }else vTaskResume(xStepTaskHandle);

    if (xDisplayHikeStatusTaskHandle == NULL) {
        xTaskCreatePinnedToCore(vDisplayHikeStatusTask, "DisplayHikeStatusTask", 2048, NULL, 1, 
                                    &xDisplayHikeStatusTaskHandle, 1);
    } else vTaskResume(xDisplayHikeStatusTaskHandle);

    if (xStorageTaskHandle == NULL) {
        xTaskCreatePinnedToCore(vStorageTask, "StorageTask", 4096, NULL, 3, &xStorageTaskHandle, 0);
    }else vTaskResume(xStorageTaskHandle);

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
    init_gps();

    //PCT and time 
    xTFTMutex = xSemaphoreCreateMutex();
    xTaskCreatePinnedToCore(vStatusTask, "StatusBar", 2048, NULL, 1, NULL, 1);

    //Init queue
    xGPSQueue = xQueueCreate(10, sizeof(Session));

    //display
    lastActivityTime = millis();

    // Enable the Power Key (PEK) Short Press Interrupt
    watch->power->enableIRQ(AXP202_PEK_SHORTPRESS_IRQ, true);
    watch->power->clearIRQ();
    
    state = IDLE;

    SerialBT.begin("Hiking Watch");

    // >>> TEST: write dummy JSON files then sync via BT <<<
    // Comment this out after testing!
    createTestSessionFiles();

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

    // Automated Timeout Logic
    if (displayIsOn && (millis() - lastActivityTime > screenTimeout)) {
        //watch->closeBL();
        displayIsOn = false;
    }

    // implement the FSM seperately using RTOS tasks and queues, this is just a sketch of the main loop
    switch (state)
    {
    case IDLE:
    {
        /* Initial stage — Low Power Mode (SRS 2.2) */
        // Draw home screen and clean up any leftover hiking tasks
        if(lastState!=state){
            watch->tft->fillScreen(TFT_BLACK);
            watch->tft->setTextFont(4);
            watch->tft->setTextColor(TFT_WHITE, TFT_BLACK);
            drawStartButton();
            killHikTasks();
            xQueueReset(xGPSQueue);

            // Start BT sync task — continuously searches for RPi
            startSyncTask();

            lastState=state;
        }
                
        
        int16_t x, y;
        if(displayIsOn){
            if (watch->getTouch(x, y)) {
                if (x >= 40 && x <= 200 && y >= 160 && y <= 210) {
                        //Serial.println("Touch: START Button");
                    state = START_HIK; // Transition the FSM

                    // Stop any running BT sync before starting a new hike
                    stopSyncTask();

                    while(watch->getTouch(x,y)){
                        vTaskDelay(pdMS_TO_TICKS(20));
                    }
                    current_session=Session();
                    current_session.startNewSession();
                    // Record session start time from RTC
                    strlcpy(current_session.start_time,
                            watch->rtc->formatDateTime(),
                            sizeof(current_session.start_time));
                    step=0;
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
            drawActivityGUI();
            startHikTasks();
            lastResumeTime = millis();
            lastState=state;            
        }
        
        if(displayIsOn){
            int16_t x, y;
            if (watch->getTouch(x, y)) { //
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
            // 1. Calculate the active time up to this exact moment
            totalActiveMillis += (millis() - lastResumeTime);
            
            // 2. Freeze tasks and turn off sensors
           // suspendHikTasks(); 
            drawPausedGUI();            
            lastState = state;
        }

        if(displayIsOn){
            int16_t x, y;
            if (watch->getTouch(x, y)) {
                // Check RESUME button area
                if (x >= 40 && x <= 200 && y >= 160 && y <= 210) {
                    lastResumeTime = millis();   // Restart the stopwatch
                    state = START_HIK;           // Go back to the active hiking screen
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
            
            // 3. Close the GPS coords array: remove trailing comma, close array and object
            String gpsPath = current_session.gpsfile;
            appendFile(LITTLEFS, gpsPath.c_str(), "]}");

            // 4. Write final step file with stop_time and duration (SRS format)
            String stepPath = current_session.stepfile;
            char stopTime[25];
            strlcpy(stopTime, watch->rtc->formatDateTime(), sizeof(stopTime));
            uint32_t durationSec = totalActiveMillis / 1000;
            char metaBuffer[256];
            snprintf(metaBuffer, sizeof(metaBuffer),
                     "{\"session_id\": %u, \"start_time\": \"%s\", "
                     "\"stop_time\": \"%s\", \"duration\": %u, \"steps\": %u}",
                     current_session.id, current_session.start_time,
                     stopTime, durationSec, step);
            writeFile(LITTLEFS, stepPath.c_str(), metaBuffer);
            
            // Show feedback
            watch->tft->fillScreen(TFT_BLACK);
            watch->tft->setTextColor(TFT_WHITE);
            watch->tft->drawString("Session Saved!", 45, 100, 4);
            vTaskDelay(pdMS_TO_TICKS(3000));
            
            // 5. Go back to the home screen
            state = IDLE;
        }
        break;
    }
    case SYNCING:
    {
        // Transition: start the BT background sync task and return to IDLE.
        if(lastState != state) {
            lastState = state;

            // Show sync status on screen
            if (xSemaphoreTake(xTFTMutex, portMAX_DELAY) == pdTRUE) {
                watch->tft->fillScreen(TFT_BLUE);
                watch->tft->setTextColor(TFT_WHITE);
                watch->tft->drawString("Syncing...", 55, 90, 4);
                watch->tft->drawString("Connect RPi", 40, 130, 2);
                xSemaphoreGive(xTFTMutex);
            }

            // Launch the background sync task from bluetooth.h
            startSyncTask();

            // Brief delay so user sees the sync screen
            vTaskDelay(pdMS_TO_TICKS(2000));

            // Return to IDLE — sync continues in background
            state = IDLE;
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


