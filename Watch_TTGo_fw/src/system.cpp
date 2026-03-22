#include "system.h"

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

void startSensors() {
    watch->trunOnGPS();
    watch->gps_begin();           // Power up the GPS module
    GNSS = watch->hwSerial;
    gps = watch->gps;
    sensor->enableAccel();        // Power up the Accelerometer
    sensor->resetStepCounter();   // Reset hardware counter
}

void stopSensors() {
    sensor->disableAccel();
    watch->turnOffGPS();
    gpsReady = 0;
}
