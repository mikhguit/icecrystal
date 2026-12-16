# The baseline: NeuralAmpModelerCore's A2 fast path on this machine, timed
# like bench/host.
#
#   make run CORE=/path/to/NeuralAmpModelerCore NAM=/path/to/capture.nam
#   make run-wasm CORE=... NAM=...       # as WebAssembly simd128, under Node
#
# CORE is a checkout with its submodules (Eigen and nlohmann are in its
# Dependencies/). NAM is an A2 capture as TONE3000 distributes it. Compare
# with the same capture's .namb files in bench/host:
#   make -C ../host run LITE_NAMB=... FULL_NAMB=...

CXX      ?= c++
CXXFLAGS ?= -O3
EMXX     ?= em++
NODE     ?= node
BLOCKS   ?= 16 32 48 64

SOURCES  = a2_fast_bench.cpp $(wildcard $(CORE)/NAM/*.cpp $(CORE)/NAM/*/*.cpp $(CORE)/NAM/*/*/*.cpp)
INCLUDES = -I$(CORE) -I$(CORE)/Dependencies/eigen -I$(CORE)/Dependencies/nlohmann
DEFINES  = -DNAM_ENABLE_A2_FAST -DNDEBUG

check-settings:
	@test -f "$(CORE)/NAM/dsp.h" || { echo "set CORE to a NeuralAmpModelerCore checkout"; exit 1; }
	@test -f "$(NAM)" || { echo "set NAM to an A2 capture (.nam)"; exit 1; }

build/a2_fast_bench: check-settings FORCE
	@mkdir -p build
	$(CXX) -std=c++20 $(CXXFLAGS) $(DEFINES) $(INCLUDES) $(SOURCES) -o $@

run: build/a2_fast_bench
	@./build/a2_fast_bench "$(NAM)" lite $(BLOCKS)
	@./build/a2_fast_bench "$(NAM)" full $(BLOCKS)

run-wasm: check-settings
	@mkdir -p build
	$(EMXX) -std=c++20 $(CXXFLAGS) -msimd128 -fwasm-exceptions $(DEFINES) $(INCLUDES) -sNODERAWFS=1 \
	    -sALLOW_MEMORY_GROWTH=1 $(SOURCES) -o build/a2_fast_bench.js
	@$(NODE) build/a2_fast_bench.js "$(NAM)" lite $(BLOCKS)
	@$(NODE) build/a2_fast_bench.js "$(NAM)" full $(BLOCKS)

clean:
	rm -rf build

FORCE:
.PHONY: run run-wasm check-settings clean FORCE
