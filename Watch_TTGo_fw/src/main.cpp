#include "config.h"
#include "Session.h"
#include "gps.h"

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
        watch->tft->fillScreen(TFT_BLACK);
        watch->tft->setTextFont(4);
        watch->tft->setTextColor(TFT_WHITE, TFT_BLACK);
        watch->tft->drawString("Hiking Watch",  45, 25, 4);
        watch->tft->drawString("Press button", 50, 80);
        watch->tft->drawString("to start session", 40, 110);

        bool exitSync = false;

        //Bluetooth discovery
        while (1)
        {
            /* Bluetooth sync */
            if (SerialBT.available())
            {
                char incomingChar = SerialBT.read();
                if (incomingChar == 'c' and sessionStored and not sessionSent)
                {
                    sendSessionBT();
                    sessionSent = true;
                }

                if (sessionSent && sessionStored) {
                    // Update timeout before blocking while
                    updateTimeout = 0;
                    last = millis();
                    while(1)
                    {
                        updateTimeout = millis();

                        if (SerialBT.available())
                            incomingChar = SerialBT.read();
                        if (incomingChar == 'r')
                        {
                            Serial.println("Got an R");
                            // Delete session
                            deleteSession();
                            sessionStored = false;
                            sessionSent = false;
                            incomingChar = 'q';
                            exitSync = true;
                            break;
                        }
                        else if ((millis() - updateTimeout > 2000))
                        {
                            Serial.println("Waiting for timeout to expire");
                            updateTimeout = millis();
                            sessionSent = false;
                            exitSync = true;
                            break;
                        }
                    }
                }
            }
            if (exitSync)
            {
                delay(1000);
                watch->tft->fillRect(0, 0, 240, 240, TFT_BLACK);
                watch->tft->drawString("Hiking Watch",  45, 25, 4);
                watch->tft->drawString("Press button", 50, 80);
                watch->tft->drawString("to start session", 40, 110);
                exitSync = false;
            }

            /*      IRQ     */
            if (irqButton) {
                irqButton = false;
                watch->power->readIRQ();
                if (state == START_HIK)
                {
                    state = STOP_HIK;
                }
                watch->power->clearIRQ();
            }
            if (state == 2) {
                if (sessionStored)
                {
                    watch->tft->fillRect(0, 0, 240, 240, TFT_BLACK);
                    watch->tft->drawString("Overwriting",  55, 100, 4);
                    watch->tft->drawString("session", 70, 130);
                    delay(1000);
                }
                break;
            }
        }
        break;
    }
    case START_HIK:
    {
        /* Hiking session initalisation */
        //initsensor();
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

        while(1){
            if(irqButton) {  //for Example
                if (xGPSTaskHandle != NULL) {
                    vTaskDelete(xGPSTaskHandle); // Kill the task
                    xGPSTaskHandle = NULL;       // Reset handle to prevent accidental reuse
                }
                if (xStepTaskHandle != NULL) {
                    vTaskDelete(xStepTaskHandle); // Kill the task
                    xStepTaskHandle = NULL;       // Reset handle to prevent accidental reuse
                }
                if (xStorageTaskHandle != NULL) {
                    vTaskDelete(xStorageTaskHandle); // Kill the task
                    xStorageTaskHandle = NULL;       // Reset handle to prevent accidental reuse
                }
                //stop_sensors();
                state=STOP_HIK;
                break;
            }
        }
        
    }
    case PAUSED_HIK:
    {
        /* Hiking session ongoing */
        //USE vTaskSuspend and vTaskResume

        watch->tft->fillRect(0, 0, 240, 240, TFT_BLACK);
        watch->tft->drawString("Starting hike", 45, 100);
        delay(1000);
        watch->tft->fillRect(0, 0, 240, 240, TFT_BLACK);

        watch->tft->setCursor(45, 70);
        watch->tft->print("Steps: 0");

        watch->tft->setCursor(45, 100);
        watch->tft->print("Dist: 0 km");

        last = millis();
        updateTimeout = 0;

        //reset step-counter
    }
    case STOP_HIK:
    {
        //Save hiking session data
        delay(1000);
          
        break;
    }
    default:
        // Restart watch
        ESP.restart();
        break;
    }
}