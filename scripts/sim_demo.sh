#!/bin/sh
# Runs the full demo on the PC without QNX: dashboard + simulated fleet.
#   scripts/sim_demo.sh      then open http://localhost:8080
set -e
cd "$(dirname "$0")/.."
make sim data
python3 dashboard/server.py &
SERVER=$!
trap 'kill $SERVER' EXIT INT TERM
sleep 1
OJO_HOST=127.0.0.1 build/host/ojo_host_sim -g 25 data/car0.drive data/car1.drive data/car2.drive
