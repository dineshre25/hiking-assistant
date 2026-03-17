import bluetooth
import time
import json
import hike

WATCH_BT_MAC = 'XX:XX:XX:XX:XX:XX'
WATCH_BT_PORT = 1

class HubBluetooth:
    connected = False
    sock = None

    def wait_for_connection(self):
        if not self.connected:
            while True:
                print("Waiting for connection...")
                try:
                    self.sock = bluetooth.BluetoothSocket(bluetooth.RFCOMM)
                    self.sock.connect((WATCH_BT_MAC, WATCH_BT_PORT))
                    self.sock.settimeout(2)
                    self.connected = True
                    self.sock.send('c')
                    print("Connected to Watch!")
                    break
                except bluetooth.btcommon.BluetoothError:
                    time.sleep(1)
                except Exception as e:
                    print(e)
                    print("Hub: Error occured while trying to connect to the Watch.")

        print("WARNING Hub: already connected via Bluetooth.")

    def synchronize(self, callback):
        print("Synchronizing with watch...")
        remainder = b''
        while True:
            try:
                chunk = self.sock.recv(4096)  # larger buffer for JSON

                messages = chunk.split(b'\n')
                messages[0] = remainder + messages[0]
                remainder = messages.pop()

                if len(messages):
                    try:
                        print(f"received messages: {messages}")
                        sessions = HubBluetooth.messages_to_sessions(messages)
                        callback(sessions)
                        self.sock.send('r')
                        print(f"Saved. 'r' sent to the socket!")

                    except (AssertionError, ValueError) as e:
                        print(e)
                        print("WARNING: Receiver -> Message was corrupted. Aborting...")

            except KeyboardInterrupt:
                self.sock.close()
                raise KeyboardInterrupt("Shutting down the receiver.")

            except bluetooth.btcommon.BluetoothError as bt_err:
                if bt_err.errno == 11:
                    print("Lost connection with the watch.")
                    self.connected = False
                    self.sock.close()
                    break
                elif bt_err.errno == None:
                    self.sock.send('c')
                    print("Reminder sent to Watch.")

    @staticmethod
    def messages_to_sessions(messages: list[bytes]) -> list[hike.HikeSession]:
        return list(map(HubBluetooth.mtos, messages))

    @staticmethod
    def mtos(message: bytes) -> hike.HikeSession:
        """Transforms a single JSON message into a HikeSession object.

        Expected JSON format:
        {
            "session_id": 1,
            "steps": 5000,
            "km": 3.5,
            "start_time": "2026-03-05 10:00:00",
            "stop_time":  "2026-03-05 11:00:00",
            "coords": [
                [60.1699, 24.9384],
                [60.1705, 24.9390]
            ]
        }
        """
        m = message.decode('utf-8').strip()
        
        assert len(m) > 0, "MessageProcessingError -> Empty message received"
        
        try:
            data = json.loads(m)
        except json.JSONDecodeError as e:
            raise AssertionError(f"MessageProcessingError -> Invalid JSON: {e}")

        assert 'steps' in data, "MessageProcessingError -> Missing field: steps"
        assert 'km'    in data, "MessageProcessingError -> Missing field: km"

        hs = hike.HikeSession()
        hs.id         = data.get('session_id', 0)
        hs.steps      = int(data['steps'])
        hs.km         = float(data['km'])
        hs.start_time = data.get('start_time', None)
        hs.stop_time  = data.get('stop_time', None)
        hs.coords     = [(float(c[0]), float(c[1])) for c in data.get('coords', [])]

        return hs
