"""Generates the simulated city and the dashboard-camera video of each car in the fleet.

    python -m ojo_ml.city

Outputs in data/:
    city.json      streets, routes and ground-truth potholes (for evaluation and the dashboard)
    car<N>.drive   camera video + position per frame (played by /dev/cameraN on QNX)
The .drive format is documented in core/include/ojo/drive.h.
"""
import json
import struct

import numpy as np

from .paths import DATA
from .roadsim import H, W, World

SEG_LEN = 200.0
STREETS = ["Calle 10", "Carrera 7", "Avenida 68", "Calle 26", "Carrera 15", "Calle 80"]
POTHOLES = [3, 9, 8, 1, 2, 4]          # Carrera 7 and Avenida 68 are in bad shape
ROUTES = {0: [0, 1, 2], 1: [5, 1, 2], 2: [0, 3, 4]}   # shared streets -> fleet learning
CONDITIONS = [{}, {"night": True, "bright": 1.1}, {"rain": True, "bright": 0.9}]
FPS, SPEED = 10.0, 11.0                # ~40 km/h


def build_streets(seed=7):
    return [World(SEG_LEN, seed=seed * 100 + i, n_potholes=n) for i, n in enumerate(POTHOLES)]


def route_world(streets, route):
    """Concatenates the streets of a route into one continuous world."""
    w = World.__new__(World)
    w.rng = np.random.default_rng(1234)
    w.length = SEG_LEN * len(route)
    w.tex = np.concatenate([streets[i].tex for i in route])
    w.xs = streets[0].xs
    w.ss = (np.arange(w.tex.shape[0]) + 0.5) * (streets[0].ss[1] - streets[0].ss[0])
    w.potholes = [(s + k * SEG_LEN, x, r) for k, i in enumerate(route) for (s, x, r) in streets[i].potholes]
    return w


def write_drive(path, world, car, route, cond):
    rng = np.random.default_rng(car)
    n = int((world.length - 15) / (SPEED / FPS))
    with open(path, "wb") as f:
        f.write(b"OJOB" + struct.pack("<IIIIfII", 1, W, H, n, FPS, car, len(route)))
        f.write(struct.pack(f"<{len(route)}I", *route))
        f.write(struct.pack(f"<{len(route)}f", *[k * SEG_LEN for k in range(len(route))]))
        for k in range(n):
            s = k * SPEED / FPS
            frame, _ = world.render(s, cond, rng)
            seg = min(int(s // SEG_LEN), len(route) - 1)
            f.write(struct.pack("<Iff", route[seg], s - seg * SEG_LEN, SPEED))
            f.write(frame.tobytes())
    return n


def main():
    DATA.mkdir(exist_ok=True)
    streets = build_streets()
    city = {
        "seg_len": SEG_LEN,
        "streets": [{"id": i, "name": name,
                     "potholes": [{"s": round(s, 2), "x": round(x, 2), "r": round(r, 2)} for s, x, r in streets[i].potholes]}
                    for i, name in enumerate(STREETS)],
        "routes": {str(k): v for k, v in ROUTES.items()},
    }
    (DATA / "city.json").write_text(json.dumps(city, indent=1, ensure_ascii=False) + "\n")
    for car, route in ROUTES.items():
        n = write_drive(DATA / f"car{car}.drive", route_world(streets, route), car, route, CONDITIONS[car])
        print(f"car{car}.drive  route={[STREETS[i] for i in route]}  frames={n}  conditions={CONDITIONS[car] or 'day'}")


if __name__ == "__main__":
    main()
