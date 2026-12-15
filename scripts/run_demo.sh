#!/bin/sh
# Runs INSIDE QNX: starts the whole Pothole Eye fleet.
#
#   OJO_HOST=<pc-ip> sh run_demo.sh [dir]      (dir defaults to /data/ojo)
#
# OJO_HOST is the IP of the PC running dashboard/server.py.
set -e
DIR=${1:-/data/ojo}
GAP=${OJO_GAP:-25}                  # seconds between cars leaving
export OJO_HOST=${OJO_HOST:-10.0.2.2}
cd "$DIR"

echo "Starting fleet map (/dev/potholes)"
./ojo_map -f "$DIR/potholes.db" &
sleep 1

for n in 0 1 2; do
    echo "Starting camera driver /dev/camera$n"
    ./ojo_camera -d "$DIR/car$n.drive" -n "$n" &
done
sleep 1

for n in 0 1 2; do
    echo "Car $n leaves: AI at priority 40, navigator at priority 20"
    ./ojo_ai  -c "/dev/camera$n" -p 40 &
    ./ojo_nav -c "/dev/camera$n" -p 20 &
    sleep "$GAP"
done
wait
