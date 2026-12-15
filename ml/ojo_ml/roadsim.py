"""Simulated dashboard camera: a road in perspective with potholes and look-alike distractors.

The world is painted once as a top-down texture (5 cm per texel) and every camera frame is
sampled from it with a pinhole projection, so the video stays coherent while the car moves.
The same frames are used for training and for the QNX demo. Geometry must match
core/include/ojo/camera.h.
"""
import numpy as np

W, H = 192, 128          # camera resolution (8-bit grayscale)
HORIZON = 36             # image row of the horizon
F = 160.0                # focal length in pixels
CAM_H = 1.3              # camera height (m)
CX = W / 2
RES = 0.05               # metres per world texel
ROAD_HALF = 3.5          # two-lane road
WORLD_HALF = 8.0         # modelled width on each side
EGO_X = 1.75             # the car drives in the right lane
PATCH, STRIDE = 32, 16
GRID_Y = [48, 64, 80, 96]
GRID_X = list(range(0, W - PATCH + 1, STRIDE))


def _blob(rng, r, n=64):
    """Irregular outline: radius per angle with random harmonics."""
    th = np.linspace(0, 2 * np.pi, n, endpoint=False)
    rad = np.ones(n)
    for k in range(2, 6):
        rad += rng.normal(0, 0.12 / k * 2) * np.cos(k * th + rng.uniform(0, 6.28))
    return r * np.clip(rad, 0.5, 1.6)


