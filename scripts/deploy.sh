#!/bin/sh
# Copies the QNX binaries, camera recordings and demo script to a QNX target over ssh.
#
#   scripts/deploy.sh <target-ip> [user]      (run `make qnx data` first)
set -e
TARGET=${1:?usage: deploy.sh <target-ip> [user]}
USER=${2:-root}
ARCH=${ARCH:-x86_64}
DEST=/data/ojo

ssh "$USER@$TARGET" "mkdir -p $DEST"
scp build/qnx-"$ARCH"/ojo_* data/car*.drive scripts/run_demo.sh "$USER@$TARGET:$DEST/"
echo "Deployed to $USER@$TARGET:$DEST"
