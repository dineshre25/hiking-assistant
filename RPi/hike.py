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
        self.stop_time = None
        self.coords = []  


    # represents a computationally intensive calculation done by lazy execution.
    def calc_kcal(self):
        self.kcal = MET_HIKING * KCAL_PER_STEP * self.steps

    def __repr__(self):
        return f"HikeSession{{{self.id}, {self.km}(km), {self.steps}(steps), {self.kcal:.2f}(kcal)}}"

def to_list(s: HikeSession) -> list:
    return [s.id, s.start_time, s.stop_time, s.km, s.steps, s.kcal]

def from_list(l: list) -> HikeSession:
    s = HikeSession()
    s.id         = l[0]
    s.start_time = l[1]
    s.stop_time  = l[2]
    s.km         = l[3]
    s.steps      = l[4]
    s.kcal       = l[5]
    return s
