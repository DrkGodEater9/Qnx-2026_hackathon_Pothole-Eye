# Running on QNX 8.0 (QEMU)

QNX documents its QEMU tooling for an Ubuntu host. On Windows, use **WSL2 with Ubuntu 24.04**. Everything below runs inside that Ubuntu shell.

## 1. Get QNX SDP 8.0 (free for non-commercial use)

1. Create a **myQNX** account at qnx.com and request the free non-commercial license.
2. Install the **QNX Software Center** for Linux. Sign in and install **QNX SDP 8.0** into `~/qnx800`.
3. Load the toolchain in every new shell:

   ```sh
   source ~/qnx800/qnxsdp-env.sh
   qcc --version         # should print a gcc_nto version
   ```

## 2. Create and boot a QEMU target

```sh
sudo apt install qemu-system-x86 bridge-utils    # if QEMU is not installed yet
mkdir -p ~/qnxvm && cd ~/qnxvm
mkqnximage --type=qemu --arch=x86_64 --run       # first run builds the image, then boots it
```

From another shell in the same folder:

```sh
mkqnximage --getip      # the target's IP address
```

The image comes with the users `root` and `qnxuser` (each password is the same as the user name), runs `sshd`, and has a writable `/data` partition.

## 3. Build, deploy and run

From the repository root:

```sh
make qnx                          # build/qnx-x86_64/ojo_{camera,map,ai,nav,stress}
make data                         # data/car{0,1,2}.drive (if not generated yet)
scripts/deploy.sh <target-ip>     # scp everything to /data/ojo on the target
python3 dashboard/server.py       # on the PC; open http://localhost:8080
```

On the target:

```sh
ssh root@<target-ip>
cd /data/ojo
OJO_HOST=<pc-ip> sh run_demo.sh
```

`<pc-ip>` is the host's address as seen from the target. With the default bridged QEMU network, that is usually the bridge gateway (`192.168.122.1`). The default when `OJO_HOST` is not set is `10.0.2.2`, which is the host under QEMU user networking.

## 4. Things to try on the target

```sh
cat /dev/potholes                 # the fleet's live map, served by a resource manager
ls -l /dev/camera*                # the camera drivers
pidin -p ojo_ai                   # threads, priorities and states (look for REPLY / RECEIVE)
./ojo_stress -n 4 -p 30 -s 30     # CPU hog BELOW the AI: missed deadlines stay at 0
./ojo_stress -n 4 -p 50 -s 10     # hog ABOVE the AI: missed deadlines climb on the dashboard
slay ojo_camera                   # kill a driver: the rest of the system keeps running
```
