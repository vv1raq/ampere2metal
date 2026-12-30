CARGO ?= cargo

.PHONY: all clean runtime runtime-test init demo probe probe-real

all: runtime

runtime:
	$(CARGO) check --manifest-path runtime/Cargo.toml

runtime-test:
	$(CARGO) test --manifest-path runtime/Cargo.toml

init:
	$(CARGO) run --manifest-path runtime/Cargo.toml --bin rtx30-init

demo:
	$(CARGO) run --manifest-path runtime/Cargo.toml --bin rtx30-sim-demo

probe:
	./tools/probe_rtx30_macos.sh

probe-real:
	$(CARGO) run --manifest-path runtime/Cargo.toml --bin rtx30-probe

clean:
	$(CARGO) clean --manifest-path runtime/Cargo.toml
	rm -rf build

# Driver (IOKit kext) is intentionally not built by default.
# It requires macOS Kernel.framework/KDK and a proper kext build/signing setup.
