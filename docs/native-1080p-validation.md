# Native 1080p validation: first source-only pass

Source baseline: `96923c112d4612e418f81c4f47dd451fbdb0bf37` on
`dot/xc2-optimization`. The offline comparison tool was added in `c975346`.
No rendering default, command scheduling, shader, game data or save changed.
There is **no new gameplay benchmark**: this Linux cloud host exposes an AMD
EPYC CPU, no DRM GPU device and no installed game in the isolated checkout.
Neither the target Intel machine nor an AMD rendering result was available.
Do not use the historical Iris Xe numbers in [the handoff](../DOT-HANDOFF.md)
as an A/B baseline for this checkout.

## A benchmark that can reject a change

1. Identify the precise CPU, iGPU, physical RAM, memory channels, OS, driver,
   graphics device selected by Vulkan, power mode, commit/build and game version.
   Verify the *internal* resolution is 1920×1080 at 100%, not just the window;
   record the actual present mode rather than the requested one. Disable frame
   generation and upscaling. Keep the automatic frame guard and visual settings
   fixed. A simulated memory budget on a larger machine is not a 4 GB result.
2. Use a copy of the profile and saves outside Git. Verify the handoff input
   script loads Goldmouth gameplay and moves the camera before counting frames.
   Keep a second disposable save for a reproducible combat encounter. Record
   route, timings and stop point for each. Never mix idle dialogue or menus into
   a moving-camera or combat result. Rotate one full view for visual comparison
   and compare the same camera poses for cloud edges, geometry and missing draws.
3. Run baseline and candidate with identical settings, warm caches and
   alternating order (A/B then B/A, at least three runs per arm per route).
   Separate cold runs in independent disposable profiles; do not erase the user's
   caches. Specify the same measurement boundaries in both arms. Run pass-level
   GPU diagnostics separately from the primary FPS measurements. Note thermal
   drift and outliers rather than silently trimming them.
4. To inspect the first-only split on the handoff route, keep the specified
   `XC2_AB` and `XC2_SPLIT_ALT*` values, enable `XC2_TRACE=perf` and use:

       python tools/perf_summary.py camera.log 1020 2580 --split-ab

   Bounds apply as (1020, 2580]; replace them to match actual gameplay. Only
   complete 60-interval windows wholly inside the request with 0/60 or 60/60 B
   presents contribute to the A or B line. The tool reports excluded windows and
   retained interval counts; the overall legacy summary is still window-end
   based. Results are from rounded log time, not GPU timestamp traces. A/B tags
   are sampled at present, not at execution of each GPU command. Confirm the
   selected mode from runtime configuration; all-A is not evidence of a comparison.
   If a view has only mixed windows, compare independent fixed-arm runs.
5. Report average FPS, mean and worst frame times, and the gameplay 1% low
   separately for each fixed-arm run. Use the runtime's `XC2_FT_FROM_FRAME`
   summary at exit (1021 is the handoff example); its 1% low is derived from
   a 0.25 ms frame-time histogram, not the average of the slowest 1%. Do not
   infer it from 60-frame averages or pool the lows of different runs. Report
   counts above 50 and 100 ms and inspect slow-frame reasons. Look at whole
   distributions for the 33.33 ms frame budget rather than declaring victory
   from an average of 30. For spike attribution review frames 1141–1260, and
   keep the whole-route summary even if that local view improves.
6. Record sampled peaks for process RSS/working set and private memory from the
   perf trace. Windows reports private commitment; the Linux `private` field is
   `RssAnon` (resident anonymous pages), not commitment. For Linux private
   resident memory also sample `Private_Clean + Private_Dirty` from the target
   PID's `smaps_rollup` out of process. Record system available physical RAM
   and swap/paging or pressure stalls at the same cadence (e.g. 1 second).
   On Windows record Available MBytes, Pages Input/sec, system commit/limit and
   process Private Bytes, plus the selected GPU adapter's shared usage.
   On Linux use MemAvailable, swap-in/out deltas and memory PSI when exposed.
   Identify the GPU heap budget source: the runtime labels allocation estimates.
   Do not add GPU shared usage to RSS as though they were disjoint, or substitute
   a GPU heap estimate for system free RAM. Mark unsupported counters unavailable.

## AMD #261: two separate rendering paths worth checking

