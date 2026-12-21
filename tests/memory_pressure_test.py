"""Linux headless allocation recovery tests. Set VMA_INCLUDE to the vk_mem_alloc.h directory."""
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]


def main():
    flags = ["-Iruntime", "-I" + os.getenv("VMA_INCLUDE", "/usr/include/vma"), "-O1",
             "-ffunction-sections", "-fdata-sections", "-Wl,--gc-sections"]
    with tempfile.TemporaryDirectory() as tmp:
        for case in ("cgroup_memory", "perf_census"):
            exe = Path(tmp) / case
            subprocess.run(["clang", *flags, f"tests/{case}.c", "-lm", "-o", exe], cwd=ROOT, check=True)
            subprocess.run([exe], cwd=tmp, check=True, timeout=15)
        for case in ("commit", "texture", "headroom", "recording", "mirror"):
            exe = Path(tmp) / case
            sources = [f"tests/{case}_pressure.c"]
            # texture_pressure.c supplies its own clock and mutex functions.
            if case == "commit":
                sources += ["runtime/platform/linux.c"]
            subprocess.run(["clang", *flags, *sources, "-lm", "-pthread", "-o", exe], cwd=ROOT, check=True)
            subprocess.run([exe], check=True, timeout=15)


if __name__ == "__main__":
    main()
