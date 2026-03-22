import hike
import db

# ── Test 1: HikeSession basics ──────────────────────────────────────────────
s1 = hike.HikeSession()
s1.km = 5.2
s1.steps = 6500
s1.calc_kcal()
print(f"Test 1 - Basic session: {s1}")
print(f"Test 1 - Calories: {s1.kcal}")

# ── Test 2: coords are instance-level (the bug we fixed) ────────────────────
s2 = hike.HikeSession()
s3 = hike.HikeSession()
s2.coords.append((64.83, 24.83))
print(f"\nTest 2 - s2 coords: {s2.coords}")  # should have 1 coord
print(f"Test 2 - s3 coords: {s3.coords}")    # should be empty, NOT share s2's data

# ── Test 3: Save to database ─────────────────────────────────────────────────
hubdb = db.HubDatabase()

s4 = hike.HikeSession()
s4.km = 3.1
s4.steps = 4200
s4.start_time = "2026-03-05 10:00:00"
s4.stop_time  = "2026-03-05 11:00:00"
s4.coords = [(64.83, 24.83), (64.84, 24.84), (64.85, 24.85)]
s4.calc_kcal()
hubdb.save(s4)
print(f"\nTest 3 - Saved session: {s4}")

# ── Test 4: Retrieve sessions ────────────────────────────────────────────────
sessions = hubdb.get_sessions()
print(f"\nTest 4 - Sessions in DB: {sessions}")

# ── Test 5: Retrieve specific session ────────────────────────────────────────
fetched = hubdb.get_session(1)
print(f"\nTest 5 - Fetched session by ID: {fetched}")

"""
# ── Test 6: Delete session ───────────────────────────────────────────────────
hubdb.delete(1)
sessions_after = hubdb.get_sessions()
print(f"\nTest 6 - Sessions after delete: {sessions_after}") 
"""
