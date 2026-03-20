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


// Background sync task: periodically checks for pending JSON files
// and sends them to the RPi over Bluetooth with ACK-based deletion (SRS 3.1.2).
void vSyncTask(void *pvParameters) {

    for (;;) {
        // Wait between sync attempts (SRS FR-W4: periodic BT check)
        vTaskDelay(pdMS_TO_TICKS(BT_SYNC_INTERVAL_MS));

        // Exit task if no files are pending
        if (!hasFiles(LITTLEFS)) {
            break;
        }

        // Skip this cycle if RPi is not connected
        if (!btIsConnected()) {
            continue;
        }

        // Iterate through all stored JSON files one at a time
        while (true) {
            // Open filesystem root to find the next file
            File root = LITTLEFS.open("/");
            File file = root.openNextFile();

            // No more files to send — sync complete
            if (!file) {
                root.close();
                break;
            }

            // Build the full path (LittleFS may or may not include leading '/')
            String rawName = String(file.name());
            String fullPath = rawName.startsWith("/") ? rawName : "/" + rawName;

            // Read the entire file content into memory for transmission
            String content = file.readString();
            file.close();
            root.close();

            // Send file content and wait for RPi ACK
            if (btSendJson(content)) {
                // ACK received — safe to delete the local file (SRS 3.1.2)
                if (LITTLEFS.remove(fullPath.c_str())) {
                    Serial.printf("[BT Sync] Deleted after ACK: %s\n", fullPath.c_str());
                } else {
                    Serial.printf("[BT Sync] Failed to delete: %s\n", fullPath.c_str());
                }
            } else {
                // No ACK — stop sending, retry next cycle
                Serial.println("[BT Sync] No ACK received, will retry later");
                break;
            }

            // Small delay between file transfers for BT stability
            vTaskDelay(pdMS_TO_TICKS(100));
        }
    }

    // Task self-terminates when no files remain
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
