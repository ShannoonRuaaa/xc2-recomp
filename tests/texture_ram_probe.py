"""Run against a shared-memory Vulkan device with room for a 256 MiB reserve.

Example: python tests/texture_ram_probe.py build/probe/xc2 --gpu llvmpipe --sync
Requires a built runtime. No game files, shader census, or saves are used.
"""
import argparse
import os
from pathlib import Path
import re
import subprocess
import tempfile


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("exe", type=Path)
    parser.add_argument("--gpu", required=True, help="GPU name substring, e.g. Iris")
    parser.add_argument("--sync", action="store_true", help="Require Vulkan sync validation")
    args = parser.parse_args()
    exe = args.exe.resolve(strict=True)
    env = {k: v for k, v in os.environ.items() if not k.upper().startswith("XC2_")}
    env.update(XC2_MEMORY="import", XC2_GPU_NAME=args.gpu, XC2_TRACE="perf",
               XC2_DEVICE_PROFILE="desktop", XC2_VRAM_HEADROOM="0",
               XC2_VRAM_LIMIT_FRAMES="0", XC2_VK_VALIDATION="sync" if args.sync else "0")
    # The large threshold causes a refusal without consuming that much memory.
    cases = [
        ("default", 0, 0, 0, None, None),
        ("available", 256, 90, 0, "retained", None),
        ("ram", 1048576, 90, 0, "evicted", "system RAM"),
        ("disabled", 1048576, 0, 0, "retained", None),
        ("vram", 0, 90, 1, "evicted", "simulated"),
        ("both", 1048576, 90, 1, "evicted", "simulated"),
    ]
    with tempfile.TemporaryDirectory() as temp:
        for name, reserve, percent, cap, state, reason in cases:
            env.update(XC2_MEM_RESERVE_MIB=str(reserve), XC2_TEX_VRAM_PRESSURE=str(percent),
                       XC2_VRAM_LIMIT_MIB=str(cap))
            p = subprocess.run([str(exe), "--profile", str(Path(temp) / name), "--probe-vkmem"],
                               cwd=exe.parent, env=env, timeout=90, stdout=subprocess.PIPE,
                               stderr=subprocess.STDOUT, text=True, errors="replace")
            log = p.stdout
            selected = re.search(r"using gpu \d+: (.+)", log)
            ok = (p.returncode == 0 and "probe-vkmem: passed" in log and selected
                  and args.gpu.lower() in selected[1].lower())
            if state:
                ok = ok and f"released RGBA8 {state}, three levels verified" in log
            if reason:
                ok = ok and f"({reason}), retired 1 " in log
            if args.sync:
                ok = (ok and "synchronization validation on" in log
                      and "VUID-" not in log and "SYNC-HAZARD" not in log)
            if not ok:
                raise SystemExit(f"{name} failed (exit {p.returncode})\n{log}")
            print(f"{name} passed ({state or 'baseline'})")


if __name__ == "__main__":
    main()
