#!/usr/bin/env python3
"""Flash a test image, run it until main returns, print its console log.

Usage: board_run.py TOOLCHAIN IMAGE.bin IMAGE.lst [EXPECT_CHECKSUM]

Uses the probe driver of dsp56800ex-open-toolchain (tools/dsc-probe). The
program's printf output is kept in RAM (bench_log, see src/board.c); when
main returns, crt0 executes DEBUGHLT and the core stops, and the log is
read back over the probe. With EXPECT_CHECKSUM the "checksum" line must
match (the host build's) and "mismatches 0" must be there."""
import importlib.machinery, importlib.util, os, re, sys, time

top, image, lst = sys.argv[1:4]
want = sys.argv[4] if len(sys.argv) > 4 else None
loader = importlib.machinery.SourceFileLoader("dp", os.path.join(top, "tools", "dsc-probe"))
spec = importlib.util.spec_from_loader("dp", loader)
dp = importlib.util.module_from_spec(spec)
loader.exec_module(dp)

syms, in_syms = {}, False
for line in open(lst):
    if line.startswith("; symbols"):
        in_syms = True
    elif in_syms and line.strip():
        v, k = line.split()
        syms[k] = int(v, 16)

p = dp.Probe()
p.init()
p.hw_reset()
time.sleep(0.1)
if not p.halted():
    p.cmd([dp.CMD_HALT])
p.agent_start()
words = p.agent_program(0, dp.load_image(image))
p.agent_verify(0, words)
p.cmd([dp.CMD_HALT])
p.write_words("x", syms["bench_log_len"], [0])
p.reset(dp.RESET_TO_DEBUG)            # after a debug reset, DEBUGHLT stops the core
time.sleep(0.05)
if not p.halted():
    p.cmd([dp.CMD_HALT])
p.cmd([dp.CMD_GO])
t0 = time.monotonic()
while not p.halted():
    if time.monotonic() - t0 > 60:
        sys.exit("no halt after 60 s")
    time.sleep(0.01)
n = p.read_words("x", syms["bench_log_len"], 1)[0]
raw = p.read_words("x", syms["bench_log"], (n + 1) // 2) if n else []
log = b"".join(w.to_bytes(2, "little") for w in raw)[:n].decode("latin-1").replace("\r", "")
p.close()
print(log, end="")
if want is not None:
    got = re.search(r"checksum (\w+)", log)
    ok = got and got.group(1) == want and "mismatches 0 " in log
    print(f"board vs host checksum: {'match' if got and got.group(1) == want else 'DIFFERENT'}; "
          f"{'PASS' if ok else 'FAIL'}")
    sys.exit(0 if ok else 1)