[The original report](https://github.com/AksharDP/xc2-recomp/issues/261) describes
cloud and geometry flicker in the intro on an RX 7800 XT, driver 26.11.1, build
0.1.14. [PR #299](https://github.com/AksharDP/xc2-recomp/pull/299) was closed
without merging and changed no files. The branch already uses feedback copies
by default on non-NVIDIA hardware (`runtime/vk_exec_draw.c`, `snap_setting` and
`feedback_snapshot`). The separate [RADV report #290](https://github.com/AksharDP/xc2-recomp/issues/290)
lists feedback snapshots enabled while reporting flicker; it is not proof of
the same root cause.

The pre-draw snapshot preserves old attachment contents; separately,
`runtime/vk_varying.c` repairs interpolation on clipped quads. The latter has
barycentric and geometry paths. On a capable AMD GPU first match the intro,
driver and camera view and distinguish thin lines in the cloud from
geometry flicker or camera-dependent distant shimmer. Independently inspect
the feedback reference comparison in `--probe-vkexec` when its local inputs
are available, record whether it actually ran and the validation output.
Compare the selected interpolation path and reference pixels on the same
camera sequence. Keep ordinary sync and correctness checks on. A valid shader
module or a clean reference draw does not demonstrate that the intro is fixed.

## Next profiling experiment

In [TotK issue #1881](https://github.com/valentderah/totk-pc-recomp/issues/1881)
the fixed-worker comparison relates fewer pass restarts to lower GPU time;
the compared camera windows were not exactly aligned. The XC2 source here
already calls `vk_exec_barrier` before an inline uniform-buffer copy in
`runtime/vk_exec_draw.c:op_update_ub`. Count updates that actually interrupt
an open pass and separate them from texture uploads, feedback copies and real
attachment switches. Compare pass count, GPU time and CPU recording cost on
the same XC2 views before changing the scheduler. This is a lead from another
project, not proof XC2 is bound there or that its barrier can be removed.

Then separate cold pipeline/translation latency from uploads on newly exposed
surfaces, and look at full-resolution passes/volumetrics in a diagnostic run.
The handoff's explicit mip-zero experiment did not demonstrate an FPS gain;
leave sampling semantics intact. Track allocation retention and physical memory
headroom when rotating into a new area. Reject candidates that merely trade
wins on a stationary scene for larger spikes in combat, wrong pixels or paging.

## Checks completed here

- Existing log-summary tests: 5 passed before the change; 7 passed after,
  including mixed/partial/legacy windows and an unequal-FPS weighting case.
- Linux Clang 19.1.7 with the repository-pinned Vulkan/VMA headers:
  `frame_guard_timing.c` passed; all four `split_first.c` modes and all four
  `vertex_span.c` modes passed. GCC 14 could not compile the branch's
  Clang-specific builtins; no source workaround was used.
- `python tests/varying_repair.py` passed its synthetic numerical, routing,
  allocation and SPIR-V validation checks for Vulkan 1.1 and 1.3. This does not
  execute on an AMD GPU or test the game scene.
- Content guard and whitespace checks passed. No Windows build, live GPU
  validation, moving gameplay or combat ran. No FPS or memory improvement is
  claimed, and no upstream PR is warranted.

## Windows follow-up on fork revision 72f53d8

Iris Xe, driver 32.0.101.7095, i5-1240P, 16 GB, Windows Balanced.
The isolated Windows build used this runtime and existing generated 3.0.1
game objects. The menu reports 0.1.15. The machine's memory channel layout
was not verified. This is a scheduling experiment, not target validation.

Used the copied Salvage Deck profile and input sequence in DOT-HANDOFF.md.
The log confirmed right stick at frame 1000, 1920x1080 output and swapchain,
100 percent scene scale, FIFO, 30 FPS limit, automatic frame guard, imported
pools and no frame generation. FSR 3 was off. The bilinear presentation
setting had equal input and output sizes. Both runs used the compact profile,
HEAP_LAZY=1, MEMORY=import, MEM_RESERVE_MIB=1024, TEX_VRAM_PRESSURE=90
and TRACE=perf (XC2_ prefix). Original save hashes matched after both runs.

| Run | Private peak MiB | Working set peak MiB | Shared GPU peak MiB | Minimum system available MiB |
| --- | ---: | ---: | ---: | ---: |
| Default split | 3613 | 3473 | 3207 | 1293 |
| Alternating split | 3630 | 3561 | 3224 | 1920 |

Process samples were taken about every half second and system counters about
every five seconds. These counters can overlap. Do not sum them or infer that
Windows and the game fit in 4 GB. The earlier 900p mirror run used different
settings and a different route, so it cannot isolate the effect of one change.

The fixed default run averaged 21.3 FPS over frames (1020, 2160]. The
runtime's final 44.7 s segment averaged 22.5 FPS with a 16.6 FPS 1% low.
That low applies only to the final segment. Set XC2_FT_FROM_FRAME=1021
for full-route lows in subsequent fixed runs.

For the second run set XC2_AB=5, XC2_SPLIT_ALT=ab, XC2_SPLIT_ALT_DRAWS=32,
XC2_SPLIT_ALT_US=500. Leave XC2_SPLIT_ALT_FIRST off. Analyze with
`python tools/perf_summary.py camera.log 1020 2580 --split-ab`.

| Split policy | Whole windows | FPS | Mean interval ms | Mean GPU ms | Mean render fence wait ms |
| --- | ---: | ---: | ---: | ---: | ---: |
| 64 draws / 1000 us | 9 | 20.17 | 49.57 | 36.89 | 29.40 |
| 32 draws / 500 us | 9 | 18.90 | 52.91 | 40.11 | 31.09 |

Eight mixed windows were excluded. GPU and fence times overlap. This one
alternating run did not show an improvement. Camera angles differed between
arms, so retain the default pending matched-view repeats. Even the faster
arm exceeded 33.33 ms in GPU time alone. Measure full-resolution passes and
volumetric work at fixed poses before changing scheduling again. Combat,
the 4 GB i3 and hardware-specific AMD behavior remain unverified.
