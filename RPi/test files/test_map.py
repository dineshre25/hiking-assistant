import db
import hike

hubdb = db.HubDatabase()

# fake a hiking route around Helsinki city center
s = hike.HikeSession()
s.km = 3.5
s.steps = 5000
s.start_time = "2026-03-05 10:00:00"
s.duration = 6647212
s.stop_time  = "2026-03-05 11:00:00"
s.calc_kcal(55)

# a walking route around Helsinki - enough points to see a clear trail
s.coords = [
    (60.1699, 24.9384),  # Helsinki Central Station
    (60.1705, 24.9390),
    (60.1712, 24.9398),
    (60.1720, 24.9410),
    (60.1728, 24.9425),
    (60.1735, 24.9440),  # heading towards Senate Square
    (60.1740, 24.9450),
    (60.1745, 24.9460),
    (60.1750, 24.9470),
    (60.1698, 24.9502),  # Senate Square
    (60.1689, 24.9520),
    (60.1680, 24.9535),
    (60.1672, 24.9545),
    (60.1665, 24.9550),  # Market Square
    (60.1660, 24.9540),
    (60.1655, 24.9525),
    (60.1650, 24.9510),
    (60.1645, 24.9495),
    (60.1640, 24.9480),  # heading back
    (60.1638, 24.9460),
]

hubdb.save(s)
print(f"Saved test session with {len(s.coords)} GPS points")
print(f"Session: {s}")
