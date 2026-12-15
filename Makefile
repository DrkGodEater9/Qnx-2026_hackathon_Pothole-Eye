# Pothole Eye
#
#   make test        build and run every host test (no QNX needed)
#   make sim         build the PC simulator that feeds the dashboard
#   make qnx         cross-compile the QNX services (needs QNX SDP 8.0: source qnxsdp-env.sh)
#   make data        generate the simulated city and camera recordings (needs ml/requirements.txt)
#   make clean

BUILD   ?= build
ARCH    ?= x86_64
CC      ?= cc
QCC     ?= qcc -Vgcc_nto$(ARCH)
PYTHON  ?= python3

WARN     = -Wall -Wextra -Wno-unused-parameter
CFLAGS  ?= -O2 -std=gnu11 $(WARN)
INC      = -Icore/include -Ihost
QNX_INC  = -Icore/include -Iqnx/include

CORE_SRC = $(wildcard core/src/*.c)
CORE_HDR = $(wildcard core/include/ojo/*.h)
HOST_SRC = host/fleet.c
QNX_BINS = ojo_camera ojo_map ojo_ai ojo_nav ojo_stress
HOST_BIN = $(BUILD)/host
QNX_BIN  = $(BUILD)/qnx-$(ARCH)
DRIVES   = data/car0.drive data/car1.drive data/car2.drive

.PHONY: all test unit parity pipeline sim qnx data clean
all: test

# ---------- host ----------
$(HOST_BIN)/%: tests/%.c $(CORE_SRC) $(HOST_SRC) $(CORE_HDR) host/fleet.h
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) $(INC) -o $@ $< $(CORE_SRC) $(HOST_SRC) -lm

$(HOST_BIN)/ojo_host_sim: host/ojo_host_sim.c $(CORE_SRC) $(HOST_SRC) $(CORE_HDR) host/fleet.h
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) $(INC) -o $@ $< $(CORE_SRC) $(HOST_SRC) -lm

unit: $(HOST_BIN)/test_core
	$<

parity: $(HOST_BIN)/test_cnn_parity
	$< tests/fixtures/cnn_vectors.bin

pipeline: $(HOST_BIN)/test_pipeline $(DRIVES)
	$< $(HOST_BIN)/map.json $(DRIVES)
	$(PYTHON) tests/eval_map.py data/city.json $(HOST_BIN)/map.json --min-precision 0.8

test: unit parity pipeline

sim: $(HOST_BIN)/ojo_host_sim

# ---------- QNX ----------
qnx: $(addprefix $(QNX_BIN)/,$(QNX_BINS))

$(QNX_BIN)/%: qnx/src/%.c $(CORE_SRC) $(CORE_HDR) qnx/include/ojo_ipc.h
	@mkdir -p $(@D)
	$(QCC) $(CFLAGS) $(QNX_INC) -o $@ $< $(CORE_SRC) -lm -lsocket

# ---------- data ----------
data: $(DRIVES)
$(DRIVES) data/city.json &: ml/ojo_ml/city.py ml/ojo_ml/roadsim.py
	cd ml && $(PYTHON) -m ojo_ml.city

clean:
	rm -rf $(BUILD)
