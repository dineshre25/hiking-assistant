#include "config.h"
#include "Session.h"
#include "gps.h"
#include "display.h"
#include "task.h"
#include "bluetooth.h"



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
volatile float dist;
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

/*
void sendDataBT(fs::FS &fs, const char * path)
{
    //Sends data via SerialBT 
    fs::File file = fs.open(path);
    if(!file || file.isDirectory()){
        Serial.println("- failed to open file for reading");
        return;
    }
    Serial.println("- read from file:");
    while(file.available()){
        SerialBT.write(file.read());
    }
    file.close();
}


void sendSessionBT()
{
    // Read session and send it via SerialBT
    watch->tft->fillRect(0, 0, 240, 240, TFT_BLACK);
    watch->tft->drawString("Sending session", 20, 80);
    watch->tft->drawString("to Hub", 80, 110);

    // Sending session id
    sendDataBT(LITTLEFS, current_session.gpsfile.c_str());
    SerialBT.write(';');
    // Sending steps
    sendDataBT(LITTLEFS, current_session.stepfile.c_str());
    SerialBT.write(';');
   
    // Send connection termination char
    SerialBT.write('\n');
}
*/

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
            dist=step*0.000762;       
        }
    }
}


void vGPSTask(void *pvParameters) {
    const TickType_t xFrequency = pdMS_TO_TICKS(5000); 
    TickType_t xLastWakeTime = xTaskGetTickCount();
    static bool timeSynced = false;

    for (;;) {
        vTaskDelayUntil(&xLastWakeTime, xFrequency);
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
    uint32_t last_processed_id = 0; // Tracks new sessions

    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(200)); 
        
        if (xQueueReceive(xGPSQueue, &dataPoint, portMAX_DELAY) == pdPASS) {
            
            // 1. Save Coordinates to the JSON array
            String gpsPath = dataPoint.gpsfile;
            
            // If it's a new session, no comma. Otherwise, add a comma!
            if (dataPoint.id != last_processed_id) {
                snprintf(buffer, sizeof(buffer), 
                         "  {\"lat\": %.6f, \"lon\": %.6f, \"timestamp\": \"%s\"}", 
                         dataPoint.lat, dataPoint.lon, dataPoint.timestamp);
                last_processed_id = dataPoint.id;
            } else {
                snprintf(buffer, sizeof(buffer), 
                         ",\n  {\"lat\": %.6f, \"lon\": %.6f, \"timestamp\": \"%s\"}", 
                         dataPoint.lat, dataPoint.lon, dataPoint.timestamp);
            }
            appendFile(LITTLEFS, gpsPath.c_str(), buffer); 

            // 2. Update the Metadata file with latest stats
            String stepPath = dataPoint.stepfile;
            char metaBuffer[256];
            
            uint32_t durationSec = totalActiveMillis / 1000;
            
            // Overwrites the file with the exact requested format
            snprintf(metaBuffer, sizeof(metaBuffer), 
                     "{ \"session_id\": %u, \"start_time\": \"%s\", \"stop_time\": \"%s\", \"duration\": %u, \"steps\": %u, \"distance\": %.2f}", 
                     dataPoint.id, dataPoint.start_time, dataPoint.timestamp, durationSec, step, dist);
            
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
        xTaskCreatePinnedToCore(vStorageTask, "StorageTask", 4096, NULL, 2, &xStorageTaskHandle, 0);
    }else vTaskResume(xStorageTaskHandle);

    if(xGNSSTaskHandle == NULL){
        xTaskCreatePinnedToCore(vGNSSTask, "GNSSTask", 1024,NULL, 3, &xGNSSTaskHandle, 1);
    }else vTaskResume(xGNSSTaskHandle);
}


void sendAllDataBT() {
    File root = LITTLEFS.open("/");
    File file = root.openNextFile();
    
    while(file) {
        // 1. Send start marker and filename
        SerialBT.printf("START_FILE:%s\n", file.name());
        
        // 2. Stream content
        while(file.available()){
            SerialBT.write(file.read());
        }
        
        // 3. Send end marker
        SerialBT.println("\nEND_FILE");
        file = root.openNextFile();
    }
    SerialBT.println("ALL_SYNC_COMPLETE");
}

void sendAndDestroyAllDataBT() {
    while (true) {
        File root = LITTLEFS.open("/");
        File file = root.openNextFile();

        if (!file) {
            root.close();
            break; // No more files left
        }

        // 1. Get the filename and ensure it has a leading slash for removal
        String rawName = String(file.name());
        String fullPath = rawName.startsWith("/") ? rawName : "/" + rawName;

        // 2. Send marker and filename to Python
        SerialBT.printf("START_FILE:%s\n", rawName.c_str());

        // 3. Stream content
        while (file.available()) {
            SerialBT.write(file.read());
            // Add a tiny delay every 64 bytes to prevent buffer overflow
            if (file.position() % 64 == 0) {
                vTaskDelay(pdMS_TO_TICKS(10)); 
            }
        }

        // 4. Send end marker
        SerialBT.println("\nEND_FILE");
        SerialBT.flush();
        
        file.close(); 
        root.close(); // Close root before deleting to stay safe

        // 5. Delete using the FULL path (with the slash)
        
        if (LITTLEFS.remove(fullPath.c_str())) {
            Serial.print("Deleted: ");
            Serial.println(fullPath);
        } else {
            Serial.print("Failed to delete: ");
            Serial.println(fullPath);
        }

        vTaskDelay(pdMS_TO_TICKS(100)); // Slightly longer delay for BT stability
    }
    SerialBT.println("ALL_SYNC_COMPLETE");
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
    gps = watch->gps;
    GNSS = watch->hwSerial;
    //power = watch->power;
    //rtc = watch->rtc;

    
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
        /* Initial stage */
        //Basic interface
        if(lastState!=state){
            watch->tft->fillScreen(TFT_BLACK);
            watch->tft->setTextFont(4);
            watch->tft->setTextColor(TFT_WHITE, TFT_BLACK);
            drawStartButton();
            killHikTasks();
            xQueueReset(xGPSQueue);
            lastState=state;
            startSyncTask();

        }
                
        
        int16_t x, y;
        if(displayIsOn){
            if (watch->getTouch(x, y)) {
                if (x >= 40 && x <= 200 && y >= 160 && y <= 210) {
                        //Serial.println("Touch: START Button");
                    state = START_HIK; // Transition the FSM
                    while(watch->getTouch(x,y)){
                        vTaskDelay(pdMS_TO_TICKS(20));
                    }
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
                    state = START_HIK; 
                    stopSyncTask();          // Go back to the active hiking screen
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
            appendFile(LITTLEFS, gpsPath.c_str(), "\n] }");
            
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
        }
        break;
    }
    case SYNCING:
    {
        if(lastState != state) {
            lastState = state;
            if (xSemaphoreTake(xTFTMutex, portMAX_DELAY) == pdTRUE) {
                watch->tft->fillScreen(TFT_BLUE);
                watch->tft->drawString("Backup & Clearing...", 20, 100, 4);
                xSemaphoreGive(xTFTMutex);
            }

            sendAndDestroyAllDataBT(); // The new "Clean" sync
            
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