class World:
    def __init__(self, length_m=200.0, seed=0, n_potholes=None, distractors=True):
        rng = self.rng = np.random.default_rng(seed)
        self.length = length_m
        ns, nx = int(length_m / RES), int(2 * WORLD_HALF / RES)
        xs = (np.arange(nx) + 0.5) * RES - WORLD_HALF
        ss = (np.arange(ns) + 0.5) * RES
        self.xs, self.ss = xs, ss
        X, S = np.meshgrid(xs, ss)
        road = np.abs(X) <= ROAD_HALF
        base = rng.uniform(0.30, 0.42)
        n = rng.normal(0, 1, X.shape)
        n = (n + np.roll(n, 1, 0) + np.roll(n, 1, 1) + np.roll(n, -1, 0) + np.roll(n, -1, 1)) / 5  # soft grain
        tex = base + 0.05 * n
        # kerb/sidewalk and grass outside the road
        tex = np.where(road, tex, np.where(np.abs(X) < ROAD_HALF + 1.5, 0.55, 0.28) + rng.normal(0, 0.05, X.shape))
        # lane markings: dashed centre line, solid edges
        dash = (S % 9.0) < 3.0
        tex = np.where((np.abs(X) < 0.06) & dash, 0.85, tex)
        tex = np.where(np.abs(np.abs(X) - (ROAD_HALF - 0.1)) < 0.06, 0.8, tex)
        self.tex = tex.astype(np.float32)
        self.potholes = []   # (s, x, radius)
        if n_potholes is None:
            n_potholes = rng.poisson(length_m / 25)
        for _ in range(n_potholes):
            self.add_pothole(rng.uniform(8, length_m - 2), rng.uniform(-ROAD_HALF + 0.5, ROAD_HALF - 0.5),
                             rng.uniform(0.2, 0.75))
        if distractors:
            for _ in range(rng.poisson(length_m / 12)):
                self._distractor(rng.integers(0, 5), rng.uniform(2, length_m - 2),
                                 rng.uniform(-ROAD_HALF + 0.4, ROAD_HALF - 0.4))

    def _idx(self, s, x, r):
        i0, i1 = max(0, int((s - r * 1.8) / RES)), min(len(self.ss), int((s + r * 1.8) / RES) + 1)
        j0, j1 = max(0, int((x + WORLD_HALF - r * 1.8) / RES)), min(len(self.xs), int((x + WORLD_HALF + r * 1.8) / RES) + 1)
        S, X = np.meshgrid(self.ss[i0:i1], self.xs[j0:j1], indexing="ij")
        return (slice(i0, i1), slice(j0, j1)), S - s, X - x

    def add_pothole(self, s, x, r):
        rng = self.rng
        sl, dS, dX = self._idx(s, x, r)
        rad = _blob(rng, r)
        ang = np.arctan2(dS, dX); d = np.hypot(dS, dX)
        edge = np.interp(ang, np.linspace(-np.pi, np.pi, len(rad), endpoint=False), rad, period=2 * np.pi)
        inside = d < edge
        rim = (d >= edge) & (d < edge * 1.25)
        t = self.tex[sl]
        depth = rng.uniform(0.04, 0.13)
        rel = d / np.maximum(edge, 1e-3)
        wall = np.clip(dS / max(r, 1e-3), -1, 1)          # far wall lit, near wall in shadow
        hole = depth + rng.normal(0, 0.03, t.shape) + 0.10 * rel * (wall > 0) * wall
        if rng.random() < 0.3:   # water inside: specular glints
            hole = np.where(rng.random(t.shape) < 0.15, 0.6, hole * 0.8)
        t = np.where(inside, hole, t)
        t = np.where(rim, t + rng.uniform(0.04, 0.12) + rng.normal(0, 0.05, t.shape), t)  # loose gravel on the rim
        self.tex[sl] = t
        self.potholes.append((s, x, r))

    def _distractor(self, kind, s, x):
        rng = self.rng
        if kind == 0:    # repaired asphalt patch (smooth rectangle)
            r = rng.uniform(0.4, 1.2); sl, dS, dX = self._idx(s, x, r)
            m = (np.abs(dS) < r) & (np.abs(dX) < r * rng.uniform(0.5, 1))
            self.tex[sl] = np.where(m, rng.uniform(0.22, 0.30) + rng.normal(0, 0.02, m.shape), self.tex[sl])
        elif kind == 1:  # manhole cover
            r = 0.35; sl, dS, dX = self._idx(s, x, r); d = np.hypot(dS, dX)
            v = np.where(d < r, 0.33 + 0.08 * (np.sin(d * 60) > 0), self.tex[sl])
            self.tex[sl] = np.where(np.abs(d - r) < 0.03, 0.2, v)
        elif kind == 2:  # oil stain (soft, low contrast)
            r = rng.uniform(0.3, 0.9); sl, dS, dX = self._idx(s, x, r); d = np.hypot(dS, dX)
            self.tex[sl] *= 1 - 0.3 * np.exp(-(d / r) ** 2 * 2)
        elif kind == 3:  # crack
            r = rng.uniform(0.5, 1.5); sl, dS, dX = self._idx(s, x, r)
            a = rng.uniform(0, np.pi); line = np.abs(dS * np.cos(a) - dX * np.sin(a)) < 0.02
            self.tex[sl] = np.where(line & (np.hypot(dS, dX) < r), 0.15, self.tex[sl])
        else:            # tree/pole shadow (large and soft)
            r = rng.uniform(0.8, 2.5); sl, dS, dX = self._idx(s, x, r)
            self.tex[sl] *= 1 - 0.45 * np.exp(-((dS / r) ** 2 + (dX / (r * 0.4)) ** 2))

    # ---------- camera ----------
    _ys = np.arange(HORIZON + 1, H)
    _z = F * CAM_H / (_ys - HORIZON + 0.5)

    def render(self, car_s, cond=None, rng=None):
        """Returns a uint8 HxW frame and the ground truth: list of (u, v, radius_px, distance_m)."""
        cond = cond or {}
        rng = rng or self.rng
        img = np.zeros((H, W), np.float32)
        u = np.arange(W) - CX + 0.5
        z = self._z[:, None]
        xw = EGO_X + u[None, :] * z / F
        sw = car_s + z + 0 * xw
        i = np.clip((sw / RES).astype(int), 0, len(self.ss) - 1)
        j = np.clip(((xw + WORLD_HALF) / RES).astype(int), 0, len(self.xs) - 1)
        g = self.tex[i, j]
        valid = (sw < self.length)
        g = np.where(valid, g, 0.45)
        # sky
        img[:HORIZON + 1] = np.linspace(0.75, 0.6, HORIZON + 1)[:, None]
        img[HORIZON + 1:] = g
        # lighting and weather
        bright = cond.get("bright", 1.0)
        img *= bright
        if cond.get("night"):
            fall = np.clip(1.6 / (1 + (z / 9.0) ** 2), 0.05, 1.0)
            img[HORIZON + 1:] *= fall * (1 - 0.25 * np.abs(u[None, :]) / CX)
            img[:HORIZON + 1] = 0.05
        if cond.get("rain"):
            img += rng.normal(0, 0.05, img.shape)
            streak = rng.random((H, W)) < 0.004
            img = np.where(np.roll(streak, 0, 0) | np.roll(streak, 1, 0) | np.roll(streak, 2, 0), img + 0.25, img)
        img += rng.normal(0, cond.get("noise", 0.015), img.shape)
        frame = (np.clip(img, 0, 1) * 255).astype(np.uint8)
        truth = []
        for (s, x, r) in self.potholes:
            dz = s - car_s
            if dz <= 1.0:
                continue
            v = HORIZON - 0.5 + F * CAM_H / dz
            uu = CX + F * (x - EGO_X) / dz
            if HORIZON < v < H and 0 <= uu < W:
                truth.append((uu, v, F * r / dz, dz))
        return frame, truth


