#include "bluetooth_sync.h"


bool bt_check_handshake() {
    if (!SerialBT.connected()) return false;
    if (!SerialBT.available()) return false;
    return SerialBT.read() == HANDSHAKE_CHAR;
}

bool bt_wait_for_ack() {
    uint32_t start = millis();
    while (millis() - start < ACK_TIMEOUT_MS) {
        if (SerialBT.available()) {
            if (SerialBT.read() == ACK_CHAR) {
                Serial.println("ACK received");
                return true;
            }
        }
        vTaskDelay(pdMS_TO_TICKS(10));
    }
    return false;
}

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


void bt_sync_all(const char *dir) {
    File root = LITTLEFS.open(dir);
    if (!root || !root.isDirectory()) {
        return;
    }

    // Phase 1: Sync and Delete Step Files
    File entry = root.openNextFile();
    while (entry) {
        if (!entry.isDirectory()) {
            String name = entry.name();
            String fullPath = entry.path();
            
            if (name.endsWith("_step.json")) {
                entry.close(); 
                bool ok = bt_send_file(fullPath.c_str());
                if (ok) {
                    deleteFile(LITTLEFS, fullPath.c_str()); 
                    vTaskDelay(pdMS_TO_TICKS(150)); 
                }
            } else {
                entry.close();
            }
        }
        entry = root.openNextFile();
    }
    root.close();

    // Phase 2: Sync and Delete GPS Files
    root = LITTLEFS.open(dir);
    entry = root.openNextFile();
    while (entry) {
        if (!entry.isDirectory()) {
            String name = entry.name();
            String fullPath = entry.path();

            if (name.endsWith("_gps.json")) {
                entry.close();
                bool ok = bt_send_file(fullPath.c_str());
                if (ok) {
                    deleteFile(LITTLEFS, fullPath.c_str());
                    vTaskDelay(pdMS_TO_TICKS(150));
                }
            } else {
                entry.close();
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
        String fileName = entry.name();
        if (!entry.isDirectory() && fileName != "last_id.txt" && fileName != "/last_id.txt") {
            foundActualSession = true;
            entry.close();
            break;
        }
        entry.close();
        entry = root.openNextFile();
    }
    
    root.close();
    return foundActualSession;
}
