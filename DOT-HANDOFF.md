# XC2 native 1080p optimization handoff

This fork branch starts at upstream 870a0b8 with ten optimization commits from the checkpoint ending in 05b09ce and the fence accounting fix from upstream PR 430. Steam motion is separate. Preserve defaults. Keep experiments on this branch until stable native 30 FPS is demonstrated. Never commit assets, shader dumps, saves, keys, caches or generated game code.

Target native 1920x1080 at 100% scale with frame generation and upscaling disabled on integrated graphics, aiming at an eighth-generation i3 and 4 GB RAM. Keep automatic frame guard and correctness checks. Use only isolated copies of saves. Verify adapter, active resolution and actual present mode. Report RSS, private bytes, shared GPU pressure and system headroom separately.

## Prior Windows evidence on Iris Xe

XC2 3.0.1 with a Goldmouth Salvage Deck save, compact profile and lazy heap. FIFO selected despite mailbox request. Per-pass GPU profiling introduced periodic stalls so keep it off for FPS comparisons. SPLIT_ALT_FIRST=1 with SPLIT_ALT=ab, SPLIT_ALT_DRAWS=20, SPLIT_ALT_US=250 and XC2_AB=5 compares early first submission against 64 draws and 1000 us. All settings use the XC2_ environment prefix. Dialogue improved from 25.83 to 26.63 FPS and from 26.03 to 26.60 in a repeat. Moving-camera alternating run averaged 20.73 versus 20.35 FPS in whole windows, with 20.2 FPS overall and 9.9 FPS 1% low from frame 1021. Peak private 3624 MiB. This machine has 16 GB and cannot prove 4 GB system fit. The exact rebased branch needs fresh gameplay validation.

Use the following input script only with a matching disposable save. Check that the first two presses load gameplay before trusting the measurements.

```text
300 A 4
520 A 4
950 LSTICK 0 -30000 24
1000 RSTICK 20000 0 5000
```

Start with warm-cache camera rotations, especially frames 1141–1260. Separate cold translation and pipeline stalls from steady-state GPU time. Alternate test order and check the same camera views. Investigate texture uploads, full-resolution passes and volume workload. Explicit mip zero showed a local pass improvement without a demonstrated FPS gain and is unsafe as a general replacement. Avoid changing visual quality or bypassing synchronization. No private test shaders included.

Run the content guard and relevant fixtures including tests/split_first.c, tests/vertex_span.c and tests/frame_guard_timing.c. Record exact commits, hardware, scene, duration, frame pacing and any unavailable validation.

## Follow-up validation

See [the native 1080p validation notes](docs/native-1080p-validation.md) for the source-only checks, A/B log tool and outstanding hardware tests.
