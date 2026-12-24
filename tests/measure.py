"""Sample one Linux process over five seconds. CPU 100% means one core."""
import os
import sys
import time
from pathlib import Path

proc = Path("/proc") / str(int(sys.argv[1]))


def ticks():
    fields = (proc / "stat").read_text().rsplit(")", 1)[1].split()
    return int(fields[11]) + int(fields[12])


rss = []
start = time.monotonic()
initial = ticks()
for _ in range(50):
    time.sleep(0.1)
    rss.append(int((proc / "statm").read_text().split()[1]))
cpu_seconds = (ticks() - initial) / os.sysconf("SC_CLK_TCK")
elapsed = time.monotonic() - start
mean_mib = sum(rss) / len(rss) * os.sysconf("SC_PAGE_SIZE") / 2**20
print(f"{elapsed:.2f}s, CPU {100 * cpu_seconds / elapsed:.2f}%, mean RSS {mean_mib:.2f} MiB")
