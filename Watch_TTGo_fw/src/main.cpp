#include "config.h"
#include "Session.h"
#include "gps.h"
#include "display.h"
#include "task.h"



// Initialize static member of session
uint32_t Session::current_id = 0;

// Check if Bluetooth configs are enabled
#if !defined(CONFIG_BT_ENABLED) || !defined(CONFIG_BLUEDROID_ENABLED)
#error Bluetooth is not enabled! Please run `make menuconfig` to and enable it
#endif

// FSM states
volatile SystemState state = IDLE;
SystemState lastState = (SystemState)-1;

// Queue
QueueHandle_t xGPSQueue;

// Step count
volatile uint32_t step;
volatile bool step_irq=false;

//Hikking Duration
uint32_t totalActiveMillis = 0;
uint32_t lastResumeTime = 0;
uint32_t lastDisplayUpdate ;
//for pauses : 
//totalActiveMillis += (millis() - lastResumeTime);


volatile bool irqButton = false;

bool sessionStored = false;
bool sessionSent = false;

Session current_session;

uint32_t last = 0;
uint32_t updateTimeout = 0;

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
    sensor->enableFeature(BMA423_STEP_CNTR, true);
    // Reset steps
    sensor->resetStepCounter();
    sensor->enableAccel();
    sensor->disableAccel();
    // Turn on step interrupt
    pinMode(BMA423_INT1, INPUT);
    attachInterrupt(BMA423_INT1, [] {
        // Set interrupt to set irq value to 1
        step_irq = true;
    }, RISING); 
    sensor->enableStepCountInterrupt();

    //RTC
    watch->rtc->setDateTime(2026, 3, 14, 15, 0, 53);

    // Side button
    pinMode(AXP202_INT, INPUT_PULLUP);
    attachInterrupt(AXP202_INT, [] {
        irqButton = true;
    }, FALLING);

    //!Clear IRQ unprocessed first
    watch->power->enableIRQ(AXP202_PEK_SHORTPRESS_IRQ, true);
    watch->power->clearIRQ();

    //touch panel
    pinMode(TOUCH_INT, INPUT);

    return;
}

void sendDataBT(fs::FS &fs, const char * path)
{
    /* Sends data via SerialBT */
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

void vGPSTask(void *pvParameters){
    const TickType_t xFrequency = pdMS_TO_TICKS(5000); // 5 seconds
    TickType_t xLastWakeTime = xTaskGetTickCount();
    lastResumeTime = millis();
    
    for(;;){
        vTaskDelayUntil(&xLastWakeTime, xFrequency);

        // GPS data
        float lat=0.0;
        float lon=0.0;
        char timeStr[25];
        strlcpy(timeStr, watch->rtc->formatDateTime(), sizeof(timeStr));

        // Get GPS data
        while (GNSS->available()) {
            int r = GNSS->read();
            gps->encode(r); // Parse the NMEA sentences
        }

        if (gps->location.isValid()) {
            lat = gps->location.lat();
            lon = gps->location.lng();

            if (gps->date.isValid() && gps->time.isValid()) {
                snprintf(timeStr, sizeof(timeStr), "%04d-%02d-%02d %02d:%02d:%02d",
                         gps->date.year(), gps->date.month(), gps->date.day(),
                         gps->time.hour(), gps->time.minute(), gps->time.second());
            }
        }          

        current_session.update_session(lat,lon,timeStr);
        if (xQueueSend(xGPSQueue, &current_session, 0) != pdPASS) {
            Serial.println("Queue Full: Data point dropped!");
        }
    }
}

void vStorageTask(void *pvParameters) {
    Session dataPoint;
    char buffer[256];

    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(200)); // delay 200ms
        // Blocks until data arrives
        if (xQueueReceive(xGPSQueue, &dataPoint, portMAX_DELAY) == pdPASS) {
            
            // 1. Save Coordinates to the JSON array file
            String gpsPath = dataPoint.gpsfile;
            snprintf(buffer, sizeof(buffer), 
                     "  {\"lat\": %.6f, \"lon\": %.6f, \"timestamp\": \"%s\"},\n", 
                     dataPoint.lat, dataPoint.lon, dataPoint.timestamp);
            appendFile(LITTLEFS, gpsPath.c_str(), buffer); //

            // 2. Update the Metadata file with latest total steps
            // We overwrite this file so it always has the latest total
            String stepPath = dataPoint.stepfile;
            char metaBuffer[128];
            snprintf(metaBuffer, sizeof(metaBuffer), 
                     "{\"session_id\": %u, \"total_steps\": %u, \"active_ms\": %u}", 
                     dataPoint.id, step, totalActiveMillis);
            writeFile(LITTLEFS, stepPath.c_str(), metaBuffer);
        }
    }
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
    
    state = IDLE;

    SerialBT.begin("Hiking Watch");
}

