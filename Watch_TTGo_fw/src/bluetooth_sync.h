#ifndef _BLUETOOTH_SYNC_H_
#define _BLUETOOTH_SYNC_H_

#include "config.h"

#define CHUNK_SIZE      64    
#define ACK_TIMEOUT_MS  5000  
#define ACK_CHAR        'r'   
#define HANDSHAKE_CHAR  'c'   


/**
 * @brief Checks for a handshake character from the remote device.
 * @return true if handshake is received, false otherwise.
 */
bool bt_check_handshake();

/**
 * @brief Waits for an ACK from the remote device.
 * @return true if ACK is received within timeout, false otherwise.
 */
bool bt_wait_for_ack();

/**
 * @brief Sends a file over Bluetooth.
 * @param path The path of the file to send.
 * @return true on success, false otherwise.
 */
bool bt_send_file(const char *path);

/**
 * @brief Synchronizes all session files with the remote device.
 * @param dir The directory to scan for session files.
 */
void bt_sync_all(const char *dir);

/**
 * @brief Checks if there are any session files to sync.
 * @return true if session files exist, false otherwise.
 */
bool hasSessionFiles();


#endif //_BLUETOOTH_SYNC_H_