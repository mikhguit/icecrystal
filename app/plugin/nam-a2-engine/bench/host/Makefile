# Wall-clock benchmark of one target's engines on this machine.
#
#   make run                          # SIMD engines, block sizes 16 32 48 64
#   make run TARGET=cortex-a76
#   make run BLOCKS="64 256" MAX=256  # MAX is NAM_A2*_MAX_BUFFER_SIZE
#   make run LITE=/path/to/a2lite FULL=/path/to/a2full
#   make run LITE_NAMB=x.namb FULL_NAMB=y.namb    # other captures than weights/
#   make run-wasm                     # the SIMD engines as WebAssembly simd128, under Node
#
# Compiler settings for the engines go in CFLAGS and DEFS.

CC      ?= cc
CFLAGS  ?= -O3
DEFS    ?=
TARGET  ?= simd
MAX     ?= 64
BLOCKS  ?= 16 32 48 64
ROOT    := ../..
LITE    ?= $(ROOT)/engines/$(TARGET)/a2lite
FULL    ?= $(ROOT)/engines/$(TARGET)/a2full
NAMB    := $(ROOT)/namb
LITE_NAMB ?= $(ROOT)/weights/a2lite.namb
FULL_NAMB ?= $(ROOT)/weights/a2full.namb
SIZES   := -DNAM_A2LITE_MAX_BUFFER_SIZE=$(MAX) -DNAM_A2FULL_MAX_BUFFER_SIZE=$(MAX)

build/host_bench: host_bench.c $(LITE)/nam_a2lite.c $(FULL)/nam_a2full.c $(NAMB)/namb_reader.c FORCE
	@mkdir -p build
	$(CC) $(CFLAGS) $(DEFS) $(SIZES) -I$(LITE) -I$(FULL) -I$(NAMB) host_bench.c $(LITE)/nam_a2lite.c \
	    $(FULL)/nam_a2full.c $(NAMB)/namb_reader.c -lm -o $@

run: build/host_bench
	@./build/host_bench $(LITE_NAMB) $(BLOCKS)
	@./build/host_bench $(FULL_NAMB) $(BLOCKS)

EMCC ?= emcc
NODE ?= node
run-wasm:
	@mkdir -p build
	$(EMCC) -O3 -msimd128 $(DEFS) $(SIZES) -sNODERAWFS=1 -sALLOW_MEMORY_GROWTH=1 -I$(LITE) -I$(FULL) -I$(NAMB) \
	    host_bench.c $(LITE)/nam_a2lite.c $(FULL)/nam_a2full.c $(NAMB)/namb_reader.c -o build/host_bench.js
	@$(NODE) build/host_bench.js $(LITE_NAMB) $(BLOCKS)
	@$(NODE) build/host_bench.js $(FULL_NAMB) $(BLOCKS)

clean:
	rm -rf build

FORCE:
.PHONY: run run-wasm clean FORCE
