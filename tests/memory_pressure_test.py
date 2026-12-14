"""Headless allocation recovery tests for Linux and Windows (MSYS2 UCRT64 Clang)."""
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]


def windows_fixture(cc, flags, source, platform, exe):
    # PE linkers need symbols from unused sections too. Keep real platform
    # primitives for mutex tests. Trap unexpected calls like vk_device_test.
    obj = exe.with_suffix(".o")
    stub = exe.with_suffix(".s")
    subprocess.run([cc, *flags, "-c", source, "-o", obj], cwd=ROOT, check=True, timeout=60)
    nm = Path(cc).with_name("nm.exe")
    symbols = subprocess.check_output([nm, "-u", obj], text=True).splitlines()
    services = r"^(?:vk|vma|rc_vk|cfg_|perf_|mem_|kern_|callcap_|nvn_|rt_|gfx_|flight_|ldr_|rec_|res_|astc_|tex_|pix_)"
    names = [line.split()[-1] for line in symbols if line.split()]
    scratch = source == "tests/scratch_pressure.c"
    linked = {"vk_try_host_buffer", "vk_host_buffer"} if scratch else set()
    stubs = [n for n in names if n not in linked and
             (re.match(services, n) or (not platform and n.startswith("plat_")))]
    stub.write_text(".text\n" + "".join(f".globl {n}\n{n}:\n ud2\n" for n in stubs), encoding="ascii")
    sources = [obj, stub]
    if platform:
        sources.extend(["runtime/platform/win32.c", "runtime/platform/common.c", "-lbcrypt", "-lpsapi", "-lwinmm"])
    if scratch:
        sources.append("runtime/vk_host_buffer.c")
    subprocess.run([cc, *(flags if platform or scratch else []), *sources, "-Wl,--gc-sections", "-o", exe],
                   cwd=ROOT, check=True, timeout=90)


def main():
    windows = os.name == "nt"
    cc = shutil.which(os.getenv("CC", "C:/msys64/ucrt64/bin/clang.exe" if windows else "clang"))
    if not cc:
        raise SystemExit("Clang required. Set CC to its path.")
    inc = Path(cc).parent.parent / "include" if windows else Path("/usr/include")
    vma = os.getenv("VMA_INCLUDE_DIR") or os.getenv("VMA_INCLUDE") or inc / "vma"
    flags = ["-Iruntime", "-I", vma, "-I", os.getenv("VULKAN_INCLUDE_DIR", inc), "-O1",
             "-ffunction-sections", "-fdata-sections"]
    build = ROOT / "build"
    build.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=build, prefix="pressure-") as tmp:
        for case in ("commit", "texture", "headroom", "recording", "image", "texture_budget", "scratch"):
            exe = Path(tmp) / (case + ".exe" if windows else case)
            sources = ["tests/texture_budget.c" if case == "texture_budget" else f"tests/{case}_pressure.c"]
            # texture_pressure.c supplies its own clock and mutex functions.
            platform = case == "commit"
            if windows:
                windows_fixture(cc, flags, sources[0], platform, exe)
            else:
                if platform:
                    sources.append("runtime/platform/linux.c")
                if case == "scratch":
                    sources.append("runtime/vk_host_buffer.c")
                subprocess.run([cc, *flags, *sources, "-Wl,--gc-sections", "-lm", "-pthread", "-o", exe],
                               cwd=ROOT, check=True, timeout=90)
            subprocess.run([exe], check=True, timeout=15)
            print(f"{case} pressure passed", flush=True)


if __name__ == "__main__":
    main()
