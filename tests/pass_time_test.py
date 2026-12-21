import sys
from contextlib import redirect_stdout
from io import StringIO
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from pass_time import summarize

s = """vk: pass-time sampling every 30 frames
[host] vk: pass-time frame 30 pass 2 480x544x1 colors 2 depth 0 draws 3 us 600.000
[host] vk: pass-time frame 30 pass 3 480x544x1 colors 2 depth 0 draws 1 us 400.000
[host] vk: pass-time frame 60 pass 4 1920x1080x1 colors 5 depth 1 draws 2 us 500.000
[host] vk: pass-time frame 90 pass 5 1920x1080x1 colors 5 depth 1 draws 1 us 700.000
[host] vk: pass-time frame 90 pass 6 dropped (ring busy)
"""
rows = summarize(s.splitlines(), 30, 120)
assert rows == [(0.5, 0.5, 2, '480x544x1 colors=2 depth=0'), (0.25, 0.25, 1, '1920x1080x1 colors=5 depth=1')]
assert summarize(s.splitlines(), 60, 60)[0][:3] == (0.5, 0.5, 1)
for bad in (s+s, s.splitlines()[1] + "\n" + s.splitlines()[1], "", "vk: pass-time frame 30 pass 2 unavailable (1)"):
    try:
        summarize(bad.splitlines())
    except ValueError:
        continue
    raise AssertionError("missing or repeated input accepted")

tags = """vk: pass-program frame 30 pass 1 first 0 mixed 0
vk: pass-program frame 30 pass 2 first 999 mixed 1
vk: pass-time frame 30 pass 2 480x544x1 colors 2 depth 0 draws 2 us 300.000
vk: pass-time frame 30 pass 1 480x544x1 colors 2 depth 0 draws 1 us 200.000
vk: pass-time frame 30 pass 3 480x544x1 colors 2 depth 0 draws 0 us 100.000"""
assert {r[3].split()[-1]: r[0] for r in summarize(tags.splitlines(), by_program=True)} == {
    "program=mixed": 0.3, "program=0": 0.2, "program=unknown": 0.1,
}
assert len(summarize(tags.splitlines())) == 1

counted = """vk: pass-fragments frame 30 pass 2 invocations 0
vk: pass-fragments frame 30 pass 1 invocations 400
vk: pass-time frame 30 pass 1 10x10x2 colors 1 depth 0 draws 1 us 100.000
vk: pass-time frame 30 pass 2 10x10x2 colors 1 depth 0 draws 0 us 100.000"""
output = StringIO()
with redirect_stdout(output):
    assert summarize(counted.splitlines(), fragments=True) == [(0.2, 0.2, 2, '10x10x2 colors=1 depth=0')]
assert '400.0 1.000 10x10x2' in ' '.join(output.getvalue().split())
for incomplete in (counted.splitlines()[1:], counted.splitlines()[:-1],
                   [counted.splitlines()[0]] + counted.splitlines(),
                   counted.replace("invocations 0", "unavailable (1)").splitlines()):
    try:
        summarize(incomplete, fragments=True)
    except ValueError:
        continue
    raise AssertionError("Incomplete or duplicate fragment counters accepted")


# A truncated final pass must not contribute a partial frame.
try:
    summarize((tags + "\nvk: pass-program frame 30 pass 4 first 55 mixed 0").splitlines(), by_program=True)
except ValueError:
    pass
else:
    raise AssertionError("Unpaired program accepted")