def random_cond(rng):
    c = {"bright": rng.uniform(0.6, 1.3), "noise": rng.uniform(0.01, 0.04)}
    k = rng.random()
    if k < 0.2:
        c["night"] = True; c["bright"] = rng.uniform(0.9, 1.3)
    elif k < 0.35:
        c["rain"] = True
    return c


def patches(frame):
    """Cuts the fixed patch grid (same as core/src/cnn.c)."""
    out = []
    for y in GRID_Y:
        for x in GRID_X:
            out.append(frame[y:y + PATCH, x:x + PATCH])
    return np.stack(out)


def patch_labels(truth, min_r_px=2.5):
    """1 = pothole centred in the patch, 0 = none, -1 = ambiguous (ignored in training)."""
    lab = np.zeros(len(GRID_Y) * len(GRID_X), np.float32)
    k = 0
    for y in GRID_Y:
        for x in GRID_X:
            for (u, v, r, _) in truth:
                central = x + 6 <= u < x + PATCH - 6 and y + 6 <= v < y + PATCH - 6
                touches = x - r <= u < x + PATCH + r and y - r / 2 <= v < y + PATCH + r / 2
                if central and r >= min_r_px:
                    lab[k] = 1
                elif touches and lab[k] == 0:
                    lab[k] = -1
            k += 1
    return lab


def preview(out_dir="."):
    """Saves a few annotated frames (needs Pillow): python -m ojo_ml.roadsim [out_dir]."""
    from PIL import Image, ImageDraw
    w = World(120, seed=3)
    rng = np.random.default_rng(0)
    for n, (pos, cond) in enumerate([(5, {}), (20, {"night": True}), (40, {"rain": True}), (60, {"bright": 0.7})]):
        frame, truth = w.render(pos, cond, rng)
        im = Image.fromarray(frame).convert("RGB")
        draw = ImageDraw.Draw(im)
        for (u, v, r, _) in truth:
            draw.ellipse([u - r - 2, v - r / 2 - 2, u + r + 2, v + r / 2 + 2], outline=(255, 0, 0))
        im.resize((W * 3, H * 3), Image.NEAREST).save(f"{out_dir}/frame{n}.png")


if __name__ == "__main__":
    import sys
    preview(sys.argv[1] if len(sys.argv) > 1 else ".")
