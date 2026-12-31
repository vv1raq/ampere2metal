CARGO ?= cargo
CC ?= clang
CXX ?= clang++
KEXT_NAME := RTX30MetalDriver
KEXT_BUNDLE := build/$(KEXT_NAME).kext
KEXT_CONTENTS := $(KEXT_BUNDLE)/Contents
KEXT_MACOS := $(KEXT_CONTENTS)/MacOS

# Kernel.framework headers (requires macOS KDK installed). Override if needed.
KDK ?= $(shell ls -d /Library/Developer/KDKs/*.kdk 2>/dev/null | tail -1)
KERNEL_HEADERS ?= $(KDK)/System/Library/Frameworks/Kernel.framework/Headers

KEXT_CXXFLAGS := -std=c++17 -Wall -Wextra -Wno-deprecated-declarations \
	-fno-rtti -fno-exceptions -fno-builtin -fno-common \
	-arch x86_64 -mkernel -fapple-kext \
	-I$(KERNEL_HEADERS) -I$(KERNEL_HEADERS)/IOKit \
	-I$(KERNEL_HEADERS)/libkern \
	-Idriver \
	-DKERNEL -DKERNEL_PRIVATE -DDRIVER_PRIVATE -DAPPLE -DNeXT

KEXT_CFLAGS := -arch x86_64 -Wall -Wextra -fno-builtin -fno-common -mkernel \
	-I$(KERNEL_HEADERS) -DKERNEL -DAPPLE
# PCI match for your card, e.g. 0x250410de (RTX 3060, 10de:2504).
DEVICE_ID ?= 0x250410de

KEXT_LDFLAGS := -lkmodc++ -lkmod -lcc_kext

.PHONY: test all clean runtime runtime-test init demo probe probe-real ctl kext kext-info level-a-test

all: runtime

test:
	@mkdir -p build
	$(CC) -std=c11 -Wall -Wextra -Werror tests/test_core.c driver/core/rtx30_core.c driver/core/rtx30_mem.c -o build/test_core
	./build/test_core
	$(CC) -std=c11 -Wall -Wextra -Werror tests/test_pushbuf.c gpu/rtx30_pushbuf.c -o build/test_pushbuf
	./build/test_pushbuf

runtime:
	$(CARGO) check --manifest-path runtime/Cargo.toml

runtime-test:
	$(CARGO) test --manifest-path runtime/Cargo.toml

init:
	$(CARGO) run --manifest-path runtime/Cargo.toml --bin rtx30-init

demo:
	$(CARGO) run --manifest-path runtime/Cargo.toml --bin rtx30-sim-demo

# Level A integration test (simulator backend)
level-a-test:
	$(CARGO) test --manifest-path runtime/Cargo.toml -- level_a_integration --nocapture

probe:
	./tools/probe_rtx30_macos.sh

probe-real:
	$(CARGO) run --manifest-path runtime/Cargo.toml --bin rtx30-probe

# User-space IOUserClient control tool (macOS).
ctl:
	@mkdir -p build
	$(CC) -Wall -Wextra -O2 -framework IOKit -framework CoreFoundation \
		-o build/rtx30_ctl tools/rtx30_ctl.c
	@echo "Built build/rtx30_ctl"

# Build the IOKit kext bundle (requires macOS KDK + compatible toolchain).
# This is best-effort: real loading requires signing/entitlements and a
# disposable test machine with SIP/boot policy configured appropriately.
kext:
	@if [ -z "$(KDK)" ] || [ ! -d "$(KERNEL_HEADERS)" ]; then \
		echo "error: KDK/Kernel.framework headers not found."; \
		echo "Install a KDK from Apple Developer and/or set KDK=/path/to/Xcode.kdk"; \
		exit 1; \
	fi
	@mkdir -p $(KEXT_MACOS)
	$(CXX) $(KEXT_CXXFLAGS) -c driver/RTX30MetalDriver.cpp -o build/RTX30MetalDriver.o
	$(CXX) $(KEXT_CXXFLAGS) -c driver/RTX30MetalUserClient.cpp -o build/RTX30MetalUserClient.o
	$(CC) $(KEXT_CFLAGS) -c driver/core/rtx30_core.c -o build/rtx30_core.o
	$(CC) $(KEXT_CFLAGS) -c driver/core/rtx30_mem.c -o build/rtx30_mem.o
	$(CC) $(KEXT_CFLAGS) -c driver/kmod_info.c -o build/kmod_info.o
	$(CXX) $(KEXT_CXXFLAGS) -nostdlib -Xlinker -kext \
		-o $(KEXT_MACOS)/$(KEXT_NAME) \
		build/RTX30MetalDriver.o build/RTX30MetalUserClient.o build/rtx30_core.o build/rtx30_mem.o build/kmod_info.o \
		$(KEXT_LDFLAGS)
	cp driver/Info.plist $(KEXT_CONTENTS)/Info.plist
	plutil -replace IOKitPersonalities.RTX30MetalDriver.IOPCIMatch -string "$(DEVICE_ID)" $(KEXT_CONTENTS)/Info.plist
	@echo "Built $(KEXT_BUNDLE)"
	@echo "NOTE: do not load on a non-disposable machine / active display GPU."

kext-info:
	@echo "KDK: $(KDK)"
	@echo "KERNEL_HEADERS: $(KERNEL_HEADERS)"
	@echo "Bundle: $(KEXT_BUNDLE)"

clean:
	$(CARGO) clean --manifest-path runtime/Cargo.toml
	rm -rf build
