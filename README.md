<div align="center">

# Pothole Eye (Ojo de Bache)

**A fleet of cars that learns where the potholes are, with on-device AI running on QNX 8.0.**

![QNX 8.0](https://img.shields.io/badge/QNX-8.0-blue)
![C11](https://img.shields.io/badge/C-11-informational)
![License: MIT](https://img.shields.io/badge/license-MIT-green)

![Dashboard](docs/images/dashboard.png)

</div>

## Contents

- [The problem](#the-problem)
- [The idea](#the-idea)
- [Highlights](#highlights)
- [How QNX is used](#how-qnx-is-used)
- [Repository layout](#repository-layout)
- [Quick start](#quick-start)
- [Demo script](#demo-script)
- [Limitations](#limitations)
- [License](#license)

## The problem

In cities like Bogotá, potholes are part of everyday driving. They destroy tires and suspensions and cause crashes, especially for motorcyclists. A dashboard camera sees only about 15 m ahead, which at 40 km/h is about 1.3 seconds, too late to react. The car needs to know about a pothole **before** it can see it.

## The idea

Every car runs a small neural network on its own camera. When it finds a pothole, it reports it to a map shared by the whole fleet. When a car drives past a pothole the map knows about and *doesn't* see it, the map lowers its belief, so repaired potholes and false alarms fade away. Any car can then be warned 250 m ahead about potholes it has never seen, and the navigator can pick the route with fewer potholes.

All of this runs as separate real-time processes on **QNX 8.0**, using the OS the way a production vehicle ECU would.

## Highlights

- **On-device CNN in plain C.** It has 11.8k parameters and uses no heap, and its run time per frame is bounded. It finds **97 %** of potholes, and **86 %** of its detections are real (patch-level validation). The C output matches PyTorch within 1e-3.
- **Fleet learning.** A pothole is only *confirmed* when a second car sees it too. After one pass of three cars (day, night and rain), **90 %** of confirmed potholes are real, with a mean position error of 0.6 m.
- **Real QNX, not a wrapper.** Sensors and the map are resource managers (`/dev/camera0`, `/dev/potholes`). Processes talk with `MsgSend` and deferred replies, and frames are paced by kernel timer pulses. The AI runs at `SCHED_FIFO` priority with deadline accounting, and priority inheritance prevents priority inversion.
- **Live dashboard.** It shows the camera with detections, driver alerts, AI latency against the deadline, and the city map filling up as the fleet learns.
- **Reproducible.** The simulator, dataset, training, firmware and evaluation are all in the repository, and `make data test` runs the unit tests, the CNN parity check and the end-to-end pipeline.

## How QNX is used

| QNX feature | Where | What it gives us |
|---|---|---|
| Resource managers (`resmgr_attach`, `iofunc_*`) | `/dev/cameraN`, `/dev/potholes` | Sensors and the map are plain paths: `open()`, `read()`, `devctl()`, even `cat /dev/potholes`. |
| Message passing (`devctl` → `MsgSend`/`MsgReply`) | AI → map, navigator → camera and map | Synchronous IPC with no shared-memory races. |
| Deferred replies (`_RESMGR_NOREPLY` + `MsgReplyv`) | camera `read()` | The AI blocks inside the driver until the next frame exists, so there is no polling. |
| Timers → pulses (`timer_create` + `SIGEV_PULSE`) | frame clock, map autosave | Deterministic pacing, handled in the same dispatch loop. |
| Priority inheritance through IPC | `ojo_map` at normal priority | It is boosted to the AI's priority while serving it, so a CPU hog cannot cause priority inversion. |
| `SCHED_FIFO` + `ClockCycles()` | `ojo_ai` (40), `ojo_nav` (20) | Every frame is measured against its 100 ms deadline. Run `ojo_stress` to watch it hold. |
| Microkernel fault isolation | camera drivers | `slay ojo_camera` takes down one sensor, not the system. |

See [docs/architecture.md](docs/architecture.md) for the full design, data path and model details.

## Repository layout

```
Qnx-2026_hackathon_Pothole-Eye/
├── core/        portable C11 library: CNN, detection + tracking, learning map, navigation
├── qnx/         QNX services: ojo_camera, ojo_map, ojo_ai, ojo_nav, ojo_stress
├── host/        same pipeline on a PC (tests + simulator for the dashboard)
├── ml/          Python: camera simulator, dataset, training/export, city generation
├── dashboard/   telemetry relay + web UI
├── tests/       unit tests, CNN parity, end-to-end pipeline, map scoring
├── scripts/     deploy to QNX, run the demo on QNX or on the PC
├── models/      trained checkpoint and metrics
├── data/        city description (camera recordings are generated)
└── docs/        architecture and QNX setup
```

## Quick start

### Try it on a PC (no QNX)

Requirements: a C compiler, `make`, Python 3.10+ and `numpy`.

```sh
pip install numpy
make data test            # generate the city, then run every test
scripts/sim_demo.sh       # dashboard + simulated fleet; open http://localhost:8080
```

### Run it on QNX 8.0 in QEMU

```sh
source ~/qnx800/qnxsdp-env.sh
make qnx data
scripts/deploy.sh <target-ip>
python3 dashboard/server.py
# on the target:  cd /data/ojo && OJO_HOST=<pc-ip> sh run_demo.sh
```

The step-by-step guide, including WSL2 on Windows, getting the free SDP license and booting the QEMU image, is in [docs/qnx-setup.md](docs/qnx-setup.md).

### Retrain the model (optional)

The trained weights (`core/include/ojo/cnn_weights.h`) are committed. To reproduce them:

```sh
pip install -r ml/requirements.txt
cd ml
python -m ojo_ml.dataset --out /tmp/train.npz --seed 1
python -m ojo_ml.dataset --out /tmp/val.npz --seed 2 --worlds 20
python -m ojo_ml.train --train /tmp/train.npz --val /tmp/val.npz
```

## Demo script

1. Start the fleet. Car 0 (day) finds the potholes on Calle 10 and Carrera 7, and they show up as *possible*.
2. Car 1 (night) drives Carrera 7 and the map turns them *confirmed*. Car 1 gets warned before its camera can see them.
3. The navigator switches its recommendation to route B, which has fewer potholes.
4. Run `cat /dev/potholes` on the target to show the map is a real QNX resource manager.
5. Run `ojo_stress -p 30` and missed deadlines stay at 0. Then run `ojo_stress -p 50`, and they climb, which shows what real-time priorities buy.

## Limitations

- The camera is **simulated**. The renderer models perspective, pothole depth and look-alike surfaces, but the CNN would need fine-tuning on real footage before it went near a road.
- The position comes from the simulator, so GPS is assumed perfect.
- The fleet map is a single `/dev/potholes` server on the same target. In a real deployment each car would keep a local copy and sync it with the cloud.

## License

[MIT](LICENSE)
