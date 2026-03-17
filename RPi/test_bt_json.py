from bt_json import HubBluetooth
import json

# test valid JSON message
msg = json.dumps({
    "session_id": 1,
    "steps": 5000,
    "km": 3.5,
    "start_time": "2026-03-05 10:00:00",
    "stop_time":  "2026-03-05 11:00:00",
    "coords": [[60.1699, 24.9384], [60.1705, 24.9390]]
}).encode('utf-8')

s = HubBluetooth.mtos(msg)
print(f"Test 1 - Parsed session: {s}")
assert s.steps == 5000
assert s.km == 3.5
assert len(s.coords) == 2
print("Test 1 passed!")

# test missing fields
try:
    bad_msg = json.dumps({"session_id": 2}).encode('utf-8')
    HubBluetooth.mtos(bad_msg)
    print("Test 2 FAILED - should have raised AssertionError")
except AssertionError as e:
    print(f"Test 2 passed - correctly caught: {e}")

# test invalid JSON
try:
    HubBluetooth.mtos(b'not json at all')
    print("Test 3 FAILED - should have raised AssertionError")
except AssertionError as e:
    print(f"Test 3 passed - correctly caught: {e}")

print("\nAll tests passed!")
