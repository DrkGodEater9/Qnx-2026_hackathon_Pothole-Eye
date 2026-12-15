# Architecture

Pothole Eye runs as five cooperating QNX processes per target. Each one has one job, its own priority, and talks to the others only through the microkernel's message passing.

```mermaid
flowchart LR
    subgraph QNX["QNX 8.0 target (QEMU)"]
        CAM["ojo_camera<br/>resource manager<br/>/dev/camera0..2"]
        AI["ojo_ai<br/>SCHED_FIFO 40<br/>CNN + tracker"]
        MAP["ojo_map<br/>resource manager<br/>/dev/potholes"]
        NAV["ojo_nav<br/>SCHED_FIFO 20"]
        HOG["ojo_stress<br/>(demo only)"]
        DISK[("potholes.db")]
    end
    PC["dashboard/server.py<br/>(host PC)"]

    CAM -- "read(): deferred reply<br/>one frame per timer pulse" --> AI
    AI -- "devctl HIT / MISS / QUERY" --> MAP
    NAV -- "devctl STATUS" --> CAM
    NAV -- "devctl QUERY" --> MAP
    MAP -- "save every second if changed" --> DISK
    AI -. "UDP: frame + detections" .-> PC
    NAV -. "UDP: alert level" .-> PC
    MAP -. "UDP: map snapshot" .-> PC
```

## Data path for one frame

1. A kernel timer in `ojo_camera` fires every 100 ms (10 fps) and delivers a **pulse** to the driver's own channel.
2. The pulse handler loads the next frame and calls `MsgReplyv()` for every client blocked in `read()`. Those reads were left unanswered on purpose with `_RESMGR_NOREPLY`.
3. `ojo_ai` wakes up holding the frame. It runs the CNN on 44 patches, turns hits into metres with the camera model, and updates the tracker.
4. A pothole that has been seen in at least 4 frames is sent to the map with `devctl(DCMD_OJO_MAP_HIT)`. That is a synchronous `MsgSend()`, and the map serves it at the AI's priority.
5. `ojo_ai` also asks the map which potholes are ahead (`DCMD_OJO_MAP_QUERY`). Any known pothole that it had in clear view and drove past without seeing is reported back with `DCMD_OJO_MAP_MISS`.
6. Time is measured from step 3 to here with `ClockCycles()` and checked against the 100 ms frame deadline.

## Priorities

| Process | Policy / priority | Why |
|---|---|---|
| `ojo_ai` | FIFO 40 | Detection is safety-relevant and has a hard per-frame deadline. |
| `ojo_nav` | FIFO 20 | Warnings matter, but they must never delay detection. |
| `ojo_map` | default (10) | Runs at the priority of the client it is serving (priority inheritance). |
| `ojo_camera` | default | Driven by its timer pulse, `SIGEV_PULSE_PRIO_INHERIT`. |
| `ojo_stress` | configurable | Demo hog: 30 is below the AI and harmless; 50 is above the AI and starves it. |

Without priority inheritance, a priority-30 hog would preempt the priority-10 map while it serves the AI. The AI would then wait on the map, which is classic priority inversion. On QNX the map is boosted to 40 for the duration of the request, so the hog cannot get in the way.

## The learning map

Each pothole holds a log-odds belief (`core/src/potmap.c`):

| Event | Change |
|---|---|
| Sighting with CNN confidence `c` | `+0.3 + 1.2c` |
| Sighting by a car that had not seen it before | additional `+1.0` |
| Car had it in view for at least 3 frames and did not see it | `−1.0` |
| Belief ≥ 2.0 (about 88 %) | **confirmed** |
| Belief < −2.0 | forgotten (repaired, or a false alarm) |

Reports within 3 m of a known pothole merge into it, and the position is a running mean. One car alone can only mark a pothole as *possible*. A second car makes it *confirmed*, which is what keeps one car's false positives out of everyone's navigation.

## The model

- **Input:** a 32×32 grayscale patch, standardised per patch, which makes it robust to day, night and rain brightness.
- **Network:** three 3×3 conv + ReLU + 2×2 max-pool blocks (8, 16 and 16 channels), then FC 256→32 and FC 32→1. **11,825 parameters**, about 45 KB of weights compiled into the binary.
- **Training data:** about 140k patches from the simulator. Potholes come with random shape, depth, water, gravel rim and shadowed wall, plus look-alike negatives (repaired patches, manholes, oil stains, cracks, shadows). Positives are up-weighted, and patches where a pothole is cut by the border are ignored.
- **Runtime:** plain C with no heap and fixed work per frame (44 patches, about 23 M multiply-accumulates). The C output matches PyTorch within 1e-3, and `tests/test_cnn_parity.c` checks this in CI.

## Source map

| Path | Contents |
|---|---|
| `core/` | Portable C11 library used on both QNX and the host: CNN, detection and tracking, map, navigation, negative evidence, telemetry |
| `qnx/` | The five QNX programs and the devctl protocol (`qnx/include/ojo_ipc.h`) |
| `host/` | The same pipeline with an in-process map, for tests and the PC simulator |
| `ml/` | Python: camera simulator, dataset, training and export, city generation |
| `dashboard/` | Telemetry relay (Python standard library) and a single-file web UI |
| `tests/` | C unit tests, CNN parity, end-to-end pipeline and map scoring |
