import time
import threading

import db
import bt2
import json_proc

hubdb = db.HubDatabase()
hubbt = bt2.HubBluetooth()


def proc_loop():
    """Periodically processes any files sitting in the queue directory
    and saves complete sessions to the database.
    Runs on its own thread so it never blocks the Bluetooth receiver.
    """
    while True:
        json_proc.run_processing_cycle()
        time.sleep(5)


def main():
    print("Starting Bluetooth receiver.")

    t = threading.Thread(target=proc_loop, daemon=True)
    t.start()
    print("Queue processor started.")

    try:
        while True:
            hubbt.wait_for_connection()
            hubbt.synchronize()

    except KeyboardInterrupt:
        print("CTRL+C Pressed. Shutting down the server...")

    except Exception as e:
        print(f"Unexpected shutdown...")
        print(f"ERROR: {e}")
        hubbt.sock.close()
        raise e


if __name__ == "__main__":
    main()
