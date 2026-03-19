MET_HIKING = 6
KCAL_PER_STEP = 0.04

class HikeSession:
    """
    id = 0
    km = 0
    steps = 0
    kcal = -1
    coords = []
"""

class HikeSession:
    def __init__(self):  
        self.id = 0
        self.km = 0
        self.steps = 0
        self.kcal = -1
        self.start_time = None
        self.duration = 0
        self.stop_time = None
        self.coords = []  

    def calc_kcal(self, weight_kg):
        """
        Formula: calories = T × MET × 3.5 × W / (200 × 60)
        T: duration in seconds
        MET: 6.0 (for hiking)
        W: weight_kg
        """
        T = self.duration/1000              #convert ms to s
        W = weight_kg
        
        # Accurate formula from your SRS research
        self.kcal = (T * MET_HIKING * 3.5 * W) / (12000) # 12000 is 200 * 60

    def __repr__(self):
        return f"HikeSession{{{self.id}, {self.km}(km), {self.steps}(steps), {self.kcal:.2f}(kcal)}}"

def to_list(s: HikeSession) -> list:
    return [s.id, s.start_time, s.stop_time, s.km, s.duration, s.steps, s.kcal]

def from_list(l: list) -> HikeSession:
    s = HikeSession()
    s.id         = l[0]
    s.start_time = l[1]
    s.stop_time  = l[2]
    s.km         = l[3]
    s.duration   = l[4]
    s.steps      = l[5]
    s.kcal       = l[6]
    return s
