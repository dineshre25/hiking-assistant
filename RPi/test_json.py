"""
seed_db.py

Drives the REAL pipeline: queue files -> json_proc -> DB.
No invented values — everything goes through your actual code.

Usage:
    python3 seed_db.py           # process whatever is in the queue right now
    python3 seed_db.py --clean   # wipe DB first, then process queue

After running, open http://localhost:5000 to verify the dashboard.
"""

import sys
import os
import sqlite3

import db
import json_proc

QUEUE_DIR = json_proc.QUEUE_DIR
DB_FILE   = db.DB_FILE_NAME

# ---------------------------------------------------------------------------
# Helpers
# ---------------------------------------------------------------------------

def count_sessions():
    if not os.path.exists(DB_FILE):
        return 0
    con = sqlite3.connect(DB_FILE)
    count = con.execute("SELECT COUNT(*) FROM sessions").fetchone()[0]
    con.close()
    return count

def print_sessions():
    """Print everything currently in the DB so you can eyeball it."""
    con = sqlite3.connect(DB_FILE)
    sessions = con.execute(
        "SELECT session_id, start_time, stop_time, km, duration, steps, burnt_kcal FROM sessions ORDER BY session_id"
    ).fetchall()
    con.close()

    if not sessions:
        print("  (no sessions in DB)")
        return

    print(f"  {'ID':<5} {'start_time':<22} {'stop_time':<22} {'km':<8} {'dur(ms)':<12} {'steps':<8} {'kcal':<8}")
    print("  " + "-" * 90)
    for row in sessions:
        sid, start, stop, km, dur, steps, kcal = row
        print(f"  {sid:<5} {str(start):<22} {str(stop):<22} {str(km):<8} {str(dur):<12} {str(steps):<8} {round(kcal,1) if kcal else 'N/A'}")

def print_route_points():
    con = sqlite3.connect(DB_FILE)
    rows = con.execute(
        "SELECT session_id, COUNT(*) FROM route_points GROUP BY session_id"
    ).fetchall()
    con.close()
    if not rows:
        print("  (no route points in DB)")
        return
    for sid, count in rows:
        print(f"  session {sid}: {count} GPS points")

def clean_db():
    con = sqlite3.connect(DB_FILE)
    con.execute("DELETE FROM route_points")
    con.execute("DELETE FROM sessions")
    con.commit()
    con.close()
    print("  DB wiped.\n")

def list_queue():
    if not os.path.exists(QUEUE_DIR):
        print(f"  Queue dir not found: {QUEUE_DIR}")
        return []
    files = sorted(os.listdir(QUEUE_DIR))
    return [f for f in files if f.endswith('.json')]

# ---------------------------------------------------------------------------
# Main
# ---------------------------------------------------------------------------

if __name__ == "__main__":

    print("=" * 55)
    print("  Hiking Assistant — pipeline seed & verify")
    print("=" * 55)

    # 0. Optionally wipe DB
    if "--clean" in sys.argv:
        print("\n[0] Cleaning DB")
        clean_db()

    # 1. Show what's in the queue
    print("\n[1] Files in queue")
    queue_files = list_queue()
    if not queue_files:
        print("  Queue is empty — add your JSON files to:")
        print(f"  {QUEUE_DIR}")
        sys.exit(1)
    for f in queue_files:
        print(f"  {f}")

    # 2. Run the real pipeline
    print("\n[2] Running json_proc.run_processing_cycle()")
    before = count_sessions()
    print(f"  Sessions in DB before: {before}")

    json_proc.run_processing_cycle()

    after = count_sessions()
    print(f"  Sessions in DB after:  {after}")
    added = after - before
    if added > 0:
        print(f"  +{added} session(s) saved.")
    else:
        print("  WARNING: no new sessions were saved.")
        print("  Check that both step + gps files for the same session_id are in the queue.")

    # 3. Print DB contents
    print("\n[3] Sessions in DB")
    print_sessions()

    print("\n[4] Route points in DB")
    print_route_points()

    # 5. Remaining queue files (should be empty if everything paired up)
    print("\n[5] Remaining files in queue after processing")
    remaining = list_queue()
    if remaining:
        print(f"  WARNING: {len(remaining)} file(s) still in queue (waiting for their pair):")
        for f in remaining:
            print(f"    {f}")
    else:
        print("  Queue is clean — all files were paired and processed.")

    print("\n" + "=" * 55)
    print("  Open http://localhost:5000 to verify the dashboard.")
    print("=" * 55)
