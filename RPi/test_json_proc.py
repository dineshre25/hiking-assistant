"""
test_json_proc.py

Tests the full pipeline from queue files -> json_proc -> DB.
Place id_1_step.json and id_1_gps.json in the queue dir before running,
or let this script copy them there automatically if they are in the same folder.

Usage:
    python3 test_json_proc.py
"""

import os
import sys
import json
import shutil
import sqlite3

# ---------------------------------------------------------------------------
# Adjust this if your queue dir is different
# ---------------------------------------------------------------------------
QUEUE_DIR = "/home/miniproject-a/Documents/esd-spring26_hiking-assistant/RPi/data/queue"
DB_FILE   = "sessions.db"

# If the test files are sitting next to this script, auto-copy them to queue
SCRIPT_DIR   = os.path.dirname(os.path.abspath(__file__))
STEP_FILE = "/home/miniproject-a/Documents/esd-spring26_hiking-assistant/RPi/data/queue/id_1_step.json"
GPS_FILE  = "/home/miniproject-a/Documents/esd-spring26_hiking-assistant/RPi/data/queue/id_1_gps.json"

# ---------------------------------------------------------------------------
# Helpers
# ---------------------------------------------------------------------------

PASS = "\033[92mPASS\033[0m"
FAIL = "\033[91mFAIL\033[0m"

def check(label, condition, detail=""):
    if condition:
        print(f"  [{PASS}] {label}")
    else:
        print(f"  [{FAIL}] {label}" + (f" — {detail}" if detail else ""))
    return condition


def setup_queue():
    """Copy the two test JSON files into the queue directory."""
    os.makedirs(QUEUE_DIR, exist_ok=True)

    for src in (STEP_FILE, GPS_FILE):
        if not os.path.exists(src):
            print(f"[ERROR] Test file not found: {src}")
            sys.exit(1)
        dst = os.path.join(QUEUE_DIR, os.path.basename(src))
        if os.path.abspath(src) != os.path.abspath(dst):
            shutil.copy(src, dst)
            print(f"  Copied {os.path.basename(src)} -> queue/")
        else:
            print(f"  {os.path.basename(src)} already in queue/")


def count_sessions_in_db():
    if not os.path.exists(DB_FILE):
        return 0
    con = sqlite3.connect(DB_FILE)
    cur = con.cursor()
    count = cur.execute("SELECT COUNT(*) FROM sessions").fetchone()[0]
    con.close()
    return count


def fetch_latest_session():
    con = sqlite3.connect(DB_FILE)
    cur = con.cursor()
    row = cur.execute(
        "SELECT session_id, start_time, stop_time, km, duration, steps, burnt_kcal FROM sessions ORDER BY session_id DESC LIMIT 1"
    ).fetchone()
    con.close()
    return row


def fetch_route_points(session_id):
    con = sqlite3.connect(DB_FILE)
    cur = con.cursor()
    rows = cur.execute(
        "SELECT latitude, longitude FROM route_points WHERE session_id = ?",
        (session_id,)
    ).fetchall()
    con.close()
    return rows


# ---------------------------------------------------------------------------
# Tests
# ---------------------------------------------------------------------------

def test_queue_files_exist():
    print("\n[1] Queue file setup")
    setup_queue()
    step_dst = os.path.join(QUEUE_DIR, "id_1_step.json")
    gps_dst  = os.path.join(QUEUE_DIR, "id_1_gps.json")
    check("id_1_step.json present in queue", os.path.exists(step_dst))
    check("id_1_gps.json present in queue",  os.path.exists(gps_dst))


def test_json_structure():
    print("\n[2] JSON structure validation")

    with open(STEP_FILE) as f:
        step = json.load(f)
    check("step file has session_id", "session_id" in step)
    check("step file has start_time", "start_time" in step)
    check("step file has stop_time",  "stop_time"  in step)
    check("step file has duration",   "duration"   in step)
    check("step file has steps",      "steps"      in step)

    with open(GPS_FILE) as f:
        gps = json.load(f)
    check("gps file has session_id", "session_id" in gps)
    check("gps file has coords",     "coords"     in gps)
    check("coords is a list",        isinstance(gps["coords"], list))
    if gps.get("coords"):
        first = gps["coords"][0]
        check("first coord has lat", "lat" in first)
        check("first coord has lon", "lon" in first)

    check("session_id matches between files", step["session_id"] == gps["session_id"],
          f"step={step['session_id']} gps={gps['session_id']}")


def test_processing_cycle():
    print("\n[3] json_proc processing cycle")

    before = count_sessions_in_db()
    print(f"  Sessions in DB before: {before}")

    import json_proc
    json_proc.run_processing_cycle()

    after = count_sessions_in_db()
    print(f"  Sessions in DB after:  {after}")
    check("one new session was saved", after == before + 1,
          f"expected {before + 1}, got {after}")


def test_db_content():
    print("\n[4] DB content verification")

    row = fetch_latest_session()
    if not check("session row exists in DB", row is not None):
        return

    session_id, start_time, stop_time, km, duration, steps, kcal = row

    with open(STEP_FILE) as f:
        expected = json.load(f)
    with open(GPS_FILE) as f:
        gps = json.load(f)

    check("start_time matches",  start_time == expected["start_time"],
          f"got {start_time}")
    check("stop_time matches",   stop_time  == expected["stop_time"],
          f"got {stop_time}")
    check("steps matches",       steps      == expected["steps"],
          f"got {steps}")
    check("duration matches",    duration   == expected["duration"],
          f"got {duration}")
    check("km > 0",              km > 0,
          f"got {km}")
    check("kcal > 0",            kcal > 0,
          f"got {kcal}")

    expected_coord_count = len(gps["coords"])
    route_points = fetch_route_points(session_id)
    check(f"route_points count matches ({expected_coord_count})",
          len(route_points) == expected_coord_count,
          f"got {len(route_points)}")

    # Spot-check first coordinate
    if route_points:
        first_lat, first_lon = route_points[0]
        exp_lat = gps["coords"][0]["lat"]
        exp_lon = gps["coords"][0]["lon"]
        check("first route point lat correct", abs(first_lat - exp_lat) < 0.0001,
              f"got {first_lat}")
        check("first route point lon correct", abs(first_lon - exp_lon) < 0.0001,
              f"got {first_lon}")


def test_queue_cleanup():
    print("\n[5] Queue cleanup")
    step_dst = os.path.join(QUEUE_DIR, "id_1_step.json")
    gps_dst  = os.path.join(QUEUE_DIR, "id_1_gps.json")
    check("step file removed from queue after processing", not os.path.exists(step_dst))
    check("gps file removed from queue after processing",  not os.path.exists(gps_dst))


# ---------------------------------------------------------------------------
# Main
# ---------------------------------------------------------------------------

if __name__ == "__main__":
    print("=" * 50)
    print("  Hiking Assistant — json_proc pipeline test")
    print("=" * 50)

    test_queue_files_exist()
    test_json_structure()
    test_processing_cycle()
    test_db_content()
    test_queue_cleanup()

    print("\n" + "=" * 50)
    print("  Done.")
    print("=" * 50)
