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

// BT Sync interval [ 2 s for testing, change to 30000 for production ]
constexpr uint32_t BT_SYNC_INTERVAL_MS = 2000;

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


// Background sync task: continuously searches for RPi via BT
// and syncs pending JSON files when found (SRS FR-W4, 3.1.2).
// Runs forever while hiking is not active — stopped by stopSyncTask().
void vSyncTask(void *pvParameters) {

    for (;;) {
        // Check every 30s for RPi connection and pending files
        vTaskDelay(pdMS_TO_TICKS(BT_SYNC_INTERVAL_MS));

        // Nothing to send — keep searching anyway
        if (!hasFiles(LITTLEFS)) {
            continue;
        }

        // RPi not connected yet — keep searching
        if (!SerialBT.hasClient()) {
            // This forces the Watch to broadcast its presence more aggressively
            continue;
        }

        // --- THE HANDSHAKE ---
        Serial.println("[BT Sync] RPi connected, initiating 'v' handshake...");
        
        // Clear out any old garbage data in the buffer first
        while(SerialBT.available()) SerialBT.read(); 

        SerialBT.write('v');
        SerialBT.flush();

        bool handshakeOk = false;
        uint32_t hsStart = millis();
        while (millis() - hsStart < 5000) { // 5-second timeout for handshake
            if (SerialBT.available() && SerialBT.read() == 'v') {
                handshakeOk = true;
                break;
            }
            vTaskDelay(pdMS_TO_TICKS(25));
        }

        if (!handshakeOk) {
            Serial.println("[BT Sync] Handshake failed! Disconnecting to reset state.");
            SerialBT.disconnect(); // Drop the bad connection
            continue;              // Wait for a fresh connection attempt
        }

        Serial.println("[BT Sync] Handshake successful! Starting file transfer.");
        // --- END HANDSHAKE ---

        // Send all pending files one at a time
        while (true) {
            File root = LITTLEFS.open("/");
            File file = root.openNextFile();

            // No more files — done for now
            if (!file) {
                root.close();
                break;
            }

            String rawName = String(file.name());
            String fullPath = rawName.startsWith("/") ? rawName : "/" + rawName;
            String content = file.readString();
            file.close();
            root.close();

            // Send and wait for RPi ACK before deleting (SRS 3.1.2)
            if (btSendJson(content)) {
                if (LITTLEFS.remove(fullPath.c_str())) {
                    Serial.printf("[BT Sync] Deleted after ACK: %s\n", fullPath.c_str());
                } else {
                    Serial.printf("[BT Sync] Failed to delete: %s\n", fullPath.c_str());
                }
            } else {
                Serial.println("[BT Sync] No ACK, will retry next cycle");
                break; // Break out of file loop if transfer fails
            }

            vTaskDelay(pdMS_TO_TICKS(100));
        }

        // Disconnect when done with the batch or if an ACK failed. 
        // This is important because it forces the RPi script to reset and wait for a new 'v' handshake next time!
        Serial.println("[BT Sync] Batch finished. Closing connection.");
        SerialBT.disconnect(); 
    }
}


void startSyncTask() {
    if (!SerialBT.begin("HikeWatchC")) {
        Serial.println("Bluetooth init failed! Restarting...");
        vTaskDelay(pdMS_TO_TICKS(200));
        ESP.restart(); // Hardware reset if BT stack won't start
    }
    Serial.println("BT Device Ready: HikeWatchC");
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
    SerialBT.disconnect();
    SerialBT.end();
}


#endif // _BLUETOOTH_H_
