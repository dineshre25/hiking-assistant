import bluetooth
import time
import json
import os

WATCH_BT_MAC = 'XX:XX:XX:XX:XX:XX'
WATCH_BT_PORT = 1
QUEUE_DIR = "/home/miniproject-a/Documents/esd-spring26_hiking-assistant/RPi/data/queue"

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
        """Synchronous function continuously trying to connect to the Watch by 1 sec intervals.
        If a connection has been made, it sends the watch a `c` ASCII character as a confirmation.
        """
        if not self.connected:
            while True:
                print("Waiting for connection...")
                try:
                    self.sock = bluetooth.BluetoothSocket(bluetooth.RFCOMM)
                    self.sock.connect((WATCH_BT_MAC, WATCH_BT_PORT))
                    self.sock.settimeout(2)
                    self.connected = True
                    self.sock.send(b'c')
                    print("Connected to Watch!")
                    break
                except bluetooth.btcommon.BluetoothError:
                    time.sleep(1)
                except Exception as e:
                    print(e)
                    print("Hub: Error occurred while trying to connect to the Watch.")

            print("Hub: Established Bluetooth connection with Watch!")
        else:
            print("WARNING Hub: already connected via Bluetooth.")

    def synchronize(self):
        """Continuously receives newline-delimited JSON blobs from the Watch
        and writes each one as a file to the queue directory.
        Sends 'r' ACK to the Watch on each successful save.
        Sends 'c' heartbeat if no data arrives (socket timeout).
        Breaks and allows reconnection if the connection drops.
        """
        print("Listening for incoming files...")
        remainder = b''

        while self.connected:
            try:
                chunk = self.sock.recv(32768)
                if not chunk:
                    break

                # Stitch with any leftover bytes from last recv, split on newline
                messages, remainder = self._buffer_to_messages(chunk, remainder)

                for msg in messages:
                    success = self._save_to_queue(msg)
                    if success:
                        self.sock.send(b'r')  # ACK per SRS: watch only deletes after ACK

            except bluetooth.btcommon.BluetoothError as bt_err:
                if bt_err.errno == 11:  # connection down
                    print("Lost connection with the Watch.")
                    self.connected = False
                    self.sock.close()
                    break
                elif bt_err.errno is None:  # caused by socket.settimeout — send heartbeat
                    self.sock.send(b'c')
                    print("Heartbeat 'c' sent to Watch.")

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
            # Validate it's well-formed JSON — nothing more
            data = json.loads(msg_bytes.decode('utf-8'))
        except (json.JSONDecodeError, UnicodeDecodeError):
            print("Dropped a corrupted packet.")
            return False

        try:
            ts = int(time.time() * 1000)
            sid = data.get('session_id', 'unknown')
            # Let json_proc.py figure out type from contents — just timestamp it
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
