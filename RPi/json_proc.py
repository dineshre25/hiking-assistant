import os, json, time
import hike, db

QUEUE_DIR = "/home/miniproject-a/Documents/esd-spring26_hiking-assistant/RPi/data/queue"
hubdb = db.HubDatabase()
waiting_room = {} 

def run_processing_cycle():
    if not os.path.exists(QUEUE_DIR): return
    
    files = sorted(os.listdir(QUEUE_DIR))
    processed_files = []

    for fname in files:
        path = os.path.join(QUEUE_DIR, fname)
        try:
            with open(path, 'r') as f:
                data = json.load(f)
            
            sid = data['session_id']
            if sid not in waiting_room:
                waiting_room[sid] = {"metrics": None, "gps": None, "files": []}
            
            # Identify and store
            if "steps" in data:
                waiting_room[sid]["metrics"] = data
            elif "coords" in data:
                waiting_room[sid]["gps"] = data
            
            waiting_room[sid]["files"].append(path)

            # THE MAGIC: If both arrived, merge and save
            if waiting_room[sid]["metrics"] and waiting_room[sid]["gps"]:
                save_complete_session(sid)
                # Cleanup files
                for f_to_del in waiting_room[sid]["files"]:
                    if os.path.exists(f_to_del): os.remove(f_to_del)
                del waiting_room[sid]

        except Exception as e:
            print(f"Error processing {fname}: {e}")

def save_complete_session(sid):
    m = waiting_room[sid]["metrics"]
    g = waiting_room[sid]["gps"]
    
    # 1. Create one Session Object
    s = hike.HikeSession()
    s.id = sid
    s.start_time = m['start_time']
    s.stop_time = m['stop_time']
    s.duration = m['duration'] # from Stepfile
    s.steps = m['steps']       # from Stepfile
    
    # 2. Extract Coords and Calculate KM
    s.coords = [(c['lat'], c['lon']) for c in g['coords']]
    s.km = calculate_dist(s.coords) # Helper function needed
    
    # 3. Get weight and Calc Calories
    weight = hubdb.get_user_weight()
    s.calc_kcal(weight)
    
    # 4. Save to one row in DB
    hubdb.save(s)
    print(f"✅ Session {sid} fully merged and saved to DB.")

def calculate_dist(coords):
    # Basic logic: You can add Haversine here later
    # For now, returning a placeholder or 0.0
    return len(coords) * 0.01
