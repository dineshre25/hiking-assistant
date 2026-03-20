import bluetooth
import time
import json
import os

WATCH_BT_MAC = '44:17:93:88:D1:C6'
WATCH_NAME = "HikeWatchC"
WATCH_BT_PORT = 1
QUEUE_DIR = "/home/miniproject-a/Documents/esd-spring26_hiking-assistant/RPi/data/queue"

# Must match BT_ACK_TIMEOUT_MS on the watch (5s)
# We set ours slightly higher so we never timeout before the watch does
RECV_TIMEOUT_S = 6

class HubBluetooth:
    """Handles Bluetooth pairing and synchronization with the Watch.

    Attributes:
        connected: A boolean indicating if the connection is currently established with the Watch.
        sock: the socket object created with bluetooth.BluetoothSocket(),
              through which the Bluetooth communication is handled.
    """

    connected = False
    sock = None

    def wait_for_connection(self):
        """
        Connects directly to Port 1 and performs the 'v' handshake.
        """
        while not self.connected:
            print(f"Attempting to connect to {WATCH_BT_MAC} on Port 1...")
            
            try:
                self.sock = bluetooth.BluetoothSocket(bluetooth.RFCOMM)
                # Hardcoding Port 1 is safer for ESP32 SPP than find_service
                self.sock.connect((WATCH_BT_MAC, 1)) 
                self.sock.settimeout(5)
                
                print("Socket open. Waiting for 'v' handshake from watch...")
                
                # The Watch is programmed to send 'v' immediately upon connection
                handshake = self.sock.recv(1)
                
                if handshake == b'v':
                    print("Received 'v'. Replying with 'v'...")
                    self.sock.send(b'v')
                    self.connected = True
                    print("Handshake complete! Ready to sync.")
                else:
                    print(f"Handshake failed. Received: {handshake}")
                    self.sock.close()
                    time.sleep(2)

            except bluetooth.btcommon.BluetoothError as e:
                # Error 111 (Connection Refused) hits here
                print(f"Connection failed: {e}. Retrying in 3s...")
                if self.sock:
                    self.sock.close()
                time.sleep(3)
            except Exception as e:
                print(f"Unexpected error: {e}")
                if self.sock:
                    self.sock.close()
                time.sleep(3)

    def synchronize(self):
        """
        Receives JSON blobs and sends 'r' ACKs. 
        Exits when the Watch closes the connection after a batch.
        """
        print("Listening for incoming files...")
        remainder = b''

        while self.connected:
            try:
                chunk = self.sock.recv(32768)
                if not chunk:
                    print("Watch closed the connection (Batch complete).")
                    self.connected = False
                    break

                messages, remainder = self._buffer_to_messages(chunk, remainder)

                for msg in messages:
                    if self._save_to_queue(msg):
                        self.sock.send(b'r')  # Send ACK so watch deletes the file
                        print("ACK 'r' sent.")

            except bluetooth.btcommon.BluetoothError as bt_err:
                print(f"Sync interrupted: {bt_err}")
                self.connected = False
                break
            except Exception as e:
                print(f"Sync Error: {e}")
                self.connected = False
                break
        
        if self.sock:
            self.sock.close()

    def _buffer_to_messages(self, chunk, remainder):
        """Stitches incoming chunk with any leftover bytes, splits on newline.
        Returns complete messages and the new remainder.
        """
        full_data = remainder + chunk
        messages = full_data.split(b'\n')
        new_remainder = messages.pop()  # last element is empty or partial
        return messages, new_remainder

    def _save_to_queue(self, msg_bytes):
        """Validates that msg_bytes is a non-empty valid JSON blob,
        then writes it as a timestamped file to the queue directory.
        Does NOT interpret the contents — that is json_proc.py's job.
        """
        if not msg_bytes.strip():
            return False

        try:
            data = json.loads(msg_bytes.decode('utf-8'))
        except (json.JSONDecodeError, UnicodeDecodeError):
            print("Dropped a corrupted packet.")
            return False

        try:
            ts = int(time.time() * 1000)
            sid = data.get('session_id', 'unknown')
            filename = f"sid{sid}_{ts}.json"
            path = os.path.join(QUEUE_DIR, filename)
            with open(path, 'w') as f:
                json.dump(data, f)
            print(f"Queued: {filename}")
            return True
        except IOError as e:
            print(f"Disk write error: {e}")
            return False


if __name__ == "__main__":
    hub_bt = HubBluetooth()
    while True:
        hub_bt.wait_for_connection()
        hub_bt.synchronize()