"""Scores a learned map against the ground truth in data/city.json.

    python3 tests/eval_map.py data/city.json build/host/map.json [--min-precision 0.8]
"""
import argparse
import json
import math
import sys

CONFIRMED = 0.88   # matches OJO_MAP_CONFIRM (log-odds 2.0)
MATCH_M = 3.0


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("city")
    ap.add_argument("map")
    ap.add_argument("--min-precision", type=float, default=0.0)
    args = ap.parse_args()
    city, learned = json.load(open(args.city)), json.load(open(args.map))

    driven = {s for route in city["routes"].values() for s in route}
    truth = [(st["id"], p["s"], p["x"]) for st in city["streets"] if st["id"] in driven for p in st["potholes"]]
    confirmed = [p for p in learned["potholes"] if p["p"] >= CONFIRMED]

    used, errors = set(), []
    for seg, s, x in truth:
        cands = [p for p in confirmed if p["seg"] == seg and p["id"] not in used]
        best = min(cands, key=lambda p: math.hypot(p["s"] - s, p["x"] - x), default=None)
        if best and math.hypot(best["s"] - s, best["x"] - x) < MATCH_M:
            used.add(best["id"])
            errors.append(math.hypot(best["s"] - s, best["x"] - x))
    tp = len(errors)
    precision = tp / max(1, len(confirmed))
    print(f"map evaluation: {len(truth)} real potholes on driven streets, {len(confirmed)} confirmed, "
          f"{tp} correct, {len(confirmed) - tp} false -> recall {tp / max(1, len(truth)):.2f}, "
          f"precision {precision:.2f}, mean position error {sum(errors) / max(1, tp):.2f} m")
    sys.exit(0 if precision >= args.min_precision else 1)


if __name__ == "__main__":
    main()