void loop()
{
    vTaskDelay(pdMS_TO_TICKS(1000));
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
            lastState=state;
        }
                
        
        int16_t x, y;
        if (watch->getTouch(x, y)) {
            if (x >= 40 && x <= 200 && y >= 160 && y <= 210) {
                    //Serial.println("Touch: START Button");
                state = START_HIK; // Transition the FSM
            }
        }
           
        break;
    }
    case START_HIK:
    {
        
        /* Hiking session initalisation */
        if(lastState!=state){
            lastState=state;
            current_session=Session();
            current_session.startNewSession();
            
            startSensors();
            step=0;
            xTaskCreatePinnedToCore(
                vGPSTask,               // Function name
                "GPSTask",              // Name for debugging
                4096,                   // Stack size (bytes)
                NULL,                   // Parameter to pass
                3,                      // Priority (higher = more urgent)
                &xGPSTaskHandle,     // Pointer to the handle
                1                       // Core ID (0 or 1)
            );
            xTaskCreatePinnedToCore(vStepTask, "StepTask", 4096, NULL, 3, &xStepTaskHandle, 1);
            xTaskCreatePinnedToCore(vStorageTask, "StorageTask", 4096, NULL, 3, &xStorageTaskHandle, 0);
        }
        
        int16_t x, y;
        if (watch->getTouch(x, y)) { //
            if (x >= 20 && x <= 110 && y >= 180 && y <= 230) {
                state = PAUSED_HIK; // Switch State
                suspendHikTasks();
                lastResumeTime = millis();
            }
                // Check STOP Button (130, 180 to 220, 230)
            else if (x >= 130 && x <= 220 && y >= 180 && y <= 230) {
                state = STOP_HIK; // Switch State 
                killHikTasks();
                lastResumeTime = millis();
            }
        } 
        if(millis() - lastDisplayUpdate > 1000){
            lastDisplayUpdate = millis();
            watch->tft->fillRect(45, 70, 150, 60, TFT_BLACK);
            
            watch->tft->setCursor(45, 70);
            watch->tft->printf("Steps: %u", step); // Updated by vStepTask

            watch->tft->setCursor(45, 100);
            // Calculate distance (Avg stride ~0.762m)
            float dist = step * 0.000762; 
            watch->tft->printf("Dist: %.2f km", dist);
            
            // Optional: Show Elapsed Time
            uint32_t currentSessionTime = totalActiveMillis + (millis() - lastResumeTime);
            watch->tft->setCursor(45, 130);
            watch->tft->printf("Time: %us", currentSessionTime / 1000);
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

        int16_t x, y;
        if (watch->getTouch(x, y)) {
            // Check RESUME button area
            if (x >= 40 && x <= 200 && y >= 160 && y <= 210) {
                lastResumeTime = millis();   // Restart the stopwatch
                state = START_HIK;           // Go back to the active hiking screen
                lastState = state;
                resumeHikTasks();           // Wake up sensors and tasks
                drawActivityGUI();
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
            
            // 3. Close the JSON file format properly
            String gpsPath = current_session.gpsfile;
            appendFile(LITTLEFS, gpsPath.c_str(), "{\"end\": true}\n]");
            
            // 4. Update the Metadata file with the final step count
            String stepPath = current_session.stepfile;
            char metaBuffer[128];
            snprintf(metaBuffer, sizeof(metaBuffer), 
                     "{\"session_id\": %u, \"total_steps\": %u, \"active_ms\": %u}", 
                     current_session.id, step, totalActiveMillis);
            writeFile(LITTLEFS, stepPath.c_str(), metaBuffer);
            
            // Show feedback
            watch->tft->fillScreen(TFT_BLACK);
            watch->tft->setTextColor(TFT_WHITE);
            watch->tft->drawString("Session Saved!", 45, 100, 4);
            vTaskDelay(pdMS_TO_TICKS(1500));
            
            // 5. Go back to the home screen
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


