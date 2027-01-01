"""Launch-to-loaded test: external t0 stamped here, immediately
before exec, the way an OS file-association launch would be timed
if it could stamp one.  Cold and warm launches reported separately,
never blended.
"""
import os
import statistics
import subprocess
import sys
import time

exe, image = sys.argv[1], sys.argv[2]
RUNS = 11


def launch():
    env = dict(os.environ)
    env["PIXELSPY_T0_EPOCH_MS"] = repr(time.time() * 1000.0)
    start = time.perf_counter()
    out = subprocess.run([exe, image], env=env, capture_output=True,
                         text=True, check=True)
    wall_ms = (time.perf_counter() - start) * 1000.0
    return wall_ms, out.stdout


cold_wall, first_out = launch()
print(first_out, end="")
assert "517x606x3" in first_out, first_out

warm = [launch()[0] for _ in range(RUNS - 1)]
print(f"launch -> exit wall: cold {cold_wall:.3f} ms, "
      f"warm min {min(warm):.3f} ms, "
      f"warm median {statistics.median(warm):.3f} ms "
      f"({len(warm)} warm runs)")
