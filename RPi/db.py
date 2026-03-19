import sqlite3

import hike
import threading

"""
DB_FILE_NAME: The database is saved as a file named sessions.db.
DB_SESSION_TABLE: Defines the table name (sessions) and four columns: session_id (the unique key), km, steps, and burnt_kcal

"""

DB_FILE_NAME = 'sessions.db'

DB_SESSION_TABLE = {
    "name": "sessions",
    "cols": [
        "session_id INTEGER PRIMARY KEY AUTOINCREMENT",
        "start_time TEXT",
        "stop_time TEXT",
        "km REAL",
        "duration INTEGER",   
        "steps INTEGER",
        "burnt_kcal REAL",
    ]
}
# lock object so multithreaded use of the same
# HubDatabase object 

class HubDatabase:
    """Hiking sesssion database interface class.

    An object of this class enables easy retreival and management of the
    hiking database content. If the database does not exist, the instantiation
    of this class will create the database inside `DB_FILE_NAME` file.
    
    Arguments:
        lock: lock object so multithreaded use of the same HubDatabase object
              is safe. sqlite3 does not allow the same cursor object to be
              used concurrently.
        con: sqlite3 connection object
        cur: sqlite3 cursor object
    """

    lock = threading.Lock()  #this "Lock" ensures that only one function (like save or delete) runs at a time.


    """
    Connects to the database and automatically creates the sessions table if it doesn't already exist.
    """
    def __init__(self):
        self.con = sqlite3.connect(DB_FILE_NAME, check_same_thread=False)
        self.cur = self.con.cursor()

        # change this for database creation
        for t in (DB_SESSION_TABLE):
            create_table_sql = """CREATE TABLE IF NOT EXISTS sessions (
                session_id  INTEGER PRIMARY KEY AUTOINCREMENT,
                start_time  TEXT,
                stop_time   TEXT,
                km          REAL,
                duration    INTEGER,
                steps       INTEGER,
                burnt_kcal  REAL
            )"""
            self.cur.execute(create_table_sql)
            self.cur.execute("""
                CREATE TABLE IF NOT EXISTS route_points (
                point_id    INTEGER PRIMARY KEY AUTOINCREMENT,
                session_id  INTEGER,
                latitude    REAL,
                longitude   REAL,
                timestamp   TEXT,
                FOREIGN KEY (session_id) REFERENCES sessions(session_id)
            )       
            """)
            self.cur.execute("""CREATE TABLE IF NOT EXISTS settings (
            key   TEXT PRIMARY KEY,
            value REAL
            )""")
            self.cur.execute("INSERT OR IGNORE INTO settings (key, value) VALUES ('weight', 70.0)")


        self.con.commit()

    """
    Takes a hike.HikeSession object, calculates the next available ID, and inserts it into the database
    """
    def save(self, s: hike.HikeSession):
        
        """
        sessions = self.get_sessions()

        if len(sessions) > 0:
            s.id = sorted(sessions, key=lambda sess: sess.id)[-1].id + 1
        else:
            s.id = 1
        """

        try:
            self.lock.acquire()

            try:
                self.cur.execute(
                    "INSERT INTO sessions (start_time, stop_time, km, duration, steps, burnt_kcal) VALUES (?, ?, ?, ?, ?, ?)",
                    (s.start_time, s.stop_time, s.km, s.duration, s.steps, s.kcal)
                )
                session_id = self.cur.lastrowid
                
                for (lat, lon) in s.coords:
                    self.cur.execute(
                        "INSERT INTO route_points (session_id, latitude, longitude, timestamp) VALUES (?, ?, ?, ?)",
                        (session_id, lat, lon, None)
                    )

            except sqlite3.IntegrityError:
                print("WARNING: Session ID already exists in database! Aborting saving current session.")
            except Exception as e:
                print(f"WARNING: Failed to save session. Rolling back. Error: {e}")
                self.con.rollback()  # undo partial writes if route_points insert fails midway

            self.con.commit()
        finally:
            self.lock.release()

    """
    Removes a specific session based on its ID.
    """
    def delete(self, session_id: int):
        try:
            self.lock.acquire()

            self.cur.execute(f"DELETE FROM {DB_SESSION_TABLE['name']} WHERE session_id = {session_id}")
            self.con.commit()
        finally:
            self.lock.release()

    """
    Retrieves all rows from the database and converts them into a list of Hike objects
    """
    def get_sessions(self) -> list[hike.HikeSession]:
        try:
            self.lock.acquire()
            rows = self.cur.execute(f"SELECT * FROM {DB_SESSION_TABLE['name']}").fetchall()
        finally:
            self.lock.release()

        return list(map(lambda r: hike.from_list(r), rows))

    """
    Fetches a single specific hiking session
    """
    def get_session(self, session_id: int) -> hike.HikeSession:
        try:
            self.lock.acquire()
            rows = self.cur.execute(f"SELECT * FROM {DB_SESSION_TABLE['name']} WHERE session_id = {session_id}").fetchall()
        finally:
            self.lock.release()

        return hike.from_list(rows[0])

    """
    A "cleanup" method that closes the database connection when the object is destroyed.
    """
    def __del__(self):
        self.cur.close()
        self.con.close()

    """
    
    """
    def get_route_points(self, session_id: int) -> list:
        try:
            self.lock.acquire()
            rows = self.cur.execute(
                "SELECT latitude, longitude FROM route_points WHERE session_id = ?",
                (session_id,)
            ).fetchall()
        finally:
            self.lock.release()
        return rows  # list of (lat, lon) tuples
        
    def get_user_weight(self) -> float:
        try:
            self.lock.acquire()
            row = self.cur.execute(
                "SELECT value FROM settings WHERE key = 'weight'"
            ).fetchone()
        finally:
            self.lock.release()
        return row[0] if row else 70.0

    def update_user_weight(self, weight: float):
        try:
            self.lock.acquire()
            self.cur.execute(
                "INSERT OR REPLACE INTO settings (key, value) VALUES ('weight', ?)",
                (weight,)
            )
            self.con.commit()
        finally:
            self.lock.release()
