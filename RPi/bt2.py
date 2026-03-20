import bluetooth
import time
import json
import os

WATCH_BT_MAC = 'XX:XX:XX:XX:XX:XX'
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
        Scans for the watch by name, discovers the correct port, 
        and connects in a continuous loop.
        """
        while not self.connected:
            print(f"Scanning for device: {WATCH_NAME}...")
            
            # 1. Discover devices to find the MAC by Name
            target_address = None
            try:
                nearby_devices = bluetooth.discover_devices(lookup_names=True, flush_cache=True)
                for addr, name in nearby_devices:
                    if name == WATCH_NAME:
                        target_address = addr
                        break
            except bluetooth.BluetoothError as e:
                print(f"Scan failed: {e}. Retrying...")
                time.sleep(2)
                continue

            if not target_address:
                print("Watch not found in range. Retrying...")
                time.sleep(2)
                continue

            # 2. Discover the PORT (This fixes Error 52)
            print(f"Found {WATCH_NAME} at {target_address}. Searching for service port...")
            services = bluetooth.find_service(address=target_address)
            
            target_port = None
            for svc in services:
                if svc["protocol"] == "RFCOMM":
                    target_port = svc["port"]
                    break

            if target_port is None:
                print("Device found, but no RFCOMM service is active. Is the Watch app running?")
                time.sleep(2)
                continue

            # 3. Attempt Connection
            try:
                print(f"Connecting to {target_address} on port {target_port}...")
                self.sock = bluetooth.BluetoothSocket(bluetooth.RFCOMM)
                self.sock.connect((target_address, target_port))
                
                self.sock.settimeout(RECV_TIMEOUT_S)
                self.connected = True
                print("Connected to Watch successfully!")
                
                # Optional: Send confirmation char as per your requirements
                self.sock.send("c")
                
            except bluetooth.btcommon.BluetoothError as e:
                print(f"Connection failed (Error {e}). Peer might have reset. Retrying...")
                if self.sock:
                    self.sock.close()
                time.sleep(2)
            except Exception as e:
                print(f"Unexpected error: {e}")
                if self.sock:
                    self.sock.close()
                time.sleep(2)

    def synchronize(self):
        """Continuously receives newline-delimited JSON blobs from the Watch
        and writes each one as a file to the queue directory.

        Watch protocol (from bluetooth.h):
          - Sends JSON in 64-byte chunks with 10ms delay between chunks
          - Terminates each complete JSON with '\\n'
          - Waits up to BT_ACK_TIMEOUT_MS (5s) for 'r' ACK after each file
          - Stops sending if no ACK received

        RPi responsibilities:
          - Send 'r' after each successfully saved JSON — watch will not
            delete its local file or send the next one without it
          - Never send 'c' — watch does not expect or handle it
        """
        print("Listening for incoming files...")
        remainder = b''

        while self.connected:
            try:
                chunk = self.sock.recv(32768)
                if not chunk:
                    break

                messages, remainder = self._buffer_to_messages(chunk, remainder)

                for msg in messages:
                    success = self._save_to_queue(msg)
                    if success:
                        self.sock.send(b'r')  # ACK — watch is blocked waiting for this
                        print("ACK sent.")
                    else:
                        # Corrupted packet — do NOT send 'r'
                        # Watch will timeout and stop sending after BT_ACK_TIMEOUT_MS
                        print("Bad packet — no ACK sent, watch will retry or stop.")

            except bluetooth.btcommon.BluetoothError as bt_err:
                if bt_err.errno == 11:  # connection down
                    print("Lost connection with the Watch.")
                    self.connected = False
                    self.sock.close()
                    break
                elif bt_err.errno is None:  # socket timeout — just keep waiting
                    pass                    # do NOT send 'c', watch doesn't expect it

            except Exception as e:
                print(f"Sync Error: {e}")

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