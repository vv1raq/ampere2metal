#!/usr/bin/env python3
"""Compile NVIDIA's OS-agnostic core to x86_64 Mach-O objects with clang.

Reuses the flags of the upstream Makefile. Resumable: existing objects are kept.
Usage: build_macho.py <open-gpu-kernel-modules> <outdir> [seconds]
"""
import os, re, shlex, subprocess, sys, time

src = os.path.join(sys.argv[1], "src/nvidia")
out = os.path.abspath(sys.argv[2])
budget = float(sys.argv[3]) if len(sys.argv) > 3 else 1e9
os.makedirs(out, exist_ok=True)

make = subprocess.run(["make", "-n", "-B"], cwd=src, capture_output=True, text=True).stdout
DROP = ("-fcf-protection", "-mindirect-branch", "-mcmodel=", "-MMD", "-MP")
start, ok, failed, left = time.time(), 0, [], 0
for line in make.splitlines():
    m = re.search(r"&& (?:\S*/)?(?:cc|gcc) (.*? -c (\S+) -o (\S+))", line)
    if not m:
        continue
    words, args, skip = shlex.split(m.group(1)), [], False
    for w in words:
        if skip:
            skip = False
        elif w in ("-MF", "-MT", "-o"):
            skip = True
        elif not w.startswith(DROP):
            args.append(w)
    name = os.path.splitext(os.path.basename(m.group(2)))[0]
    obj = os.path.join(out, name + ".o")
    if os.path.exists(obj):
        ok += 1
        continue
    if time.time() - start > budget:
        left += 1
        continue
    r = subprocess.run(["clang", "-target", "x86_64-apple-macos11", "-mkernel",
                        "-Wno-everything",
                        # no macOS branch upstream: take the Unix paths, emit Mach-O
                        "-U__APPLE__", "-D__linux__", "-D__unix__", *args, "-o", obj],
                       cwd=src, capture_output=True, text=True)
    if r.returncode:
        errors = [l for l in r.stderr.splitlines() if "error:" in l]
        failed.append((m.group(2), errors[0] if errors else r.stderr[:300]))
    else:
        ok += 1

print(f"compiled {ok}, failed {len(failed)}, not attempted {left}")
for f, e in failed:
    print(f"{f}: {e}")

if not failed and not left:
    lib = os.path.join(out, "libnvrm.a")
    objs = sorted(os.path.join(out, f) for f in os.listdir(out) if f.endswith(".o"))
    subprocess.run(["llvm-ar", "rcs", lib, *objs], check=True)
    print("archive:", lib)
sys.exit(1 if failed or left else 0)
