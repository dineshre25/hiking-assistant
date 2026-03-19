/*
* File: bluetooth.h
*   
* Revision history:
*   Initial commit - 16.03.2026
*   Fixed bugs - 18.03.2026
*   Polished wit AI - 19.03.2026
*
 */
#ifndef _BLUETOOTH_H_
#define _BLUETOOTH_H_

#include "config.h"
#include "utils.h"

// BT Sync interval [ 30 s ]
constexpr uint32_t BT_SYNC_INTERVAL_MS = 30000;

// Wait RPi ack [ 5 s ]
constexpr uint32_t BT_ACK_TIMEOUT_MS = 5000;

// Bytes send over BT
constexpr size_t BT_CHUNK_BYTES = 64;

// Wait 10ms between 64 bit transfers
constexpr uint32_t BT_CHUNK_DELAY_MS = 10;


// Check if RPi is connected
bool btIsConnected() {
    return SerialBT.hasClient();
}


// Wait ack from RPi after JSON is sent
bool btWaitForAck(uint32_t timeoutMs) {
    uint32_t startTime = millis();

    while ((millis() - startTime) < timeoutMs) {
        if (!SerialBT.hasClient()) {
            return false;
        }
        if (SerialBT.available()) {
            char c = SerialBT.read();
            if (c == 'r') {
                return true;
            }
        }
        vTaskDelay(pdMS_TO_TICKS(50));
    }
    return false;
}



bool btSendJson(const String &json, uint32_t ackTimeoutMs = BT_ACK_TIMEOUT_MS) {
    // Check connection
    if (!SerialBT.hasClient()) {
        return false;
    }

    const char *data = json.c_str();
    size_t len = json.length();
    size_t sent = 0;

    while (sent < len) {
        //Calculate how many bytes to send
        size_t chunkSize = len - sent;
        if (chunkSize > BT_CHUNK_BYTES) {
            chunkSize = BT_CHUNK_BYTES;
        }

        //Write to BluetoothSerial
        size_t written = SerialBT.write((const uint8_t *)(data + sent), chunkSize);
        sent += written;

        if (written == 0) {
            return false;
        }

        if (sent < len) {
            vTaskDelay(pdMS_TO_TICKS(BT_CHUNK_DELAY_MS));
        }
    }

    SerialBT.write('\n');
    SerialBT.flush();

    return btWaitForAck(ackTimeoutMs);
}


void vSyncTask(void *pvParameters) {

    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(BT_SYNC_INTERVAL_MS));

        // Check if there is file pending
        if (!hasFiles(LITTLEFS)) {
            break;
        }

        // RPi connection check
        if (!btIsConnected()) {
            continue; 
        }

        bool allSynced = true;

        while (true) {
            // Find JSON file
            File root = LITTLEFS.open("/");
            File file = root.openNextFile();

            if (!file) {
                root.close();
                break;
            }

            String rawName = String(file.name());
            String fullPath = rawName.startsWith("/") ? rawName : "/" + rawName;

            //Read the file content into a String
            String content = file.readString();
            file.close();
            root.close();

            if (btSendJson(content)) {
                // ACK received
            } else {
                //No ACK  stop sending
                allSynced = false;
                break;
            }

            // Small delay between files
            vTaskDelay(pdMS_TO_TICKS(100));
        }
    }

    xSyncTaskHandle = NULL;
    vTaskDelete(NULL);
}

void startSyncTask() {
    if (xSyncTaskHandle == NULL) {
        xTaskCreatePinnedToCore(
            vSyncTask,          // Task function
            "SyncTask",         // Name for debugging
            4096,               // Stack size in bytes
            NULL,               // No parameters needed
            1,                  // Priority (low)
            &xSyncTaskHandle,   // Store the handle
            0                   // Run on core 0
        );
    }
}


void stopSyncTask() {
    if (xSyncTaskHandle != NULL) {
        vTaskDelete(xSyncTaskHandle);
        xSyncTaskHandle = NULL;
    }
}


#endif // _BLUETOOTH_H_
