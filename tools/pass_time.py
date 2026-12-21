"""Summarize XC2_PASS_TIME intervals by render area, attachment counts and optional program."""
import argparse
from collections import defaultdict
from pathlib import Path
import re
from statistics import median

PASS = re.compile(r"vk: pass-time frame (\d+) pass (\d+) (.*)")
PROGRAM = re.compile(r"vk: pass-program frame (\d+) pass (\d+) first (\d+) mixed ([01])")
FRAGMENTS = re.compile(r"vk: pass-fragments frame (\d+) pass (\d+) invocations (\d+)")
SAMPLE = re.compile(r"(\d+x\d+x\d+) colors (\d+) depth ([01]) draws (\d+) us (\d+(?:\.\d+)?)")
STRIDE = re.compile(r"vk: pass-time sampling every (\d+) frames")


def summarize(lines, start=1, end=None, by_program=False, fragments=False):
    if start < 1 or (end is not None and end < start):
        raise ValueError("Expected a positive frame range in increasing order")
    programs = {}
    pending = {}
    invocations = defaultdict(int)
    frames = defaultdict(lambda: defaultdict(float))
    counts = defaultdict(int)
    bad, seen = set(), set()
    stride = None
    for line in lines:
        if fragments and (tag := FRAGMENTS.search(line)):
            frame, serial, count = map(int, tag.groups())
            if start <= frame and (end is None or frame <= end):
                key = frame, serial
                if key in pending or key in seen:
                    bad.add(frame)
                pending[key] = count
            continue
        # The completion callback emits the program before the timing line.
        if by_program and (tag := PROGRAM.search(line)):
            frame, serial, first, mixed = map(int, tag.groups())
            if start <= frame and (end is None or frame <= end):
                key = frame, serial
                if key in programs or key in seen:
                    bad.add(frame)
                programs[key] = "mixed" if mixed else str(first)
            continue
        interval = STRIDE.search(line)
        if interval:
            if stride is not None:
                raise ValueError("Supply one game run per log")
            stride = int(interval[1])
        match = PASS.search(line)
        if not match:
            continue
        frame = int(match[1])
        if frame < start or (end is not None and frame > end):
            continue
        key = frame, int(match[2])
        sample = SAMPLE.fullmatch(match[3].strip())
        if key in seen or not sample:
            bad.add(frame)
        else:
            shape, colors, depth, draws, us = sample.groups()
            group = f"{shape} colors={colors} depth={depth}"
            if by_program:
                group += f" program={programs.pop(key, 'unknown')}"
            if fragments:
                if key not in pending:
                    bad.add(frame)
                else:
                    invocations[frame, group] += pending.pop(key)
            frames[frame][group] += float(us) / 1000
            counts[frame, group] += 1
        seen.add(key)
    bad.update(frame for frame, _ in pending)
    bad.update(frame for frame, _ in programs)
    good = sorted(set(frames) - bad)
    print(f"Sampled frames accepted {len(good)}, rejected {len(bad)}")
    if bad:
        print("Rejected frames with failed, duplicate or dropped samples", sorted(bad)[:20])
    if stride:
        observed = set(frames) | bad
        last = end if end is not None else max(observed, default=0)
        expected = max(0, last // stride - (start - 1) // stride)
        print("Scheduled frames without samples", expected - sum(i % stride == 0 for i in observed))
    if not good:
        raise ValueError("No usable pass samples in selected interval")
    groups = {g for f in good for g in frames[f]}
    rows = []
    for g in groups:
        ms = [frames[f].get(g, 0.0) for f in good]
        rows.append((sum(ms) / len(ms), median(ms), sum(counts[f, g] for f in good), g))
    extra = "Invocations/frame   Per pass pixel   " if fragments else ""
    print(f"Mean ms/frame   Median ms/frame   Passes   {extra}Render area and attachment slots")
    rows.sort(reverse=True)
    for mean, mid, n, name in rows:
        if fragments:
            total = sum(invocations[f, name] for f in good)
            w, h, layers = map(int, name.split()[0].split("x"))
            area = w * h * layers * n
            extra = f"{total / len(good):17.1f}   {total / area:14.3f}   " if area else "unknown   "
        print(f"{mean:13.3f}   {mid:15.3f}   {n:6d}   {extra}{name}")
    if fragments:
        print("Invocations include helper lanes on some GPUs. Ratios do not measure unique visible pixels.")
    print("Intervals include dependencies. Groups can contain different shaders. Use independent FPS runs.")
    return rows


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log", type=Path)
    parser.add_argument("--start", type=int, default=1)
    parser.add_argument("--end", type=int)
    parser.add_argument("--by-program", action="store_true", help="split by program serial within this run")
    parser.add_argument("--fragments", action="store_true", help="require complete fragment counter samples")
    args = parser.parse_args()
    try:
        with args.log.open(encoding="utf-8-sig", errors="replace") as stream:
            summarize(stream, args.start, args.end, args.by_program, args.fragments)
    except ValueError as err:
        parser.error(str(err))
