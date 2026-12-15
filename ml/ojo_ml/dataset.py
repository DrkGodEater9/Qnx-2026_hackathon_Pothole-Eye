"""Builds a labelled patch dataset from the simulated camera.

    python -m ojo_ml.dataset --out /tmp/train.npz --seed 1
    python -m ojo_ml.dataset --out /tmp/val.npz --seed 2 --worlds 20
"""
import argparse

import numpy as np

from .roadsim import World, patch_labels, patches, random_cond


def build(worlds: int, frames: int, seed: int):
    rng = np.random.default_rng(seed)
    xs, ys = [], []
    for wi in range(worlds):
        world = World(160, seed=seed * 10000 + wi, n_potholes=int(rng.integers(8, 22)))
        for _ in range(frames):
            frame, truth = world.render(rng.uniform(0, 140), random_cond(rng), rng)
            xs.append(patches(frame))
            ys.append(patch_labels(truth))
    return np.concatenate(xs), np.concatenate(ys)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--worlds", type=int, default=80)
    ap.add_argument("--frames", type=int, default=40, help="frames per world")
    ap.add_argument("--seed", type=int, default=0)
    ap.add_argument("--out", required=True)
    args = ap.parse_args()
    x, y = build(args.worlds, args.frames, args.seed)
    np.savez_compressed(args.out, X=x, Y=y)
    print(f"{args.out}: {x.shape[0]} patches, positive={int((y == 1).sum())} "
          f"negative={int((y == 0).sum())} ignored={int((y == -1).sum())}")


if __name__ == "__main__":
    main()
