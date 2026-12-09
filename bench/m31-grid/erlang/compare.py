"""Run after preparing the guest fixtures and compiling the native Erlang modules."""
from pathlib import Path
import os
import re
import subprocess
import sys

remote, native, output = sys.argv[1:]
if not re.fullmatch(r"/[A-Za-z0-9_./-]+", remote):
    raise SystemExit("expected an absolute rc path with simple characters")
out = Path(output)
bridge = os.environ.get("VZRUN", "/Users/dave/srcs/9vz/vzrun/vzrun")
def guest(command):
    return subprocess.check_output([bridge, "-t", "100", "cd "+remote+" && "+command], text=True, timeout=110)
def otp(expr):
    return subprocess.check_output(["erl","+S","1:1","-noshell","-eval",expr+",halt()."], cwd=native, text=True, timeout=30)
def record(key, value):
    with (out/key).open("a") as f:
        f.write(value)
for key in ("limb.trials","otp.trials","limb.controls","otp.controls"):
    if (out/key).exists():
        raise SystemExit(f"{key} already exists")
for b in range(1,17):
    for side in (("limb","otp") if b%2 else ("otp","limb")):
        if side=="limb":
            value = guest(f"rc block.rc 0 forest && rc block.rc {b} forest")
        else:
            value = otp(f"native_runner:block({b})")
        if len(value.splitlines()) != 8:
            raise ValueError(value)
        record(side+".trials",value)
record("otp.controls",otp("frame_bench:run()"))
record("limb.controls",guest("for(b in "+' '.join(map(str,range(25)))+"){rc block.rc $b controls || exit control}"))
