/*
 * File: bluetooth.h
 *
 * Bluetooth Classic (SPP/RFCOMM) sync module for the Hiking Watch.
 * Advertises as "HikeWatchC" and transfers session JSON files from
 * LittleFS to a connected client (RPi or Android phone).
 *
 * Protocol:
 *   1. Watch enters SYNCING state and calls bt_init() to start the BT server.
 *   2. Client connects via Bluetooth Classic and sends 'c' (handshake).
 *   3. Watch sends each JSON file in 64-byte chunks, ending with '\n'.
 *   4. Client saves the file and sends 'r' (ACK) back.
 *   5. Watch deletes the file after receiving ACK. On timeout, file is kept
 *      for retry on the next sync.
 *
 * Usage from main.cpp (SYNCING state):
 *   bt_init();                   // once, starts BT server
 *   if (bt_check_handshake())    // poll each loop iteration
 *       bt_sync_all("/");        // send all files from root dir
 *       SerialBT.disconnect();   // done
 */
#ifndef _BLUETOOTH_H_
#define _BLUETOOTH_H_

#include <stdint.h>
#include "BluetoothSerial.h"


#define CHUNK_SIZE      64    // bytes per BT send, matches RPi receive cadence
#define ACK_TIMEOUT_MS  5000  // max wait time (ms) for 'r' ACK after sending a file
#define ACK_CHAR        'r'   // client sends this after successfully saving a file
#define HANDSHAKE_CHAR  'c'   // client sends this immediately after connecting
extern BluetoothSerial SerialBT;

/*
 * bt_init starts the bt server.
 * After server is started, clients can connect to watch
 */
static bool btInitDone = false;
void bt_init() {
    if (!btInitDone) {
        SerialBT.begin("HikeWatchC");
        btInitDone = true;
    }
}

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
        delay(10);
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
        delay(10);
    }
    f.close();

    return bt_wait_for_ack();
}

/*
 * bt_sync_all(dir)
 * Iterates all files in the given LittleFS directory and sends each
 * one using bt_send_file(). Files are deleted only after a confirmed
 * ACK — failed transfers are kept on disk for retry on the next sync.
 */
void bt_sync_all(const char *dir) {
    File root = LITTLEFS.open(dir);
    if (!root || !root.isDirectory()) {
        return;
    }

    File entry = root.openNextFile();
    while (entry) {
        if (!entry.isDirectory()) {
            bool ok = bt_send_file(entry.path());
            if (ok) {
                LITTLEFS.remove(entry.path());
            }
        }
        entry = root.openNextFile();
    }
}

#endif // _BLUETOOTH_H_
