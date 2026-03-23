#include "config.h"
#include "system.h"
#include "display.h"
#include "tasks.h"
#include "bluetooth_sync.h"
#include "utils.h"

// ==========================================
// 1. INSTANTIATE ALL EXTERN VARIABLES HERE
// ==========================================
TTGOClass *watch = nullptr;
TFT_eSPI *tft = nullptr;
BMA *sensor = nullptr;
TFT_eSprite *statusBar = nullptr;
BluetoothSerial SerialBT;
TinyGPSPlus *gps = nullptr;
HardwareSerial *GNSS = nullptr;

volatile SystemState state = IDLE;
SystemState lastState = (SystemState)-1;
uint8_t btState = 0;
uint8_t gpsReady = 0;
volatile uint32_t gpsSats = 0;
volatile uint32_t step = 0;
volatile float dist = 0.0;
volatile bool step_irq = false;

uint32_t lastActivityTime = 0;
const uint32_t screenTimeout = 30000; 
bool displayIsOn = true;
uint32_t totalActiveMillis = 0;
uint32_t lastResumeTime = 0;
volatile bool irqButton = false;
Session current_session;

SemaphoreHandle_t xTFTMutex = NULL;
QueueHandle_t xGPSQueue = NULL;

TaskHandle_t xGPSTaskHandle = NULL;
TaskHandle_t xStepTaskHandle = NULL;
TaskHandle_t xStorageTaskHandle = NULL;
TaskHandle_t xDisplayHikeStatusTaskHandle = NULL;
TaskHandle_t xGNSSTaskHandle = NULL;
TaskHandle_t xBTTaskHandle = NULL;


// ==========================================
// 2. SETUP FUNCTION
// ==========================================
void setup()
{
    //Serial.begin(115200);
    watch = TTGOClass::getWatch();
    watch->begin();
    watch->openBL();

    tft = watch->tft;
    sensor = watch->bma;

    initHikeWatch();
    Session::loadLastSessionId();

    // Initialize Status Bar Sprite and Mutex
    statusBar = new TFT_eSprite(watch->tft);
    statusBar->createSprite(240, 25);
    xTFTMutex = xSemaphoreCreateMutex();
    xTaskCreate(vStatusTask, "StatusBar", 4096, NULL, 1, NULL);

    //Init queue
    xGPSQueue = xQueueCreate(10, sizeof(Session));

    //display timeout
    lastActivityTime = millis();

    // Enable the Power Key (PEK) Short Press Interrupt
    watch->power->enableIRQ(AXP202_PEK_SHORTPRESS_IRQ, true);
    watch->power->clearIRQ();

    state = IDLE;

    SerialBT.end();
    watch->setBrightness(60);
}

// ==========================================
// 3. MAIN LOOP
// ==========================================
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
   
    // FSM
    switch (state)
    {
    /* 
    IDLE and SYNC are implemented on the same case since SYNC process 
    is handled by creating RTOS task to avoid code redundancy. 
    */
    case IDLE: 
    {
        if(lastState!=state){
            lastState=state;
            drawStartButton();
            killHikTasks();
            xQueueReset(xGPSQueue);

            if (hasSessionFiles()) {
                StartBTTask();
            }      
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
                    float usage = Session::getStorageUsage();
                    if(usage >= 98.0f){
                        drawStorageFull();
                        vTaskDelay(pdMS_TO_TICKS(10000));
                        drawStartButton();
                    }else {
                        StopBTTask();
                        /* Hiking session initalisation */
                        current_session=Session();
                        auto now = watch->rtc->getDateTime();
                        char startTs[25];
                        snprintf(startTs, sizeof(startTs), "%04d-%02d-%02d %02d:%02d:%02d",
                                now.year, now.month, now.day, now.hour, now.minute, now.second);
                        current_session.startNewSession(startTs);
                        step = 0;
                        dist = 0.0;
                        totalActiveMillis = 0;
                    }
                }
            }
        }
        break;
    }
    case START_HIK:
    {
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
                    while(watch->getTouch(x,y)){
                        vTaskDelay(pdMS_TO_TICKS(20));
                    }
                }
                // Check STOP Button (130, 180 to 220, 230)
                else if (x >= 130 && x <= 220 && y >= 180 && y <= 230) {
                    state = STOP_HIK; // Switch State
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
        if(lastState != state){
            lastState = state;
            killHikTasks();
            totalActiveMillis += (millis() - lastResumeTime);
            drawPausedGUI();
        }

        if(displayIsOn){
            int16_t x, y;
            if (watch->getTouch(x, y)) {
                lastActivityTime = millis();
                // Check RESUME button pressed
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
            lastState = state;
            //Finalize the active time
            totalActiveMillis += (millis() - lastResumeTime);

            //Kill tasks and turn off sensors to free memory
            killHikTasks();
            xQueueReset(xGPSQueue);

            //Close the JSON file format properly
            String gpsPath = current_session.gpsfile;
            appendFile(LITTLEFS, gpsPath.c_str(), "]}");

            //Update the Metadata file with the final step count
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

            //Show feedback
            drawFeedback();

            //Go back to the home screen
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
