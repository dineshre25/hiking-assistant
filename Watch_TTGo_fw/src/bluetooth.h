/*
 * File: bluetooth.h
 *
 * AI Used to detect bugs and comment code - 21/03/2026 JS
*/
#ifndef _BLUETOOTH_H_
#define _BLUETOOTH_H_

#include <stdint.h>
#include "BluetoothSerial.h"
#include "config.h"


#define CHUNK_SIZE      64    // bytes per BT send
#define ACK_TIMEOUT_MS  5000  // max wait time (ms) for 'r' ACK 
#define ACK_CHAR        'r'   // client sends this after successfully saving a file
#define HANDSHAKE_CHAR  'c'   // client sends this immediately after connecting



/*
 * bt_check_handshake()
 * Returns true only when a client is connected AND has sent 'c'.
 * Returns false immediately if no client or no data available.
 */
bool bt_check_handshake() {
    if (!SerialBT.connected()) return false;
    if (!SerialBT.available()) return false;
    return SerialBT.read() == HANDSHAKE_CHAR;
}

/*
* bt_wait_for_ack()
* After file has been sent, wait 5 sec for the client to send back ack 'r'
*/
bool bt_wait_for_ack() {
    uint32_t start = millis();
    while (millis() - start < ACK_TIMEOUT_MS) {
        if (SerialBT.available()) {
            if (SerialBT.read() == ACK_CHAR) {
                return true;
            }
        }
        vTaskDelay(pdMS_TO_TICKS(10));
    }
    return false;
}

/*
 * bt_send_file(path)
 * Reads a file from LittleFS and sends it over BT
 * Returns: true if file was sent and ACK received.
 *          false if file not found or ACK timed out.
 */
bool bt_send_file(const char *path) {
    File f = LITTLEFS.open(path, FILE_READ);
    if (!f) {
        return false;
    }

    uint8_t buf[CHUNK_SIZE];
    while (f.available()) {
        int n = f.read(buf, sizeof(buf));
        SerialBT.write(buf, n);
        vTaskDelay(pdMS_TO_TICKS(10));
    }
    f.close();
    SerialBT.write('\n');  // end-of-file marker for RPi

    return bt_wait_for_ack();
}

/*
 * bt_sync_all(dir)
 * Iterates all files in the given LittleFS directory. Files are deleted only after a confirmed
 * ACK — failed transfers are kept on disk for retry on the next sync.
 */
void bt_sync_all(const char *dir) {
    File root = LITTLEFS.open(dir);
    if (!root || !root.isDirectory()) {
        return;
    }

    // send step file first
    File entry = root.openNextFile();
    while (entry) {
        if (!entry.isDirectory()) {
            String name = entry.name();
            if (name.endsWith("_step.json")) {
                bool ok = bt_send_file(entry.path());
                if (ok) {
                    LITTLEFS.remove(entry.path());
                    vTaskDelay(pdMS_TO_TICKS(100)); // Give some time to delete the file
                }
            }
        }
        entry = root.openNextFile();
    }
    root.close();

    // send gps file
    root = LITTLEFS.open(dir);
    if (!root || !root.isDirectory()) {
        return;
    }
    entry = root.openNextFile();
    while (entry) {
        if (!entry.isDirectory()) {
            String name = entry.name();
            if (name.endsWith("_gps.json")) {
                bool ok = bt_send_file(entry.path());
                if (ok) {
                    LITTLEFS.remove(entry.path());
                    vTaskDelay(pdMS_TO_TICKS(100));
                }
            }
        }
        entry = root.openNextFile();
    }
    root.close();
}

bool hasSessionFiles() {
    File root = LITTLEFS.open("/");
    if (!root || !root.isDirectory()) return false;

    File entry = root.openNextFile();
    bool foundActualSession = false;

    while (entry) {
        // Check if the file is NOT a directory and NOT our ID tracker
        String fileName = entry.name();
        // LittleFS filenames usually include the leading slash
        if (!entry.isDirectory() && fileName != "last_id.txt" && fileName != "/last_id.txt") {
            foundActualSession = true;
            entry.close();
            break; // We found at least one real session file, so we can stop
        }
        entry.close();
        entry = root.openNextFile();
    }
    
    root.close();
    return foundActualSession;
}

void xBTTask(void *pvParameters) {
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(10000));
        
        SerialBT.begin("HikeWatchC");
        btState=1;

        uint32_t start = millis();
        while (millis() - start < 15000) {

            if(bt_check_handshake()){
                btState=2;
                bt_sync_all("/");
                vTaskDelay(pdMS_TO_TICKS(2000));
                SerialBT.disconnect();
                SerialBT.end();
                btState=0;
                break;
                vTaskSuspend(xBTTaskHandle);
            }
        }
        SerialBT.disconnect();
        SerialBT.end();
        btState=0;
    }
}

void StartBTTask(){
    if (xBTTaskHandle == NULL) {
        xTaskCreate(xBTTask, "BTTask", 4096, NULL, 3, &xBTTaskHandle);
    }else {
        vTaskResume(xBTTaskHandle);
    }
}

void StopBTTask(){
    if (xBTTaskHandle != NULL) {
        vTaskDelete(xBTTaskHandle);
        xBTTaskHandle = NULL;
    }
}


#endif // _BLUETOOTH_H_
