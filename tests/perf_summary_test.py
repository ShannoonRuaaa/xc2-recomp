"""Exercise the perf log summary with the formats emitted by runtime/perf.c."""
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest


def interval(frame, ms, count=None, b=0):
    suffix = "" if count is None else f"; ab {b}/{count}; world 1.0 s"
    return (f"perf: frame {frame}: interval avg {ms} ms max {ms} ms ({1000/ms:.1f} fps); "
            f"render thread blocked: pacing 0% pipeline build 0% texture 0%{suffix}")


def gpu(frame, ms, vram):
    return (f"perf: frame {frame}: gpu avg {ms}; fence wait per frame: render thread 1 ms, "
            f"other threads 0 ms; vram {vram}; ram working set 10 MiB, private 12 MiB; bound: cpu")


def summary(*lines, low=0, high=10**9, split=False):
    tool = Path(__file__).resolve().parents[1] / "tools" / "perf_summary.py"
    with tempfile.TemporaryDirectory() as tmp:
        log = Path(tmp) / "perf.log"
        log.write_text("\n".join(lines), encoding="utf-8")
        args = [sys.executable, str(tool), str(log), str(low), str(high)]
        if split:
            args.append("--split-ab")
        return subprocess.check_output(args, text=True)


class PerfSummaryTest(unittest.TestCase):
    def test_legacy_full_windows(self):
        text = summary(interval(60, 20), interval(120, 80))
        self.assertIn("mean fps 20.0", text)

    def test_partial_window_and_changing_budget(self):
        # 90 intervals take 3 seconds. GPU measurements total 1800 ms.
        text = summary(interval(60, 60, 30), gpu(60, "40 ms", "800 of 900 MiB"),
                       interval(120, 20, 60), gpu(120, "10 ms", "400 of 500 MiB"))
        self.assertIn("mean fps 30.0", text)
        self.assertIn("gpu mean 20.00 ms", text)
        self.assertIn("vram max 800 of 900 MiB", text)

    def test_missing_gpu_and_filtered_window(self):
        text = summary(interval(60, 10, 60), gpu(60, "50 ms", "900 of 990 MiB"),
                       interval(120, 20, 10), gpu(120, "n/a", "n/a"),
                       interval(180, 40, 60), gpu(180, "12 ms", "n/a"), low=60)
        self.assertIn("mean fps 26.9", text)
        self.assertIn("gpu mean 12.00 ms, vram n/a", text)

    def test_same_side_means_exclude_mixed_windows(self):
        log = summary(interval(60, 20, 60), interval(120, 80, 60),
                      interval(180, 100, 60, 1), interval(240, 40, 60, 60), split=True)
        self.assertIn("excluded 1 ", log)
        self.assertIn("A: windows 2, intervals 120, mean 50.00 ms (20.00 fps), max 80.00 ms", log)
        self.assertIn("B: windows 1, intervals 60, mean 40.00 ms (25.00 fps)", log)

    def test_ab_rejects_crossing_partial_invalid_and_legacy_windows(self):
        log = summary(interval(60, 10, 60), interval(120, 20, 59, 59),
                      interval(180, 30, 60, 61), interval(240, 40),
                      interval(300, 50, 60, 60), interval(360, 90, 60),
                      low=10, high=300, split=True)
        self.assertIn("excluded 4 ", log)
        self.assertIn("A: no qualifying windows", log)
        self.assertIn("B: windows 1, intervals 60, mean 50.00 ms (20.00 fps)", log)

    def test_repeated_frame_numbers_across_runs(self):
        text = summary(interval(60, 60, 30), gpu(60, "40 ms", "n/a"),
                       interval(60, 20, 60), gpu(60, "10 ms", "n/a"))
        self.assertIn("gpu mean 20.00 ms", text)

    def test_ab_telemetry_uses_only_paired_whole_windows(self):
        text = summary(interval(60, 20, 60), gpu(60, "10 ms", "n/a"),
                       interval(120, 20, 60, 5), gpu(120, "99 ms", "n/a"),
                       interval(180, 20, 60), gpu(180, "n/a", "n/a"),
                       interval(240, 20, 60, 60), gpu(240, "22 ms", "n/a").replace("1 ms,", "7 ms,"),
                       interval(300, 20, 60), gpu(360, "44 ms", "n/a"), split=True)
        self.assertIn("A telemetry: 2/3 windows, gpu mean 10.00 ms (1 timed), render fence mean 1.00 ms", text)
        self.assertIn("B telemetry: 1/1 windows, gpu mean 22.00 ms (1 timed), render fence mean 7.00 ms", text)

    def test_ab_telemetry_does_not_cross_runs_or_duplicate_samples(self):
        text = summary(interval(60, 20, 60), "run_game: restart", gpu(60, "81 ms", "n/a"),
                       interval(60, 20, 60, 60), gpu(60, "n/a", "n/a"), gpu(60, "88 ms", "n/a"), split=True)
        self.assertNotIn("A telemetry", text)
        self.assertIn("B telemetry: 1/1 windows, gpu mean n/a (0 timed)", text)
        self.assertIn("ws max 10 MiB, private max 12 MiB", text)

    def test_unpaired_gpu_and_estimated_budget(self):
        text = summary(interval(60, 20, 10), gpu(120, "20 ms", "800 of 900 MiB (own allocations of the heap size)"),
                       interval(180, 20, 60), gpu(180, "10 ms", "400 of 500 MiB"))
        self.assertIn("gpu mean 15.00 ms", text)
        self.assertIn("vram max 800 of 900 MiB", text)


if __name__ == "__main__":
    unittest.main()
