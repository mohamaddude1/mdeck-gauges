# MDeck Gauges -- native QNX program (Diag needs native; module/guest cannot).
#
# Community build layout (defaults follow the NBTFoundry SDK convention):
#   ../sdk                       NBTFoundry SDK checkout (see release/sdk.ref)
#   ../sdk/toolchain/nbt-toolchain-1.3.0
#                                installed by "make toolchain" in the SDK
# Override either path on the command line, e.g.:
#   make qnx NBT_SDK_DIR=/path/to/sdk NBT_TOOLCHAIN=/path/to/nbt-toolchain-1.3.0
# "make test" and "make sim" are host-only and need no SDK or toolchain.
NBT_SDK_DIR ?= ../sdk
NBT_TOOLCHAIN ?= $(abspath $(NBT_SDK_DIR))/toolchain/nbt-toolchain-1.3.0
NBT_SDK_BUILD_DIR := $(abspath build)/sdk
ifneq ($(wildcard $(NBT_SDK_DIR)/nbt-sdk.mk),)
include $(NBT_SDK_DIR)/nbt-sdk.mk
endif
CXX ?= g++
export TMPDIR := $(abspath build)
$(shell mkdir -p build)
CXXFLAGS_HOST := -O2 -std=c++11 -Wall -Wextra -Isrc
.PHONY: all test sim qnx clean icon
all: test sim
build/test: tests/test_core.cpp src/*.hpp
	mkdir -p build screenshots
	$(CXX) $(CXXFLAGS_HOST) -DMDECK_SIM $< -o $@ -lm
build/sim: src/sim.cpp src/*.hpp
	mkdir -p build screenshots
	$(CXX) $(CXXFLAGS_HOST) -DMDECK_SIM $< -o $@ -lm
test: build/test
	./build/test
	python3 tools/check_touch.py
sim: build/sim
	./build/sim screenshots
	python3 -c "from PIL import Image;import glob,os;[(Image.open(p).save(p[:-4]+'.png'),os.remove(p)) for p in glob.glob('screenshots/*.ppm')]"
	ls -l screenshots
icon:
	python3 tools/make_icon.py
build/obj/%.o: src/%.cpp src/*.hpp
	mkdir -p build/obj
	$(NBT_QNX_CXX) $(NBT_QNX_CXXFLAGS) $(NBT_QNX_SDK_INC) $(NBT_SDK_INC) -O2 -std=c++11 -Isrc -Iglinc -c $< -o $@
# libnbt-frontend (SaveWriter) + libnbt-sdk + mixer: this app uses neither the UI kit nor the GLES2
# shim. glinc/ carries a minimal gl2.h, so the SDK libraries are built
# with that include path instead of the Khronos registry submodules.
SDK_QNX_LIBS := build/sdk/lib/libnbt-frontend-qnx.a build/sdk/lib/libnbt-audio-mixer-qnx.a build/sdk/lib/libnbt-sdk-qnx.a
$(SDK_QNX_LIBS):
	@test -f "$(NBT_SDK_DIR)/nbt-sdk.mk" || { echo "No NBTFoundry SDK at $(NBT_SDK_DIR): clone it as ../sdk (see release/sdk.ref) or set NBT_SDK_DIR"; exit 1; }
	$(MAKE) --no-print-directory -C $(NBT_SDK_DIR) BUILD_DIR=$(NBT_SDK_BUILD_DIR) NBT_TOOLCHAIN=$(NBT_TOOLCHAIN) NBT_QNX_SDK_INC="-I$(abspath $(NBT_SDK_DIR))/include -I$(abspath $(NBT_SDK_DIR))/third_party/EGL-Registry/api -I$(abspath $(NBT_SDK_DIR))/third_party/OpenGL-Registry/api -DEGL_NO_PLATFORM_SPECIFIC_TYPES" $(abspath $@)
qnx: build/mdeck-gauges-qnx
build/mdeck-gauges-qnx: build/obj/main.o $(SDK_QNX_LIBS)
	$(call nbt_qnx_link,$@,build/obj/main.o $(SDK_QNX_LIBS),$(NBT_SDK_QNX_LDLIBS))
	file $@; ls -l $@
	@if strings $@ | grep -qx -- '--sim' || strings $@ | grep -qx 'SIM DATA'; then \
		echo 'FAIL: sim code in car binary'; exit 1; fi
	@echo 'OK: no --sim / SIM DATA in car binary'
clean:
	rm -rf build
